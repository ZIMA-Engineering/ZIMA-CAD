package main

import (
	"fmt"
	"testing"
)

func TestBoardReview(t *testing.T) {
	home := t.TempDir()
	s, err := openStore(home)
	if err != nil {
		t.Fatal(err)
	}
	seq := 0
	run := func(u string, r Request, want string) Result {
		t.Helper()
		seq++
		if r.ID == "" {
			r.ID = fmt.Sprintf("event%d", seq)
		}
		r.Project = "ZE0026"
		out, e := s.execute(u, r)
		if e != nil {
			out = report(e)
		}
		if out.Error != want {
			t.Fatalf("%s %s %+v got %v wanted %q", u, r.Op, r.Action, e, want)
		}
		return out
	}
	run("eva", Request{Op: "setup", Setup: project()}, "")
	action := func(id, user, to string, a Action, refs map[string]int, want string) Result {
		t.Helper()
		return run(user, Request{Op: "collaborate", ID: id, User: to, Message: "proposal", Refs: refs, Action: &a}, want)
	}
	action("team", "eva", "jan2", Action{Kind: "group", Name: "Mechanical", Folder: "OEM", People: []string{"jan1"}}, nil, "")
	action("", "jan1", "jan2", Action{Kind: "assign", Folder: "OEM", From: 202, To: 210}, nil, "denied")
	action("task", "jan2", "jan1", Action{Kind: "assign", Folder: "OEM", From: 202, To: 210}, nil, "")
	const file = "OEM/K-000205.prtz"
	checkin := func(content string) {
		t.Helper()
		run("jan1", Request{Op: "checkin", Message: "proposal", Items: []Input{{Path: file, Data: []byte(content)}, {Path: "OEM/K-000101.prtz", Data: []byte("separate")}}}, "")
	}
	checkin("first")
	rev1 := map[string]int{file: 1}
	rev2 := map[string]int{file: 2}
	step := func(u, k, topic string, revision int, refs map[string]int, want string) Result {
		t.Helper()
		return action("", u, "", Action{Kind: k, Topic: topic, Revision: revision}, refs, want)
	}
	step("jan1", "blocked", "task", 1, nil, "")
	step("jan1", "ready", "task", 2, rev1, "conflict")
	step("jan1", "resume", "task", 2, nil, "")
	step("jan1", "ready", "task", 3, map[string]int{"OEM/K-000101.prtz": 1}, "selection")
	step("jan1", "ready", "task", 3, rev1, "")
	run("jan2", Request{Op: "get", Refs: rev1}, "")
	run("jan2", Request{Op: "get", Refs: map[string]int{"OEM/K-000101.prtz": 1}}, "dependency")
	action("issue", "jan2", "jan1", Action{Kind: "issue", Target: "task"}, rev1, "")
	if r := run("eva", Request{Op: "state"}, ""); len(r.Board.Topics) != 1 || r.Board.Topics[0].ID != "task" {
		t.Fatal("private feedback leaked")
	}
	step("eva", "reply", "issue", 1, nil, "denied")
	step("jan1", "seen", "issue", 1, nil, "")
	step("jan1", "addressed", "issue", 1, rev1, "conflict")
	checkin("updated")
	step("jan1", "addressed", "issue", 1, rev2, "")
	step("jan1", "resolved", "issue", 2, nil, "denied")
	step("jan2", "resolved", "issue", 1, nil, "conflict")
	step("jan2", "resolved", "issue", 2, nil, "")
	step("jan2", "revise", "task", 4, nil, "")
	step("jan1", "ready", "task", 5, rev2, "")
	step("jan2", "accepted", "task", 6, nil, "")
	action("teamnote", "jan2", "", Action{Kind: "note", Group: "team"}, nil, "")
	action("note", "eva", "", Action{Kind: "note", People: []string{"jan2", "iva"}}, nil, "")
	s, err = openStore(home)
	if err != nil {
		t.Fatal(err)
	}
	out := run("jan1", Request{Op: "state"}, "")
	if out.Projects[0].Config != "task" || len(out.Board.Topics) != 3 || out.Board.Topics[1].Status != "resolved" || out.Board.Topics[0].Status != "accepted" {
		t.Fatal("lost assignment, history or audience")
	}
	if x := run("jan2", Request{Op: "get", Refs: rev1}, ""); string(x.Data[file]) != "first" {
		t.Fatal("lost reviewed version")
	}
	if x := run("iva", Request{Op: "state"}, ""); len(x.Board.Topics) != 1 || x.Board.Topics[0].ID != "note" {
		t.Fatal("wrong recipients")
	}
	run("eva", Request{Op: "return", Message: "revise", Refs: rev1}, "")
	if run("eva", Request{Op: "archive"}, "").Preview[file] > 0 {
		t.Fatal("proposed removal of linked version")
	}
}
