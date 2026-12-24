package main

import (
	"os"
	"path/filepath"
	"testing"
)

func TestWorkingAssemblyDependencies(t *testing.T) {
	s, err := openStore(t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	w := worktree{home: t.TempDir()}
	run := func(q Request, want string) Result {
		t.Helper()
		q.Project = "ZE0026"
		q.ID = token()[:32]
		res, err := w.call("eva", q, s.execute)
		if err != nil {
			res = report(err)
		}
		if res.Error != want {
			t.Fatalf("%s expected %q, got %q with %q", q.Op, want, res.Error, res.Detail)
		}
		return res
	}
	const a = "02-CAD/ZE0026-0102-0301.prtz"
	const b = "02-CAD/ZE0026-0102-0300.asmz"
	const c = "02-CAD/ZE0026-0000-0000.asmz"
	run(Request{Op: "setup", Setup: project()}, "")
	run(Request{Op: "checkin", Message: "Baseline", Items: []Input{
		{Path: a, Data: []byte("original")},
		{Path: b, Data: []byte("\"ZE0026-0102-0301.prtz\"")},
		{Path: c, Data: []byte("\"ZE0026-0102-0300.asmz\"")},
	}}, "")
	run(Request{Op: "approve", Refs: map[string]int{a: 1, b: 1, c: 1}, Expected: map[string]int{a: 0, b: 0, c: 0}}, "")
	local := run(Request{Op: "sync", Refs: map[string]int{c: 1}}, "")
	for _, file := range []string{a, b, c} {
		path := filepath.Join(local.Root, file)
		data, err := os.ReadFile(path)
		if err != nil || os.WriteFile(path, append(data, ' '), 0600) != nil {
			t.Fatal("failed to modify fixture")
		}
	}
	submit := func(want string, paths ...string) Result {
		q := Request{Op: "submit", Message: "Changed local geometry"}
		for _, path := range paths {
			q.Items = append(q.Items, Input{Path: path, Base: 1})
		}
		return run(q, want)
	}
	raw := Request{Op: "checkin", Message: "File picker", Items: []Input{{Path: b, Base: 1, Data: []byte("\"ZE0026-0102-0301.prtz\""), Deps: map[string]int{a: 1}}}}
	if x := run(raw, "dirtyDependency"); x.Detail != a {
		t.Fatal(x)
	}
	if x := submit("dirtyDependency", b); x.Detail != a {
		t.Fatal(x)
	}
	if x := submit("dirtyDependency", c); x.Detail != b {
		t.Fatal(x)
	}
	if err := os.WriteFile(filepath.Join(local.Root, b), []byte("\"ZE0026-0102-0301.prtz\""), 0600); err != nil {
		t.Fatal(err)
	}
	if x := submit("dirtyDependency", c); x.Detail != a || len(x.Required) != 2 || x.Required[0] != b || x.Required[1] != a {
		t.Fatal(x)
	}
	if x := submit("dirtyDependency", c, a); x.Detail != b {
		t.Fatal(x)
	}
	if len(s.state.Projects["ZE0026"].Files[c]) != 1 {
		t.Fatal("Failed check-in left a revision")
	}
	submit("", c, b, a)
	p := s.state.Projects["ZE0026"]
	if p.at(c, 2).Deps[b] != 2 || p.at(b, 2).Deps[a] != 2 {
		t.Fatal("Incomplete batch references")
	}
	run(Request{Op: "approve", Refs: map[string]int{a: 2, b: 2, c: 2}, Expected: map[string]int{a: 1, b: 1, c: 1}}, "")
	historical := run(Request{Op: "inspect", Refs: map[string]int{c: 1}}, "")
	orig, err := os.ReadFile(filepath.Join(historical.Root, a))
	if err != nil || string(orig) != "original" {
		t.Fatal("Historical assembly lost its original component")
	}
}
