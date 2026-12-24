package main

import (
	"encoding/json"
	"errors"
	"io"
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

// An unsubmitted dependency must match the pinned working copy throughout
// the chain. Including a grandchild also requires its intermediate parent.
func workingDependencies(root *os.Root, p *Project, index map[string]base, items []Input) error {
	selected := map[string]bool{}
	for _, item := range items {
		selected[item.Path] = true
	}
	checked := map[string]int{}
	var verify func(string, int, []string) error
	verify = func(path string, n int, parents []string) error {
		if selected[path] {
			if len(parents) > 0 {
				return problem{code: "dirtyDependency", detail: parents[len(parents)-1], required: parents}
			}
			return nil
		}
		v := p.at(path, n)
		if v == nil || index[path].N != n || index[path].Hash != v.Hash || p.Main[path] != n {
			return fail("dependency", path)
		}
		if checked[path] == n {
			return nil
		}
		b, err := root.ReadFile(path)
		if err != nil {
			return fail("dependency", path)
		}
		if sha(b) != v.Hash {
			return problem{code: "dirtyDependency", detail: path, required: append(parents, path)}
		}
		checked[path] = n
		for child, num := range v.Deps {
			if err := verify(child, num, append(parents, path)); err != nil {
				return err
			}
		}
		return nil
	}
	for _, item := range items {
		for path, num := range item.Deps {
			if err := verify(path, num, nil); err != nil {
				return err
			}
		}
	}
	return nil
}

func savedThumbnail(root *os.Root, path string, data []byte) []byte {
	dir, name := filepath.Split(path)
	f, err := root.Open(filepath.Join(dir, "0000-index", "thumbnails", name+".png"))
	if err != nil {
		return nil
	}
	defer f.Close()
	b, err := io.ReadAll(io.LimitReader(f, maxPreviewBytes+1))
	if err != nil || !previewMatches(b, sha(data)) {
		return nil
	}
	return b
}

func (w *worktree) call(user string, r Request, send remote) (Result, error) {
	w.mu.Lock()
	defer w.mu.Unlock()
	if r.Op != "sync" && r.Op != "inspect" && r.Op != "submit" && r.Op != "checkin" && r.Op != "state" {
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
			// A parent's bytes alone cannot identify its child geometry.
			// Render those previews from the checked-out snapshot instead.
			f.Thumbnail = nil
			if len(refs) == 0 {
				f.Thumbnail = savedThumbnail(root, f.Path, b)
			}
		}
		r.Op = "checkin"
	}
	if r.Op == "checkin" {
		// The file picker and the local checklist share the same guard.
		if err := workingDependencies(root, p, index, r.Items); err != nil {
			return Result{}, err
		}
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
			owner := p.Locks[path]
			state.Files[path] = Local{Base: prior.N, State: kind, CanSubmit: role(user) != "reader" && (owner == "" || owner == user) && p.accept(user, path) == nil}
		}
	}
	return state, nil
}
