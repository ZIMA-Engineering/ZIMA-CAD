package main

import (
	"encoding/json"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"
)

func TestLoginPrivacyAndPermissions(t *testing.T) {
	s, admin := fixture(t)
	user, uid := admin.customer("Alice")
	other := sessionFor(t, admin.url)
	const endpoint = "/api/admin/logins"
	now := time.Now().UTC()
	filter := loginFilter{Today: now.Add(-time.Hour), Week: now.AddDate(0, 0, -6)}
	other.do(endpoint, filter, 401)
	user.do(endpoint, filter, 403)
	admin.do(endpoint, loginFilter{}, 400)
	bad := filter
	bad.Offset = -1
	admin.do(endpoint, bad, 400)
	bad = filter
	bad.From, bad.Until = now, now
	admin.do(endpoint, bad, 400)
	other.do("/api/login", map[string]string{"Name": "ALICE", "Password": "private-input"}, 401)
	other.do("/api/login", map[string]string{"Name": "not-registered", "Password": "private-input"}, 401)
	admin.do("/api/me", nil, 200)
	raw := admin.do(endpoint, filter, 200)
	var r loginReport
	if err := json.Unmarshal(raw, &r); err != nil {
		t.Fatal(err)
	}
	if r.Today != 2 || r.Week != 2 || r.Total != 4 || len(r.Rows) != 4 || r.More ||
		r.Rows[0].Name != "" || r.Rows[0].Success || r.Rows[1].Name != "Alice" || r.Rows[1].Success ||
		!r.Rows[2].Success || !r.Rows[3].Success || r.Rows[0].At.Before(r.Rows[1].At) {
		t.Fatal("wrong sign-in history")
	}
	if strings.Contains(string(raw), uid) || strings.Contains(string(raw), "UserID") {
		t.Fatal("exposed internal ID")
	}
	restarted, err := start(filepath.Dir(s.state), "", true)
	if err != nil {
		t.Fatal(err)
	}
	defer restarted.root.Close()
	records, err := restarted.loginDay(r.Rows[0].At.UTC())
	if err != nil || len(records) == 0 {
		t.Fatal("history did not survive restart", err)
	}
	files, err := os.ReadDir(s.loginFolder())
	if err != nil || len(files) == 0 {
		t.Fatal("private history missing", err)
	}
	for _, f := range files {
		data, err := os.ReadFile(filepath.Join(s.loginFolder(), f.Name()))
		if err != nil {
			t.Fatal(err)
		}
		for _, secret := range []string{"private-input", "ALICE", "not-registered", "127.0.0.1", "Password", "Salt", "Hash", "Token"} {
			if strings.Contains(string(data), secret) || strings.Contains(string(raw), secret) {
				t.Fatal("sensitive input in sign-in history")
			}
		}
	}
}

func TestLoginRangesAndRotation(t *testing.T) {
	s, admin := fixture(t)
	now := time.Now().UTC()
	day := now.Truncate(24 * time.Hour)
	first := day.AddDate(0, 0, -89)
	add := func(at time.Time, id, name string, ok bool) {
		b, err := json.Marshal(loginRecord{loginEvent{at, name, ok}, id})
		if err != nil {
			t.Fatal(err)
		}
		write(t, s.loginFolder(), at.Format(time.DateOnly)+".jsonl", string(b)+"\n")
	}
	add(first.AddDate(0, 0, -1), "old", "Expired", true)
	add(first, "a", "Kept", true)
	add(day.AddDate(0, 0, -4), "b", "Changed", true)
	add(day.AddDate(0, 0, -3), "b", "Renamed", true)
	add(day.AddDate(0, 0, -2), "c", "Failed", false)
	write(t, s.loginFolder(), "0001-01-01.jsonl.bak", "unrelated")
	s.expireLogins(now)
	if _, err := os.Stat(filepath.Join(s.loginFolder(), first.AddDate(0, 0, -1).Format(time.DateOnly)+".jsonl")); !os.IsNotExist(err) {
		t.Fatal("expired file retained")
	}
	if _, err := os.Stat(filepath.Join(s.loginFolder(), "0001-01-01.jsonl.bak")); err != nil {
		t.Fatal("unrelated file removed")
	}
	f := loginFilter{Today: day, Week: day.AddDate(0, 0, -6), From: first, Until: day.AddDate(0, 0, -3)}
	report := func() loginReport {
		var r loginReport
		if err := json.Unmarshal(admin.do("/api/admin/logins", f, 200), &r); err != nil {
			t.Fatal(err)
		}
		return r
	}
	r := report()
	if r.Total != 2 || r.Rows[0].Name != "Changed" || r.Rows[1].Name != "Kept" || r.Today != 1 || r.Week != 2 {
		t.Fatal("date bounds or distinct ID counts", r)
	}
	for i := 0; i < loginPage+1; i++ {
		s.recordLogin("b", "Renamed", true)
	}
	f.From, f.Until, f.User = time.Time{}, time.Time{}, " eNaMe "
	r = report()
	if !r.More || r.Total != loginPage+2 || len(r.Rows) != loginPage || r.Today != 2 || r.Week != 2 {
		t.Fatal("first page or distinct account counts")
	}
	f.Offset = loginPage
	r = report()
	if r.More || len(r.Rows) != 2 || !r.Rows[1].At.Equal(day.AddDate(0, 0, -3)) {
		t.Fatal("last page")
	}
}
