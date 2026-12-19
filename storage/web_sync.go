package main

import (
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"errors"
	"io"
	"io/fs"
	"net/http"
	"os"
	"path"
	"strings"
	"time"
)

const syncBlock = 8 << 20

type webPart struct {
	id     string
	expiry *time.Timer
}

// Only completed chunks can be continued. A cancelled browser must not
// reserve disk space indefinitely. All callers hold the publication lock.
func (s *server) rememberPart(user, file, id string) {
	if s.webParts == nil {
		s.webParts = make(map[string]*webPart)
	}
	part := &webPart{id: id}
	s.webParts[user] = part
	part.expiry = time.AfterFunc(15*time.Minute, func() {
		s.publishing.Lock()
		defer s.publishing.Unlock()
		if s.webParts[user] == part {
			delete(s.webParts, user)
			os.Remove(file)
		}
	})
}

type comparison struct {
	Allowed          bool
	Current, Compare string
	Size, Changed    int64
}

// Web Crypto digests whole buffers. For large files compare the ordered list
// of block digests without loading the file into a browser or server buffer.
// The revision guard and private audit always use the full file SHA-256.
func webHashes(r io.Reader, size int64) (sum, compare string, err error) {
	if size <= syncBlock {
		sum, err = checksum(r)
		return sum, sum, err
	}
	full, blocks := sha256.New(), sha256.New()
	stream := io.TeeReader(r, full)
	for size > 0 {
		h := sha256.New()
		n, err := io.CopyN(h, stream, min(size, syncBlock))
		if err != nil {
			return "", "", err
		}
		blocks.Write(h.Sum(nil))
		size -= n
	}
	return hex.EncodeToString(full.Sum(nil)), hex.EncodeToString(blocks.Sum(nil)), nil
}

// A portal login is never a publisher device. A write exception on one file
// must not allow creating a sibling or treating that file as a directory.
func (s *server) webTarget(u account, key string, filters map[string]func(string) bool) bool {
	source, rel, ok := strings.Cut(key, "/")
	if !ok || !visiblePath(key) || !publishable(rel) || u.fileLevel(key) != writeLevel ||
		strings.HasSuffix(strings.ToLower(key), ".tmp") ||
		strings.Count(key, "/") > 128 {
		return false
	}
	if _, folderRule := u.Grants[key]; folderRule && !u.FileRules[key] {
		return false
	}
	dir := path.Dir(key)
	for parent := dir; parent != "."; parent = path.Dir(parent) {
		if u.FileRules[parent] {
			return false
		}
	}
	if info, err := safeStat(s.root, source); err != nil || !info.IsDir() {
		return false
	}
	info, err := safeStat(s.root, key)
	if err != nil {
		if !errors.Is(err, fs.ErrNotExist) || u.FileRules[key] {
			return false
		}
	} else if info.IsDir() {
		return false
	}
	include := filters[dir]
	if include == nil {
		// Numbered models have a latest-revision rule even without an INI.
		// Never cache the fast path for a mixed batch of documents and models.
		if !cadRevision.MatchString(path.Base(key)) && len(s.index(dir, "files.ini")) == 0 && len(s.index(dir, "filters.ini")) == 0 {
			return true
		}
		_, include = s.fileSelection(key)
		if include == nil {
			_, err := safeStat(s.root, dir)
			return errors.Is(err, fs.ErrNotExist)
		}
		if filters != nil {
			filters[dir] = include
		}
	}
	return include(path.Base(key))
}

func (s *server) compareWeb(u account, key string, filters map[string]func(string) bool) comparison {
	if !s.webTarget(u, key, filters) {
		return comparison{}
	}
	f, err := safeOpen(s.root, key, false)
	if errors.Is(err, fs.ErrNotExist) {
		// safeOpen deliberately hides special entries and I/O errors.
		_, err = safeStat(s.root, key)
		return comparison{Allowed: errors.Is(err, fs.ErrNotExist)}
	}
	if err != nil {
		return comparison{}
	}
	defer f.Close()
	info, err := f.Stat()
	if err != nil {
		return comparison{}
	}
	sum, compare, err := webHashes(f, info.Size())
	if err != nil {
		return comparison{}
	}
	return comparison{true, sum, compare, info.Size(), info.ModTime().Unix()}
}

func (s *server) webSync(w http.ResponseWriter, r *http.Request) {
	u, ok := s.user(r)
	if !ok {
		reject(w, 401)
		return
	}
	if r.Header.Get("X-Storage-Sync") != "1" {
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
	if r.URL.Path == "/api/sync/plan" {
		var keys []string
		if !read(w, r, &keys) {
			return
		}
		if len(keys) == 0 || len(keys) > 128 {
			reject(w, 400)
			return
		}
		results := make([]comparison, len(keys))
		filters := map[string]func(string) bool{}
		for i, key := range keys {
			if r.Context().Err() != nil {
				return
			}
			results[i] = s.compareWeb(u, key, filters)
		}
		// Do not return old comparison data after a concurrent revocation.
		current, ok := s.user(r)
		if !ok || current.ID != u.ID || current.grantVersion() != u.grantVersion() {
			reject(w, 403)
			return
		}
		reply(w, results)
		return
	}
	key := r.URL.Query().Get("p")
	if !s.webTarget(u, key, nil) {
		reject(w, 403)
		return
	}
	if r.ContentLength < 0 || r.ContentLength > syncBlock {
		reject(w, 400)
		return
	}
	// Slow browser connections must not hold the shared publication lock.
	ctl := http.NewResponseController(w)
	_ = ctl.SetReadDeadline(time.Now().Add(2 * time.Minute))
	defer ctl.SetReadDeadline(time.Time{})
	body, err := io.ReadAll(http.MaxBytesReader(w, r.Body, syncBlock))
	if err != nil || int64(len(body)) != r.ContentLength {
		reject(w, 400)
		return
	}
	r.Body = io.NopCloser(bytes.NewReader(body))
	source, p, _ := strings.Cut(key, "/")
	s.receive(w, r, device{Source: source, ID: "web-" + u.ID, Identity: u.Name}, p, u.ID)
}
