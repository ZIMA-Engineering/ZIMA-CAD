package main

import (
	"encoding/json"
	"errors"
	"os"
	"path/filepath"
	"strings"
	"sync"
)

type base struct {
	N    int
	Hash string
}
type worktree struct {
	home string
	mu   sync.Mutex
}
type remote func(string, Request) (Result, error)

func (w *worktree) call(user string, r Request, send remote) (Result, error) {
	w.mu.Lock()
	defer w.mu.Unlock()
	if r.Op != "sync" && r.Op != "inspect" && r.Op != "submit" && r.Op != "state" {
		return send(user, r)
	}
	state, e := send(user, Request{Op: "state"})
	if e != nil {
		return Result{}, e
	}
	var p *Project
	for _, project := range state.Projects {
		if project.ID == r.Project {
			p = project
		}
	}
	if p == nil && r.Op == "state" {
		return state, nil
	}
	if p == nil {
		return send(user, r)
	}
	dir := filepath.Join(w.home, user, p.ID)
	if e = os.MkdirAll(dir, 0700); e != nil {
		return Result{}, e
	}
	root, e := os.OpenRoot(dir)
	if e != nil {
		return Result{}, e
	}
	defer root.Close()
	ledger := filepath.Join(w.home, user, p.ID+".json")
	index := map[string]base{}
	b, e := os.ReadFile(ledger)
	if e == nil {
		if e = json.Unmarshal(b, &index); e != nil {
			return Result{}, e
		}
	} else if !errors.Is(e, os.ErrNotExist) {
		return Result{}, e
	}
	if r.Op == "sync" || r.Op == "inspect" {
		data, e := send(user, Request{Op: "get", Project: r.Project, Refs: r.Refs})
		if e != nil {
			return Result{}, e
		}
		preview := r.Op == "inspect"
		if preview {
			if !validID(r.ID) {
				return Result{}, fail("invalid")
			}
			dir = filepath.Join(w.home, user, ".review", p.ID, r.ID)
			if e = os.MkdirAll(dir, 0700); e != nil {
				return Result{}, e
			}
			review, e := os.OpenRoot(dir)
			if e != nil {
				return Result{}, e
			}
			defer review.Close()
			root = review
		}
		hashes := map[string]string{}
		for f, b := range data.Data {
			if err := p.accept("eva", f); err != nil {
				return Result{}, err
			}
			n := data.Preview[f]
			if !preview && (p.Main[f] != n || index[f].N > n) {
				return Result{}, fail("snapshot", f)
			}
			prior, err := root.ReadFile(f)
			if err == nil {
				hashes[f] = sha(prior)
				if hashes[f] != sha(b) && (preview || index[f].Hash != hashes[f]) {
					return Result{}, fail("local", f)
				}
			} else if !errors.Is(err, os.ErrNotExist) {
				return Result{}, err
			}
		}
		for f, b := range data.Data {
			if hashes[f] != sha(b) {
				if err := root.MkdirAll(filepath.Dir(f), 0700); err != nil {
					return Result{}, err
				}
				tmp := f + "." + token()
				if err := root.WriteFile(tmp, b, 0600); err != nil {
					return Result{}, err
				}
				defer root.Remove(tmp)
				// Refuse to overwrite any edit made during the transfer.
				old, err := root.ReadFile(f)
				if err == nil && sha(old) != hashes[f] || err != nil && (!errors.Is(err, os.ErrNotExist) || hashes[f] != "") {
					return Result{}, fail("local", f)
				}
				if err := root.Rename(tmp, f); err != nil {
					return Result{}, err
				}
			}
			index[f] = base{data.Preview[f], sha(b)}
		}
		if preview {
			return Result{Root: dir}, nil
		}
		b, err := json.Marshal(index)
		if err != nil {
			return Result{}, err
		}
		if err = atomic(ledger, b); err != nil {
			return Result{}, err
		}
		r.Op = "state"
	}
	if r.Op == "submit" {
		for i := range r.Items {
			f := &r.Items[i]
			if err := p.accept(user, f.Path); err != nil {
				return Result{}, err
			}
			if index[f.Path].N != f.Base {
				return Result{}, fail("conflict", f.Path)
			}
			b, err := root.ReadFile(f.Path)
			if err != nil {
				return Result{}, err
			}
			f.Data = b
			refs, err := dependencies(*f)
			if err != nil {
				return Result{}, err
			}
			f.Deps = map[string]int{}
			for k := range refs {
				f.Deps[k] = index[k].N
			}
		}
		r.Op = "checkin"
	}
	if r.Op != "state" {
		return send(user, r)
	}
	state.Files = map[string]Local{}
	state.Root = dir
	for _, f := range p.Folders {
		if err := root.MkdirAll(f.Name, 0700); err != nil {
			return Result{}, err
		}
		entries, err := root.Open(f.Name)
		if err != nil {
			return Result{}, err
		}
		list, err := entries.ReadDir(-1)
		entries.Close()
		if err != nil {
			return Result{}, err
		}
		for _, item := range list {
			path := f.Name + "/" + item.Name()
			if !item.Type().IsRegular() || strings.HasPrefix(item.Name(), ".") || p.accept("eva", path) != nil {
				continue
			}
			info, err := item.Info()
			if err != nil || info.Size() > 32<<20 {
				continue
			}
			local, err := root.ReadFile(path)
			if err != nil {
				return Result{}, err
			}
			prior := index[path]
			kind := "current"
			if prior.N == 0 {
				kind = "new"
			} else if sha(local) != prior.Hash {
				kind = "changed"
			}
			if p.Main[path] > prior.N {
				if kind == "current" {
					kind = "update"
				} else {
					kind = "conflict"
				}
				for _, v := range p.Files[path] {
					if v.N == p.Main[path] && v.Hash == sha(local) {
						kind = "update"
					}
				}
			}
			state.Files[path] = Local{prior.N, kind}
		}
	}
	return state, nil
}
