package main

import (
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"testing"
	"time"

	"github.com/zalando/go-keyring"
)

func TestFolderDownload(t *testing.T) {
	keyring.MockInit()
	s, b := fixture(t)
	t.Setenv("ZIMA_STORAGE_URL", b.url)
	local := t.TempDir()
	const prefix = "Čepy/"
	stamp := time.Now().Truncate(time.Second).Add(-time.Hour)
	put := func(base, file, value string, when time.Time) {
		write(t, base, prefix+file, value)
		if err := os.Chtimes(filepath.Join(base, prefix+file), when, when); err != nil {
			t.Fatal(err)
		}
	}
	for _, file := range []string{"old", "same", "newer", "tie", "nested/missing", "empty", "separate/ignore", "locked/ignore", "0000-index/logo.svg", "0000-index/import.jpg", "0000-index/filters.ini", "0000-index/backup/2026/part.prtz"} {
		value := "server"
		if file == "empty" {
			value = ""
		}
		if file == "0000-index/logo.svg" {
			value = `<svg xmlns="http://www.w3.org/2000/svg"><path d="M1 1L3 3"/></svg>`
		}
		put(local, file, value, stamp)
	}
	put(local, "0000-index/index_cs.html", `<img src="logo.svg">`, stamp)
	put(local, "0000-index/backup/2026/credentials.ini", "private", stamp)
	write(t, local, "Elsewhere/other", "other")
	q := request{Source: "original", Identity: "user", Root: local, Folder: local, WholeSource: true,
		Code: b.admin(map[string]any{"Op": "pair", "Name": "test", "Identity": "Owner"})}
	plan, err := run(q)
	if err != nil || plan.Skipped != 1 {
		t.Fatal(plan, err)
	}
	q.Code = ""
	q.Fingerprint = plan.Fingerprint
	var events []progressEvent
	q.report = func(e progressEvent) {
		if filepath.IsAbs(e.Path) || e.Index < 1 || (e.Total != 0 && e.Index > e.Total) {
			t.Fatalf("invalid progress: %+v", e)
		}
		events = append(events, e)
	}
	checkProgress := func(phase string) {
		t.Helper()
		if len(events) == 0 || events[0].Phase != "check" {
			t.Fatal("missing comparison progress")
		}
		last := events[len(events)-1]
		if last.Phase != phase || last.Index != last.Total {
			t.Fatalf("missing final %s item: %+v", phase, last)
		}
		for _, e := range events {
			if e.Phase == phase && e.Path == prefix+"nested/missing" {
				return
			}
		}
		t.Fatal("missing nested file progress")
	}
	if _, e := run(q); e != nil {
		t.Fatal(e)
	}
	checkProgress("upload")
	overview := string(b.do("/overview?p="+plan.Source+"/Čepy", nil, 200))
	if !strings.Contains(overview, "data:image/svg+xml;base64,") || strings.Contains(overview, "<svg") {
		t.Fatal("logo missing or inlined", overview)
	}
	b.do("/file?p="+plan.Source+"/Čepy/0000-index/backup/2026/part.prtz", nil, 404)
	b.do("/api/download/list?p=.", map[string]string{}, 403)
	dest := t.TempDir()
	q.Root = dest
	q.Folder = filepath.Join(dest, "Čepy")
	q.WholeSource = false
	q.Fingerprint = ""
	q.Exclude = []string{prefix + "separate"}
	put(dest, "old", "older", stamp.Add(-time.Hour))
	put(dest, "newer", "my work", stamp.Add(time.Hour))
	put(dest, "same", "server", stamp.Add(-time.Hour))
	put(dest, "tie", "mine", stamp)
	put(dest, "local", "extra", stamp)
	put(dest, "locked/0000-index/metadata.ini", "[Directory]\nPreventRemoval=true", stamp)
	q.DeviceOnly = true
	device, err := run(q)
	if err != nil || device.Device == "" {
		t.Fatal("missing device ID", err)
	}
	q.DeviceOnly = false
	q.Download = true
	q.Details = true
	if _, err = run(q); err == nil || err.Error() != "download-denied" {
		t.Fatal("publisher inherited read access", err)
	}
	permission := filepath.Join(s.state, "download-"+device.Device)
	if err = os.WriteFile(permission, nil, 0600); err != nil {
		t.Fatal(err)
	}
	preview, err := run(q)
	if err != nil || preview.New != 7 || preview.Changed != 1 || preview.Same != 1 || preview.Skipped != 4 {
		t.Fatal(preview, err)
	}
	if _, err := os.Stat(filepath.Join(q.Folder, "nested")); !os.IsNotExist(err) {
		t.Fatal("preview wrote folder")
	}
	q.Fingerprint = preview.Fingerprint
	put(dest, "old", "during review", stamp.Add(time.Hour))
	if _, e := run(q); e == nil || e.Error() != "changed" {
		t.Fatal("accepted stale plan", e)
	}
	put(dest, "old", "older", stamp.Add(-time.Hour))
	events = nil
	if _, e := run(q); e != nil {
		t.Fatal(e)
	}
	checkProgress("download")
	for name, want := range map[string]string{"old": "server", "same": "server", "tie": "mine", "newer": "my work", "local": "extra", "empty": "", "nested/missing": "server", "0000-index/backup/2026/part.prtz": "server", "0000-index/filters.ini": "server"} {
		if got, e := os.ReadFile(filepath.Join(q.Folder, name)); e != nil || string(got) != want {
			t.Fatal(name, e)
		}
	}
	for _, missing := range []string{"locked/ignore", "separate", "../Elsewhere", "0000-index/backup/2026/credentials.ini"} {
		if _, e := os.Stat(filepath.Join(q.Folder, missing)); !os.IsNotExist(e) {
			t.Fatal(missing)
		}
	}
	q.Fingerprint = ""
	next, e := run(q)
	if e != nil || next.New+next.Changed+next.Folders != 0 || next.Same != 9 {
		t.Fatal(next, e)
	}
	put(dest, "old", "older", stamp.Add(-time.Hour))
	next, e = run(q)
	if e != nil {
		t.Fatal(e)
	}
	q.Fingerprint = next.Fingerprint
	saved := transport.Transport
	defer func() { transport.Transport = saved }()
	transport.Transport = clientTransport(func(r *http.Request) (*http.Response, error) {
		if r.URL.Path == "/api/download/file" {
			put(dest, "old", "concurrent", stamp.Add(time.Hour))
		}
		return http.DefaultTransport.RoundTrip(r)
	})
	if _, e := run(q); e == nil || e.Error() != "changed" {
		t.Fatal("accepted concurrent change", e)
	}
	if data, _ := os.ReadFile(filepath.Join(q.Folder, "old")); string(data) != "concurrent" {
		t.Fatal("concurrent edit lost")
	}
	if err = os.Remove(permission); err != nil {
		t.Fatal(err)
	}
	if _, e := run(q); e == nil || e.Error() != "download-denied" {
		t.Fatal("revocation", e)
	}
}
