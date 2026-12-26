package main

import (
	"slices"
	"strconv"
	"strings"
)

// Use the same transaction, receipts and immutable version numbers as check-ins.
// Thread membership is snapshotted when the first message is sent.
type Group struct {
	Name, Lead, Project, Folder string
	Members                     []string
}
type Entry struct {
	Actor, At, Kind, Text string
	Refs                  map[string]int
}
type Topic struct {
	ID, Project, Kind, Target, Owner, User, Group, Folder, Status, Blocked string
	From, To                                                               int
	Audience                                                               []string
	Log                                                                    []Entry
}
type Board struct {
	Topics []*Topic
	Groups map[string]Group
	Skills map[string][]string
	Seen   map[string]int
}
type Action struct {
	Kind, Topic, Target, Group, Folder, Name string
	People, Skills                           []string
	From, To, Revision                       int
}

// Do not grant the group lead blanket access to all pending files.
func (v *Version) shareReview(user string) {
	if v.reviewers == nil {
		v.reviewers = map[string]bool{}
	}
	v.reviewers[user] = true
}
func (s *Store) indexReviews() {
	for _, t := range s.Board.Topics {
		p := s.Projects[t.Project]
		if p == nil {
			continue
		}
		for _, e := range t.Log {
			if e.Kind != "ready" && e.Kind != "addressed" {
				continue
			}
			for path, n := range e.Refs {
				if v := p.at(path, n); v != nil {
					v.shareReview(t.Owner)
				}
			}
		}
	}
}
func (t *Topic) includes(p *Project, path string) bool {
	folder, file, _ := strings.Cut(path, "/")
	if folder != t.Folder || p.accept(t.User, path) != nil {
		return false
	}
	for _, f := range p.Folders {
		if folder != f.Name {
			continue
		}
		stem, _, _ := strings.Cut(file, ".")
		num := strings.TrimPrefix(stem, f.Prefix)
		if f.Mode == "tree" {
			num = num[1:3]
		}
		n, err := strconv.Atoi(num)
		return err == nil && t.From <= n && n <= t.To
	}
	return false
}
func (b Board) scopedLead(user, project, folder string) bool {
	if role(user) == "lead" {
		return true
	}
	for _, g := range b.Groups {
		if g.Project == project && g.Lead == user && g.Folder == folder {
			return true
		}
	}
	return false
}
func (b Board) forUser(u string) Board {
	out := Board{Groups: b.Groups, Skills: b.Skills, Seen: map[string]int{}}
	for _, t := range b.Topics {
		if slices.Contains(t.Audience, u) || t.Kind == "assign" && b.scopedLead(u, t.Project, t.Folder) {
			out.Topics = append(out.Topics, t)
			out.Seen[t.ID] = b.Seen[u+":"+t.ID]
		}
	}
	return out
}
func (b Board) protect(p *Project, keep func(*Version)) {
	for _, t := range b.Topics {
		if t.Project != p.ID {
			continue
		}
		for _, e := range t.Log {
			for path, n := range e.Refs {
				keep(p.at(path, n))
			}
		}
	}
}
func (b Board) find(project, id string) *Topic {
	for _, t := range b.Topics {
		if t.ID == id && t.Project == project {
			return t
		}
	}
	return nil
}
func (b Board) canAssign(u, who string, p *Project, folder string) bool {
	if role(u) == "lead" {
		return true
	}
	for _, g := range b.Groups {
		if g.Lead == u && g.Project == p.ID && g.Folder == folder && slices.Contains(g.Members, who) {
			return true
		}
	}
	return false
}
func (b *Board) apply(u string, p *Project, r Request, at string) error {
	a := r.Action
	if a == nil || len(r.Message) > 1600 || len(a.People) > 100 || len(r.Refs) > 500 {
		return fail("invalid")
	}
	if len(r.Refs) > 0 && a.Kind != "note" && a.Kind != "issue" && a.Kind != "ready" && a.Kind != "addressed" {
		return fail("invalid")
	}
	if b.Seen == nil {
		b.Seen = map[string]int{}
	}
	text := strings.TrimSpace(r.Message)
	for _, x := range a.People {
		if role(x) == "" {
			return fail("denied")
		}
	}
	var f *Folder
	for i := range p.Folders {
		if p.Folders[i].Name == a.Folder {
			f = &p.Folders[i]
		}
	}
	t := b.find(p.ID, a.Topic)
	switch a.Kind {
	case "skills":
		if role(u) != "lead" || role(r.User) == "" || len(a.Skills) > 20 {
			return fail("denied")
		}
		for _, s := range a.Skills {
			if len(s) > 70 || strings.TrimSpace(s) == "" {
				return fail("invalid")
			}
		}
		if b.Skills == nil {
			b.Skills = map[string][]string{}
		}
		b.Skills[r.User] = a.Skills
		return nil
	case "group":
		if role(u) != "lead" || f == nil || role(r.User) == "" || role(r.User) == "reader" || strings.TrimSpace(a.Name) == "" || len(a.Name) > 100 || len(a.People) == 0 {
			return fail("invalid")
		}
		if b.Groups == nil {
			b.Groups = map[string]Group{}
		}
		id := a.Group
		if id == "" {
			id = r.ID
		} else if b.Groups[id].Project != p.ID {
			return fail("denied")
		}
		b.Groups[id] = Group{a.Name, r.User, p.ID, f.Name, a.People}
		return nil
	case "assign", "note", "issue":
		if text == "" || b.find(p.ID, r.ID) != nil {
			return fail("invalid")
		}
		t = &Topic{ID: r.ID, Project: p.ID, Kind: a.Kind, Owner: u, User: r.User, Group: a.Group, Audience: []string{u}}
		if a.Kind == "assign" {
			if f == nil || role(r.User) != "author" || u == r.User || !b.canAssign(u, r.User, p, a.Folder) {
				return fail("denied")
			}
			t.Folder, t.From, t.To, t.Status = f.Name, a.From, a.To, "assigned"
			found := false
			for _, x := range f.Ranges {
				if x.User == r.User && !x.Closed && x.From <= a.From && a.To <= x.To && a.From >= 0 && a.To >= a.From {
					found = true
				}
			}
			if !found {
				f.Ranges = append(f.Ranges, Range{r.User, a.From, a.To, false})
				if err := p.validate(); err != nil {
					return err
				}
				p.Config = r.ID
			}
			t.Audience = append(t.Audience, r.User)
		} else if a.Kind == "issue" {
			if role(r.User) == "" || r.User == u || len(a.People) > 0 || a.Group != "" {
				return fail("invalid")
			}
			if a.Target != "" {
				job := b.find(p.ID, a.Target)
				if job == nil || job.Kind != "assign" || job.User != r.User || !slices.Contains(job.Audience, u) && !b.scopedLead(u, p.ID, job.Folder) {
					return fail("denied")
				}
				t.Target = job.ID
			}
			t.Status = "open"
			t.Audience = append(t.Audience, r.User)
		} else {
			people := a.People
			if a.Group != "" {
				g := b.Groups[a.Group]
				if g.Project != p.ID || role(u) != "lead" && u != g.Lead && !slices.Contains(g.Members, u) {
					return fail("denied")
				}
				people = append(slices.Clone(g.Members), g.Lead)
			}
			for _, x := range people {
				if !slices.Contains(t.Audience, x) {
					t.Audience = append(t.Audience, x)
				}
			}
			if len(t.Audience) < 2 {
				return fail("selection")
			}
		}
		b.Topics = append(b.Topics, t)
	default:
		if t == nil || !slices.Contains(t.Audience, u) {
			return fail("denied")
		}
		if a.Revision != len(t.Log) {
			return fail("conflict")
		}
		switch a.Kind {
		case "seen":
			b.Seen[u+":"+t.ID] = a.Revision
			return nil
		case "reply":
			if text == "" {
				return fail("message")
			}
		case "working", "blocked", "resume", "ready":
			if t.Kind != "assign" || t.User != u || t.Status == "accepted" {
				return fail("denied")
			}
			if a.Kind == "blocked" {
				if text == "" {
					return fail("message")
				}
				t.Blocked = text
			} else if a.Kind == "resume" {
				t.Blocked = ""
			} else {
				if t.Blocked != "" {
					return fail("conflict")
				}
				if a.Kind == "ready" && len(r.Refs) == 0 {
					return fail("selection")
				}
				t.Status = a.Kind
			}
		case "accepted", "revise":
			if t.Kind != "assign" || t.Owner != u || t.Status != "ready" || t.Blocked != "" {
				return fail("denied")
			}
			if a.Kind == "revise" && text == "" {
				return fail("message")
			}
			t.Status = a.Kind
		case "addressed":
			if t.Kind != "issue" || u != t.User || t.Status != "open" {
				return fail("denied")
			}
			if len(r.Refs) == 0 {
				return fail("selection")
			}
			t.Status = a.Kind
		case "resolved", "reopen":
			if t.Kind != "issue" || u != t.Owner || a.Kind == "resolved" && t.Status != "addressed" || a.Kind == "reopen" && t.Status == "open" {
				return fail("denied")
			}
			t.Status = "open"
			if a.Kind == "resolved" {
				t.Status = "resolved"
			}
		default:
			return fail("invalid")
		}
	}
	for path, n := range r.Refs {
		v := p.at(path, n)
		if !visible(u, v) {
			return fail("selection")
		}
		if a.Kind == "ready" || a.Kind == "addressed" {
			if v.Author != u || v.Status == "returned" {
				return fail("selection")
			}
			if a.Kind == "ready" && !t.includes(p, path) {
				return fail("selection")
			}
			if a.Kind == "addressed" && len(t.Log[0].Refs) > 0 && t.Log[0].Refs[path] == 0 {
				return fail("selection")
			}
			if a.Kind == "addressed" && t.Log[0].Refs[path] >= n {
				return fail("conflict")
			}
			v.shareReview(t.Owner)
		}
		for _, recipient := range t.Audience {
			if !visible(recipient, v) {
				return fail("denied")
			}
		}
	}
	t.Log = append(t.Log, Entry{u, at, a.Kind, text, r.Refs})
	b.Seen[u+":"+t.ID] = len(t.Log)
	return nil
}
