package main

import (
	"crypto/aes"
	"crypto/cipher"
	"crypto/rand"
	"encoding/base64"
	"encoding/json"
	"errors"
	"io/fs"
	"net/http"
	"os"
	"path/filepath"
)

// A link encodes a location, never a permission. Keep paths out of mail,
// referrers and the unauthenticated landing page. Persist one private key,
// not a growing index of links or any customer data in a public directory.
type linkTarget struct {
	Path string
	Dir  bool
}

func (s *server) linkCipher(create bool) (cipher.AEAD, error) {
	s.Lock()
	defer s.Unlock()
	name := filepath.Join(s.state, "link.key")
	key, err := os.ReadFile(name)
	if create && errors.Is(err, fs.ErrNotExist) {
		key = make([]byte, 32)
		rand.Read(key)
		f, e := os.OpenFile(name, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
		if e != nil {
			return nil, e
		}
		_, err = f.Write(key)
		if err == nil {
			err = f.Sync()
		}
		if e = f.Close(); err == nil {
			err = e
		}
		if err != nil {
			os.Remove(name)
		}
	}
	if err != nil {
		return nil, err
	}
	block, err := aes.NewCipher(key)
	if err != nil {
		return nil, err
	}
	return cipher.NewGCMWithRandomNonce(block)
}

func (s *server) linkExists(t linkTarget) bool {
	if !visiblePath(t.Path) {
		return false
	}
	info, err := safeStat(s.root, t.Path)
	return err == nil && info.IsDir() == t.Dir && (t.Dir || s.listedFile(t.Path))
}

func (s *server) createLink(w http.ResponseWriter, r *http.Request) {
	d, ok := s.device(r)
	if !ok {
		reject(w, 403)
		return
	}
	var target linkTarget
	if !read(w, r, &target) {
		return
	}
	if target.Dir && target.Path == "." {
		target.Path = d.Source
	} else if visiblePath(target.Path) {
		target.Path = d.Source + "/" + target.Path
	} else {
		reject(w, 404)
		return
	}
	if !s.linkExists(target) {
		reject(w, 404)
		return
	}
	aead, err := s.linkCipher(true)
	if err != nil {
		reject(w, 500)
		return
	}
	data, _ := json.Marshal(target)
	reply(w, base64.RawURLEncoding.EncodeToString(aead.Seal(nil, nil, data, nil)))
}

func (s *server) resolveLink(w http.ResponseWriter, r *http.Request) {
	u, ok := s.user(r)
	if !ok {
		reject(w, 401)
		return
	}
	var token string
	if !read(w, r, &token) {
		return
	}
	if len(token) > 18000 {
		reject(w, 404)
		return
	}
	ciphertext, err := base64.RawURLEncoding.Strict().DecodeString(token)
	if err != nil {
		reject(w, 404)
		return
	}
	aead, err := s.linkCipher(false)
	if err != nil {
		reject(w, 404)
		return
	}
	data, err := aead.Open(nil, nil, ciphertext, nil)
	var target linkTarget
	if err != nil || json.Unmarshal(data, &target) != nil {
		reject(w, 404)
		return
	}
	permitted := u.sees(target.Path)
	if !target.Dir {
		permitted = u.canReadFile(target.Path)
	}
	if !permitted || !s.linkExists(target) {
		reject(w, 404)
		return
	}
	reply(w, target)
}
