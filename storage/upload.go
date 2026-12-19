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
	if !validPath(p, true) {
		return false
	}
	if strings.Contains("/"+p+"/", "/0000-index/") {
		switch strings.ToLower(path.Base(p)) {
		case "secret.txt", "passwords.txt", "passwords.ini":
			return false
		}
		switch strings.ToLower(path.Ext(p)) {
		case ".exe", ".dll", ".bat", ".cmd", ".ps1", ".lnk", ".com", ".msi", ".scr", ".vbs":
			return false
		}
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
	p := q.Get("p")
	if q.Get("directory") == "1" {
		if !validPath(p, true) {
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
	s.receive(w, r, d, p, "")
}

func (s *server) receive(w http.ResponseWriter, r *http.Request, d device, p, webUser string) {
	q := r.URL.Query()
	sum := q.Get("sum")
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
	if webUser != "" {
		u, ok := s.user(r)
		if !ok || u.ID != webUser || !s.webTarget(u, key, nil) {
			reject(w, 403)
			return
		}
		part = filepath.Join(s.state, "web-incoming-"+digest(webUser))
	} else if _, ok := s.device(r); !ok {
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
	var partID string
	if webUser != "" {
		if err != nil || expected < 0 || expected > size || r.ContentLength != min(size-expected, syncBlock) || expected%syncBlock != 0 ||
			size > 0 && expected == size {
			reject(w, 400)
			return
		}
		partID = digest(key + "\n" + sum + "\n" + q.Get("previous") + "\n" + q.Get("size"))
		if expected == 0 {
			offset = 0
		} else if pending := s.webParts[webUser]; pending == nil || pending.id != partID {
			reject(w, 409)
			return
		}
	}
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
	flags := os.O_CREATE | os.O_APPEND | os.O_WRONLY
	if webUser != "" && offset == 0 {
		flags |= os.O_TRUNC
	}
	f, err := os.OpenFile(part, flags, 0600)
	if err != nil {
		reject(w, 507)
		return
	}
	if webUser != "" {
		if previous := s.webParts[webUser]; previous != nil {
			previous.expiry.Stop()
			delete(s.webParts, webUser)
		}
		defer func() {
			if s.webParts[webUser] == nil {
				os.Remove(part)
			}
		}()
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
		if webUser != "" {
			s.rememberPart(webUser, part, partID)
		}
		reply(w, true)
		return
	}
	check, err := os.Open(part)
	if err != nil {
		reject(w, 500)
		return
	}
	actual := ""
	if webUser != "" {
		sum, actual, err = webHashes(check, size)
	} else {
		actual, err = checksum(check)
	}
	check.Close()
	if err != nil || actual != q.Get("sum") {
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
	prev, err := s.existing(key)
	if err != nil || prev != q.Get("previous") {
		reject(w, 409)
		return
	}
	if webUser != "" {
		// Hold the account lock through installation so revocation cannot
		// slip between the final permission check and the atomic rename.
		s.Lock()
		defer s.Unlock()
		u, ok := s.userLocked(r)
		if !ok || u.ID != webUser || !s.webTarget(u, key, nil) {
			reject(w, 403)
			return
		}
	} else if _, ok := s.device(r); !ok {
		reject(w, 403)
		return
	}
	if s.root.MkdirAll(path.Dir(key), 0700) != nil {
		reject(w, 507)
		return
	}
	// The service is the only writer to its private directory tree.
	audit, err := os.OpenFile(filepath.Join(s.state, "deliveries.jsonl"), os.O_CREATE|os.O_APPEND|os.O_WRONLY, 0600)
	if err != nil {
		reject(w, 507)
		return
	}
	defer audit.Close()
	if modified := q.Get("modified"); webUser == "" && modified != "" {
		ticks, e := strconv.ParseInt(modified, 10, 64)
		if e != nil || ticks <= 0 {
			reject(w, 400)
			return
		}
		when := time.Unix(0, ticks)
		if err = os.Chtimes(part, when, when); err != nil {
			reject(w, 500)
			return
		}
	}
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
