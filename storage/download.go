package main

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"io"
	"io/fs"
	"net/http"
	"net/url"
	"os"
	"path"
	"path/filepath"
	"strings"
	"time"
)

// A publisher has no implicit read permission. The operator opts in individual
// device IDs in private state. Pairing again does not inherit an old grant.
func (s *server) mayDownload(r *http.Request, d device) bool {
	current, ok := s.device(r)
	if !ok || d != current {
		return false
	}
	info, err := os.Lstat(filepath.Join(s.state, "download-"+d.ID))
	return err == nil && info.Mode().IsRegular()
}

type revision struct {
	Path, Sum      string
	Size, Modified int64
	Directory      bool
}

func (s *server) deviceDownload(w http.ResponseWriter, r *http.Request) {
	d, ok := s.device(r)
	if !ok {
		reject(w, 403)
		return
	}
	if r.URL.Path == "/api/download/device" {
		reply(w, d.ID)
		return
	}
	if !s.mayDownload(r, d) {
		reject(w, 401)
		return
	}
	select {
	case s.archives <- true:
		defer func() { <-s.archives }()
	default:
		reject(w, 429)
		return
	}
	name := r.URL.Query().Get("p")
	if r.URL.Path == "/api/download/file" {
		if !publishable(name) {
			reject(w, 400)
			return
		}
		f, e := safeOpen(s.root, path.Join(d.Source, name), false)
		if e != nil {
			reject(w, 404)
			return
		}
		defer f.Close()
		w.Header().Set("Content-Type", "application/octet-stream")
		w.Header().Set("Content-Disposition", "attachment")
		_, _ = io.Copy(w, guarded{f, func() bool { return s.mayDownload(r, d) }})
		return
	}
	if name != "." && !visiblePath(name) {
		reject(w, 400)
		return
	}
	folder := path.Join(d.Source, name)
	if fi, e := safeStat(s.root, folder); e != nil || !fi.IsDir() {
		reject(w, 404)
		return
	}
	list := []revision{}
	err := fs.WalkDir(s.root.FS(), folder, func(key string, item fs.DirEntry, err error) error {
		if err != nil {
			return err
		}
		if key == folder {
			return nil
		}
		if r.Context().Err() != nil {
			return r.Context().Err()
		}
		rel := strings.TrimPrefix(key, d.Source+"/")
		if !validPath(rel, true) {
			if item.IsDir() {
				return fs.SkipDir
			}
			return nil
		}
		if len(list) >= 250000 {
			return fs.ErrInvalid
		}
		if item.IsDir() {
			list = append(list, revision{Path: rel, Directory: true})
			return nil
		}
		if !item.Type().IsRegular() || !publishable(rel) {
			return nil
		}
		f, e := safeOpen(s.root, key, false)
		if e != nil {
			return e
		}
		defer f.Close()
		info, e := f.Stat()
		if e != nil {
			return e
		}
		sum, e := checksum(f)
		if e != nil {
			return e
		}
		list = append(list, revision{Path: rel, Sum: sum, Size: info.Size(), Modified: info.ModTime().UnixNano()})
		return nil
	})
	if err != nil {
		reject(w, 409)
		return
	}
	if !s.mayDownload(r, d) {
		reject(w, 403)
		return
	}
	reply(w, list)
}

func fetch(base, token, route, name string, consume func(io.Reader) error) error {
	req, err := http.NewRequest("POST", base+"/api/download/"+route+"?p="+url.QueryEscape(name), nil)
	if err != nil {
		return errors.New("request")
	}
	req.Header.Set("Authorization", "Bearer "+token)
	resp, err := transport.Do(req)
	if err != nil {
		return errors.New("network")
	}
	defer resp.Body.Close()
	switch resp.StatusCode {
	case 200:
		return consume(resp.Body)
	case 401:
		return errors.New("download-denied")
	case 403:
		return errors.New("pair")
	case 404:
		return errors.New("absent")
	case 409:
		return errors.New("changed")
	case 429, 502, 503, 504:
		return errors.New("network")
	}
	return errors.New("download")
}

func localRevision(root *os.Root, name string) (revision, error) {
	info, err := safeStat(root, name)
	if errors.Is(err, fs.ErrNotExist) {
		return revision{}, nil
	}
	if err != nil {
		return revision{}, err
	}
	if info.IsDir() {
		return revision{Path: name, Directory: true}, nil
	}
	f, err := safeOpen(root, name, false)
	if err != nil {
		return revision{}, err
	}
	defer f.Close()
	sum, err := checksum(f)
	return revision{Path: name, Size: info.Size(), Modified: info.ModTime().UnixNano(), Sum: sum}, err
}

func lockedFolder(root *os.Root, dir string) bool {
	file := path.Join(dir, "0000-index/metadata.ini")
	if _, e := safeStat(root, file); errors.Is(e, fs.ErrNotExist) {
		return false
	}
	f, e := safeOpen(root, file, false)
	if e != nil {
		return true
	}
	defer f.Close()
	data, e := io.ReadAll(io.LimitReader(f, 1<<20))
	if e != nil {
		return true
	}
	m := parse(data)
	for _, key := range []string{"directory/preventremoval", "directory/preventparameteredit"} {
		if v := strings.ToLower(m[key]); v != "" && v != "false" && v != "0" {
			return true
		}
	}
	return false
}

type downloadItem struct{ remote, local revision }

func (q *request) download(root *os.Root, base string, auth pairing, p preview, key string) (preview, error) {
	var entries []revision
	err := q.retry(func(bool) error {
		entries = nil
		return fetch(base, auth.Token, "list", p.Folder, func(r io.Reader) error {
			dec := json.NewDecoder(io.LimitReader(r, 256<<20))
			if dec.Decode(&entries) != nil || entries == nil || dec.Decode(&struct{}{}) != io.EOF {
				return errors.New("response")
			}
			return nil
		})
	})
	if err != nil {
		return p, err
	}
	hash := sha256.New()
	enc := json.NewEncoder(hash)
	enc.Encode("download")
	enc.Encode(key)
	enc.Encode(p)
	enc.Encode(q.Root)
	enc.Encode(q.Exclude)
	var todo []downloadItem
	blocked := map[string]bool{}
	for dir := p.Folder; ; dir = path.Dir(dir) {
		if lockedFolder(root, dir) {
			return p, errors.New("protected")
		}
		if dir == "." {
			break
		}
	}
	seen := map[string]bool{strings.ToLower(p.Folder): true}
	for index, remote := range entries {
		name := remote.Path
		lower := strings.ToLower(name)
		if !validPath(name, true) || !filepath.IsLocal(filepath.FromSlash(name)) ||
			(p.Folder != "." && !strings.HasPrefix(name, p.Folder+"/")) ||
			!seen[strings.ToLower(path.Dir(name))] || seen[lower] ||
			(!remote.Directory && (!publishable(name) || remote.Size < 0 || remote.Size > 1<<40 || len(remote.Sum) != 64)) {
			return p, errors.New("response")
		}
		if q.report != nil {
			q.report(progressEvent{Phase: "check", Path: name, Index: index + 1, Total: len(entries)})
		}
		seen[lower] = true
		if blocked[path.Dir(name)] {
			blocked[name] = true
			continue
		}
		skip := func(reason string) {
			blocked[name] = true
			p.Skipped++
			if q.Details && q.Fingerprint == "" {
				p.SkippedItems = append(p.SkippedItems, skippedItem{name, reason, remote.Directory})
			}
		}
		excluded := false
		for _, other := range q.Exclude {
			if strings.EqualFold(name, other) || strings.HasPrefix(lower, strings.ToLower(other)+"/") {
				excluded = true
				break
			}
		}
		if excluded {
			skip("source")
			continue
		}
		local, e := localRevision(root, name)
		enc.Encode(remote)
		enc.Encode(local)
		if e != nil || local.Path != "" && local.Directory != remote.Directory {
			skip("protected")
			continue
		}
		if remote.Directory {
			if local.Directory {
				if lockedFolder(root, name) {
					skip("protected")
				}
				continue
			}
			p.Folders++
		} else {
			switch {
			case remote.Sum == local.Sum:
				p.Same++
				continue
			case local.Path == "":
				p.New++
			case remote.Modified <= local.Modified:
				skip("newer")
				continue
			default:
				p.Changed++
			}
			p.Bytes += remote.Size
		}
		enc.Encode("install")
		todo = append(todo, downloadItem{remote, local})
	}
	p.Fingerprint = hex.EncodeToString(hash.Sum(nil))
	if q.Fingerprint == "" {
		return p, nil
	}
	if q.Fingerprint != p.Fingerprint {
		return p, errors.New("changed")
	}
	for i, item := range todo {
		if q.report != nil {
			phase := "download"
			if item.remote.Directory {
				phase = "folder"
			}
			q.report(progressEvent{Phase: phase, Path: item.remote.Path, Index: i + 1, Total: len(todo)})
		}
		if item.remote.Directory {
			if err := root.Mkdir(item.remote.Path, 0700); err != nil {
				return p, errors.New("changed")
			}
			continue
		}
		if err := q.retry(func(bool) error { return item.install(root, base, auth.Token) }); err != nil {
			return p, err
		}
	}
	return p, nil
}

func (i downloadItem) install(root *os.Root, base, token string) error {
	name := i.remote.Path
	dir := path.Dir(name)
	if info, e := safeStat(root, dir); e != nil || !info.IsDir() {
		return errors.New("changed")
	}
	parent, e := root.OpenRoot(dir)
	if e != nil {
		return errors.New("write")
	}
	defer parent.Close()
	tmp := ".zc-" + random(16) + ".part"
	f, e := parent.OpenFile(tmp, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if e != nil {
		return errors.New("write")
	}
	defer parent.Remove(tmp)
	defer f.Close()
	err := fetch(base, token, "file", name, func(r io.Reader) error {
		h := sha256.New()
		n, e := io.Copy(io.MultiWriter(f, h), io.LimitReader(r, i.remote.Size+1))
		if e != nil {
			return errors.New("network")
		}
		if n != i.remote.Size || hex.EncodeToString(h.Sum(nil)) != i.remote.Sum {
			return errors.New("changed")
		}
		return nil
	})
	if err != nil {
		return err
	}
	if f.Sync() != nil || f.Close() != nil {
		return errors.New("write")
	}
	when := time.Unix(0, i.remote.Modified)
	if parent.Chtimes(tmp, when, when) != nil {
		return errors.New("write")
	}
	current, e := localRevision(root, name)
	if e != nil || current != i.local {
		return errors.New("changed")
	}
	if current.Path == "" {
		// Do not replace a newly created local file even if it appeared during the transfer.
		if parent.Link(tmp, path.Base(name)) != nil {
			return errors.New("write")
		}
	} else if parent.Rename(tmp, path.Base(name)) != nil {
		return errors.New("write")
	}
	return nil
}
