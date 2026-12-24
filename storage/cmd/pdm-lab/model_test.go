package main

import (
	"encoding/json"
	"fmt"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"testing"
)

func TestPortalIdentity(t *testing.T) {
	server := &portal{backend: true}
	client := &portal{sessions: map[string]session{}, address: "127.0.0.1:18786"}
	if server.cookieName() == client.cookieName() {
		t.Fatal("Local and forwarded sites share a session cookie")
	}
	login := httptest.NewRecorder()
	client.login(login, "eva")
	req := httptest.NewRequest(http.MethodPost, "http://"+client.address+"/api", strings.NewReader(`{"Op":"reserve"}`))
	req.AddCookie(login.Result().Cookies()[0])
	req.Header.Set("Content-Type", "application/json")
	req.Header.Set("X-Pdm-Profile", "jan1")
	out := httptest.NewRecorder()
	client.ServeHTTP(out, req)
	var result Result
	if json.Unmarshal(out.Body.Bytes(), &result) != nil || result.Error != "conflict" {
		t.Fatal("Stale tab could act on behalf of another profile")
	}
}

func TestCatalog(t *testing.T) {
	var labels map[string][]string
	b, err := ui.ReadFile("ui/languages.json")
	if err != nil || json.Unmarshal(b, &labels) != nil || len(labels) == 0 {
		t.Fatal("Missing trial translations")
	}
	for key, texts := range labels {
		if len(texts) != 7 {
			t.Errorf("Incomplete translations for %s", key)
		}
		for i, text := range texts {
			if strings.TrimSpace(text) == "" {
				t.Errorf("Empty %s at %d", key, i)
			}
		}
	}
}

func project() *Project {
	return &Project{ID: "ZE0026", Title: "Test", Folders: []Folder{
		{"02-CAD", "tree", "ZE0026", 2, []string{"prtz", "asmz", "drwz"}, []Range{{"jan1", 1, 1, false}, {"jan2", 2, 2, false}}},
		{"OEM", "line", "K-", 6, []string{"prtz", "asmz"}, []Range{{"jan1", 100, 199, false}}},
		{"Docs", "docs", "ZE-BP202619-CN", 2, []string{"pdf"}, []Range{{"jan2", 1, 99, false}}},
	}}
}
func TestTrial(t *testing.T) {
	home := t.TempDir()
	s, e := openStore(home)
	if e != nil {
		t.Fatal(e)
	}
	i := 0
	run := func(u string, q Request, want string) Result {
		t.Helper()
		i++
		if q.ID == "" {
			q.ID = fmt.Sprintf("trial-%d", i)
		}
		q.Project = "ZE0026"
		// Exercise the same serialization boundary as two independently connected clients.
		a, e := s.execute(u, q)
		if e != nil {
			a = report(e)
		}
		if a.Error != want {
			t.Fatalf("%s %s expected %q, got %q with %s", u, q.Op, want, a.Error, a.Detail)
		}
		return a
	}
	setup := project()
	run("eva", Request{Op: "setup", Setup: setup}, "")
	run("eva", Request{Op: "setup", Setup: project()}, "conflict")
	edit := project()
	edit.Config = s.state.Projects[edit.ID].Config
	run("eva", Request{Op: "setup", Setup: edit}, "")
	run("eva", Request{Op: "setup", Setup: edit}, "conflict")
	overlap := project()
	overlap.Folders[0].Ranges[1].From = 1
	run("eva", Request{Op: "setup", Setup: overlap}, "overlap")
	const a = "02-CAD/ZE0026-0102-0301.prtz"
	const b = "02-CAD/ZE0026-0200-0000.asmz"
	const c = "02-CAD/ZE0026-0000-0000.asmz"
	put := func(path string, base int, data string) Request {
		return Request{Op: "checkin", Message: "Part", Items: []Input{{Path: path, Base: base, Data: []byte(data)}}}
	}
	run("jan1", put("02-CAD/ZE0026-0102-0301.00.prtz", 0, "data"), "extension")
	run("jan1", put("02-CAD/ZE0026-0102-0300.prtz", 0, "data"), "name")
	run("jan1", put("OEM/K-000101.prtz", 0, "data"), "")
	run("jan2", put("Docs/ZE-BP202619-CN01.pdf", 0, "data"), "")
	run("jan2", put(a, 0, "data"), "range")
	run("iva", put(a, 0, "data"), "denied")
	q := put(a, 0, "first")
	q.ID = "replay"
	run("jan1", q, "")
	run("jan1", q, "")
	q.Message = "changed"
	run("jan1", q, "retry")
	if len(run("jan2", Request{Op: "state"}, "").Projects[0].Files[a]) != 0 {
		t.Fatal("Peer saw pending data")
	}
	run("iva", Request{Op: "get", Refs: map[string]int{a: 1}}, "dependency")
	dep := put(b, 0, "\"ZE0026-0102-0301.prtz\"")
	run("jan2", dep, "dependency")
	dep.Items[0].Deps = map[string]int{a: 1}
	run("jan2", dep, "dependency")
	run("eva", dep, "")
	parent := put(c, 0, "\"ZE0026-0200-0000.asmz\"")
	parent.Items[0].Deps = map[string]int{b: 1}
	run("eva", parent, "")
	approval := Request{Op: "approve", Refs: map[string]int{b: 1, c: 1}, Expected: map[string]int{b: 0, c: 0}}
	run("eva", approval, "dependency")
	if len(s.state.Projects["ZE0026"].Main) > 0 {
		t.Fatal("Partial publication")
	}
	approval.Refs[a] = 1
	approval.Expected[a] = 0
	approval.ID = "publish"
	run("eva", approval, "")
	run("eva", approval, "")
	if len(run("iva", Request{Op: "get", Refs: map[string]int{c: 1}}, "").Data) != 3 {
		t.Fatal("Incomplete history")
	}
	run("jan1", Request{Op: "reserve", Refs: map[string]int{a: 1}}, "")
	run("eva", put(a, 1, "blocked"), "locked")
	run("jan1", Request{Op: "unlock", Refs: map[string]int{a: 1}}, "")
	run("jan1", put(a, 1, "two"), "")
	run("eva", put(a, 1, "three"), "")
	var wg sync.WaitGroup
	results := make(chan error, 2)
	for _, n := range []int{2, 3} {
		wg.Add(1)
		go func() {
			defer wg.Done()
			_, e := s.execute("eva", Request{Op: "approve", ID: fmt.Sprint("race", n), Project: "ZE0026", Refs: map[string]int{a: n}, Expected: map[string]int{a: 1}})
			results <- e
		}()
	}
	wg.Wait()
	close(results)
	count := 0
	for e := range results {
		if e == nil {
			count++
		} else if report(e).Error != "conflict" {
			t.Fatal(e)
		}
	}
	if count != 1 {
		t.Fatal("Expected one winner")
	}
	s, e = openStore(home)
	if e != nil {
		t.Fatal(e)
	}
	old := run("iva", Request{Op: "get", Refs: map[string]int{c: 1}}, "")
	if string(old.Data[a]) != "first" {
		t.Fatal("Lost pinned assembly revision")
	}
	losing := 5 - s.state.Projects["ZE0026"].Main[a]
	reject := Request{Op: "return", Refs: map[string]int{a: losing}}
	run("eva", reject, "reason")
	reject.Message = "Update"
	run("eva", reject, "")
	if len(run("eva", Request{Op: "archive"}, "").Preview) != 1 {
		t.Fatal("Unprotected history")
	}
	run("jan1", Request{Op: "archive"}, "denied")
	run("jan1", put(a, 1, "stale"), "conflict")
}
func TestLocalConflict(t *testing.T) {
	s, e := openStore(t.TempDir())
	if e != nil {
		t.Fatal(e)
	}
	w := worktree{home: t.TempDir()}
	const path = "02-CAD/ZE0026-0102-0301.prtz"
	run := func(q Request) Result {
		t.Helper()
		q.Project = "ZE0026"
		q.ID = token()[:32]
		r, e := w.call("eva", q, s.execute)
		if e != nil {
			t.Fatal(e)
		}
		return r
	}
	run(Request{Op: "setup", Setup: project()})
	put := func(n int) {
		run(Request{Op: "checkin", Message: "Edit", Items: []Input{{Path: path, Base: n - 1, Data: []byte{byte(n)}}}})
		run(Request{Op: "approve", Refs: map[string]int{path: n}, Expected: map[string]int{path: n - 1}})
	}
	put(1)
	local := run(Request{Op: "sync", Refs: map[string]int{path: 1}})
	file := filepath.Join(local.Root, path)
	if err := os.WriteFile(file, []byte("editing"), 0600); err != nil {
		t.Fatal(err)
	}
	put(2)
	_, e = w.call("eva", Request{Op: "sync", Project: "ZE0026", Refs: map[string]int{path: 2}}, s.execute)
	b, err := os.ReadFile(file)
	if e == nil || report(e).Error != "local" || err != nil || string(b) != "editing" {
		t.Fatal("Edited copy overwritten")
	}
}
