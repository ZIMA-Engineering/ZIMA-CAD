package main

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"net/http"
	"os"
	"path"
	"path/filepath"
	"strconv"
	"strings"
	"time"
)

type manifest struct {
	Path, Sum string
	Size      int64
}
type status struct {
	Current string
	Offset  int64
}

func publishable(p string) bool {
	if !fs.ValidPath(p) || len(p) > 2048 {
		return false
	}
	if dir, file, ok := strings.Cut("/"+p, "/0000-index/"); ok {
		if (dir != "" && !visiblePath(dir[1:])) || !visiblePath(file) {
			return false
		}
		ext := strings.ToLower(path.Ext(file))
		if strings.HasPrefix(file, "thumbnails/") {
			return strings.Count(file, "/") == 1 && (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".webp")
		}
		return file == "metadata.ini" || file == "files.ini" || !strings.Contains(file, "/") && strings.HasPrefix(file, "index") && ext == ".html"
	}
	if !visiblePath(p) {
		return false
	}
	switch strings.ToLower(path.Base(p)) {
	case "config.ini", "credentials.ini", "credentials.json", "accounts.json", "id_rsa", "id_ed25519", "desktop.ini", "thumbs.db", "ftp-server.conf":
		return false
	}
	switch strings.ToLower(path.Ext(p)) {
	case ".key", ".pem", ".pfx", ".p12", ".part", ".env":
		return false
	}
	return true
}
func checksum(in io.Reader) (string, error) {
	h := sha256.New()
	_, err := io.Copy(h, in)
	return hex.EncodeToString(h.Sum(nil)), err
}
func (s *server) device(r *http.Request) (device, bool) {
	token, ok := strings.CutPrefix(r.Header.Get("Authorization"), "Bearer ")
	if !ok || len(token) < 32 {
		return device{}, false
	}
	hash := digest(token)
	s.Lock()
	defer s.Unlock()
	for _, d := range s.db.Devices {
		if d.Key == hash {
			return d, true
		}
	}
	return device{}, false
}
func (s *server) existing(p string) (string, error) {
	_, err := safeStat(s.root, p)
	if errors.Is(err, fs.ErrNotExist) {
		return "", nil
	}
	if err != nil {
		return "", err
	}
	f, err := safeOpen(s.root, p, false)
	if err != nil {
		return "", err
	}
	defer f.Close()
	return checksum(f)
}
func (s *server) publish(w http.ResponseWriter, r *http.Request) {
	d, ok := s.device(r)
	if !ok {
		reject(w, 403)
		return
	}
	select {
	case s.uploads <- true:
		defer func() { <-s.uploads }()
	default:
		reject(w, 429)
		return
	}
	q := r.URL.Query()
	p, sum := q.Get("p"), q.Get("sum")
	if q.Get("directory") == "1" {
		if !visiblePath(p) {
			reject(w, 400)
			return
		}
		s.publishing.Lock()
		defer s.publishing.Unlock()
		if _, ok := s.device(r); !ok {
			reject(w, 403)
			return
		}
		key := path.Join(d.Source, p)
		info, e := safeStat(s.root, key)
		if e == nil && info.IsDir() {
			reply(w, true)
			return
		}
		if !errors.Is(e, fs.ErrNotExist) {
			reject(w, 409)
			return
		}
		if r.URL.Path == "/api/plan" {
			reply(w, false)
			return
		}
		if !room(s.state, 0) || s.root.MkdirAll(key, 0700) != nil {
			reject(w, 507)
			return
		}
		reply(w, true)
		return
	}
	size, e := strconv.ParseInt(q.Get("size"), 10, 64)
	b, err := hex.DecodeString(sum)
	if !publishable(p) || e != nil || size < 0 || size > 1<<40 || err != nil || len(b) != 32 {
		reject(w, 400)
		return
	}
	key := path.Join(d.Source, p)
	part := filepath.Join(s.state, "incoming-"+digest(d.ID+"/"+key+"/"+sum))
	s.publishing.Lock()
	defer s.publishing.Unlock()
	if _, ok := s.device(r); !ok {
		reject(w, 403)
		return
	}
	var offset int64
	if fi, err := os.Stat(part); err == nil {
		offset = fi.Size()
	}
	if r.URL.Path == "/api/plan" {
		prev, err := s.existing(key)
		if err != nil {
			reject(w, 409)
			return
		}
		reply(w, status{prev, offset})
		return
	}
	expected, err := strconv.ParseInt(q.Get("offset"), 10, 64)
	if err != nil || expected != offset || r.ContentLength < 0 || r.ContentLength > 8<<20 || offset+r.ContentLength > size {
		reject(w, 409)
		return
	}
	if !room(s.state, size-offset) {
		reject(w, 507)
		return
	}
	if offset == 0 {
		prev, err := s.existing(key)
		if err != nil || prev != q.Get("previous") {
			reject(w, 409)
			return
		}
	}
	f, err := os.OpenFile(part, os.O_CREATE|os.O_APPEND|os.O_WRONLY, 0600)
	if err != nil {
		reject(w, 507)
		return
	}
	ctl := http.NewResponseController(w)
	_ = ctl.SetReadDeadline(time.Now().Add(2 * time.Minute))
	defer ctl.SetReadDeadline(time.Time{})
	n, err := io.CopyN(f, r.Body, r.ContentLength)
	if err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		reject(w, 507)
		return
	}
	if offset+n < size {
		reply(w, true)
		return
	}
	check, err := os.Open(part)
	if err != nil {
		reject(w, 500)
		return
	}
	actual, err := checksum(check)
	check.Close()
	if err != nil || actual != sum {
		os.Remove(part)
		reject(w, 422)
		return
	}
	for dir := path.Dir(key); dir != "."; dir = path.Dir(dir) {
		if _, err := safeStat(s.root, dir); err != nil && !errors.Is(err, fs.ErrNotExist) {
			reject(w, 403)
			return
		}
	}
	if s.root.MkdirAll(path.Dir(key), 0700) != nil {
		reject(w, 507)
		return
	}
	prev, err := s.existing(key)
	if err != nil || prev != q.Get("previous") {
		reject(w, 409)
		return
	}
	if _, ok = s.device(r); !ok {
		reject(w, 403)
		return
	}
	// The service is the only writer to its private directory tree.
	audit, err := os.OpenFile(filepath.Join(s.state, "deliveries.jsonl"), os.O_CREATE|os.O_APPEND|os.O_WRONLY, 0600)
	if err != nil {
		reject(w, 507)
		return
	}
	defer audit.Close()
	if err = os.Rename(part, filepath.Join(s.root.Name(), filepath.FromSlash(key))); err != nil {
		reject(w, 507)
		return
	}
	if err = json.NewEncoder(audit).Encode(map[string]any{"time": time.Now().UTC(), "identity": d.Identity, "device": d.ID, "source": d.Source, "path": p, "sha256": sum, "bytes": size}); err != nil {
		fmt.Fprintln(os.Stderr, "Delivery audit write failed")
		reject(w, 507)
		return
	}
	reply(w, true)
}
