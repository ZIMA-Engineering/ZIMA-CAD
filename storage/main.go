// ZIMA STORAGE is separate from the public web root and CAD documents.
package main

import (
	"crypto/rand"
	"crypto/sha256"
	"crypto/subtle"
	"encoding/base64"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"log"
	"net"
	"net/http"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"

	"golang.org/x/crypto/argon2"
)

const cookieName = "__Host-zima-storage"

type account struct {
	ID, Name, Salt, Hash string
	Admin, Disabled      bool
	Theme                string          `json:",omitempty"`
	Grants               map[string]int  // 0 deny, 1 see, 2 read, 3 read and write. Closest ancestor wins.
	FileRules            map[string]bool `json:",omitempty"` // Exact paths only. Older grants are all folders.
}
type device struct{ ID, Source, Identity, Label, Key string }
type database struct {
	Users      map[string]account
	Devices    map[string]device
	Sources    map[string]string
	HeaderLogo []byte `json:",omitempty"`
}
type session struct {
	User  string
	Until time.Time
}
type invite struct {
	Source, Identity string
	Until            time.Time
}
type server struct {
	sync.Mutex
	db         database
	root       *os.Root
	state      string
	dev        bool
	sessions   map[string]session
	codes      map[string]invite
	attempts   map[string][]time.Time
	passwords  chan bool
	uploads    chan bool
	archives   chan bool
	publishing sync.Mutex
	loginFiles sync.Mutex
	webParts   map[string]*webPart // guarded by publishing, one partial file per account
}

func random(n int) string {
	b := make([]byte, n)
	rand.Read(b)
	return base64.RawURLEncoding.EncodeToString(b)
}
func digest(s string) string { b := sha256.Sum256([]byte(s)); return hex.EncodeToString(b[:]) }
func hash(password, salt string) string {
	return hex.EncodeToString(argon2.IDKey([]byte(password), []byte(salt), 3, 64*1024, 2, 32))
}
func passwordOK(p string) bool { return len(p) >= 12 && len(p) <= 256 }
func (s *server) save(d database) error {
	data, err := json.Marshal(d)
	if err != nil {
		return err
	}
	f, err := os.CreateTemp(s.state, ".accounts-")
	if err != nil {
		return err
	}
	defer os.Remove(f.Name())
	if _, err = f.Write(data); err == nil {
		err = f.Sync()
	}
	if e := f.Close(); err == nil {
		err = e
	}
	if err != nil {
		return err
	}
	if err = os.Rename(f.Name(), filepath.Join(s.state, "accounts.json")); err == nil {
		s.db = d
	}
	return err
}
func (s *server) clone() database {
	data, _ := json.Marshal(s.db)
	var d database
	if err := json.Unmarshal(data, &d); err != nil {
		panic(err)
	}
	return d
}
func start(dir, initial string, dev bool) (*server, error) {
	if dir == "" || !filepath.IsAbs(dir) {
		return nil, errors.New("set an absolute STORAGE_HOME outside all public directories")
	}
	state := filepath.Join(dir, "private")
	files := filepath.Join(dir, "files")
	for _, p := range []string{state, files} {
		if err := os.MkdirAll(p, 0700); err != nil {
			return nil, err
		}
		fi, err := os.Lstat(p)
		if err != nil || !fi.IsDir() {
			return nil, errors.New("invalid storage directory")
		}
	}
	root, err := os.OpenRoot(files)
	if err != nil {
		return nil, err
	}
	s := &server{state: state, root: root, dev: dev, sessions: map[string]session{}, codes: map[string]invite{}, attempts: map[string][]time.Time{}, passwords: make(chan bool, 2), uploads: make(chan bool, 4), archives: make(chan bool, 2)}
	raw, err := os.ReadFile(filepath.Join(state, "accounts.json"))
	if errors.Is(err, os.ErrNotExist) && passwordOK(initial) {
		id := random(16)
		salt := random(16)
		err = s.save(database{Users: map[string]account{id: {ID: id, Name: "admin", Admin: true, Salt: salt, Hash: hash(initial, salt)}}, Devices: map[string]device{}, Sources: map[string]string{}})
	} else if err == nil {
		err = json.Unmarshal(raw, &s.db)
	}
	if err != nil || len(s.db.Users) == 0 || s.db.Devices == nil || s.db.Sources == nil {
		root.Close()
		return nil, errors.New("missing or invalid account database; bootstrap using init")
	}
	return s, nil
}
func main() {
	if len(os.Args) > 1 && os.Args[1] == "client" {
		if err := client(os.Args[2:]); err != nil {
			fmt.Fprintln(os.Stderr, err)
			os.Exit(1)
		}
		return
	}
	dir := os.Getenv("STORAGE_HOME")
	if len(os.Args) > 1 && os.Args[1] == "init" {
		data, err := io.ReadAll(io.LimitReader(os.Stdin, 512))
		pass := strings.TrimSuffix(strings.TrimSuffix(string(data), "\n"), "\r")
		if _, e := os.Stat(filepath.Join(dir, "private", "accounts.json")); !errors.Is(e, os.ErrNotExist) || err != nil || !passwordOK(pass) {
			log.Fatal("init needs a new store and a 12-256 byte password on stdin")
		}
		if _, err = start(dir, pass, false); err != nil {
			log.Fatal(err)
		}
		return
	}
	addr := os.Getenv("STORAGE_ADDR")
	if addr == "" {
		addr = "127.0.0.1:8782"
	}
	host, _, err := net.SplitHostPort(addr)
	if err != nil || !net.ParseIP(host).IsLoopback() {
		log.Fatal("loopback listener required")
	}
	s, err := start(dir, "", os.Getenv("STORAGE_LOCAL_HTTP") == "1")
	if err != nil {
		log.Fatal(err)
	}
	s.expireLogins(time.Now())
	go func() {
		for {
			now := time.Now().UTC()
			time.Sleep(time.Until(now.Truncate(24 * time.Hour).Add(24 * time.Hour)))
			s.expireLogins(time.Now())
		}
	}()
	srv := http.Server{Addr: addr, Handler: s.handler(), ReadHeaderTimeout: 8 * time.Second, IdleTimeout: 60 * time.Second, MaxHeaderBytes: 32768}
	log.Fatal(srv.ListenAndServe())
}
func reply(w http.ResponseWriter, v any) {
	w.Header().Set("Content-Type", "application/json")
	json.NewEncoder(w).Encode(v)
}
func reject(w http.ResponseWriter, status int) { w.WriteHeader(status) }
func read(w http.ResponseWriter, r *http.Request, v any) bool {
	d := json.NewDecoder(http.MaxBytesReader(w, r.Body, 2<<20))
	d.DisallowUnknownFields()
	if d.Decode(v) != nil || d.Decode(&struct{}{}) != io.EOF {
		reject(w, 400)
		return false
	}
	return true
}
func (s *server) cookie() string {
	if s.dev {
		return "zima-local"
	}
	return cookieName
}
func (s *server) sessionID(r *http.Request) string {
	c, err := r.Cookie(s.cookie())
	if err != nil {
		return ""
	}
	return digest(c.Value)
}
func (s *server) user(r *http.Request) (account, bool) {
	s.Lock()
	defer s.Unlock()
	return s.userLocked(r)
}
func (s *server) userLocked(r *http.Request) (account, bool) {
	key := s.sessionID(r)
	login := s.sessions[key]
	u, ok := s.db.Users[login.User]
	if !ok || u.Disabled || time.Now().After(login.Until) {
		delete(s.sessions, key)
		return account{}, false
	}
	return u, true
}
func (s *server) login(w http.ResponseWriter, r *http.Request) {
	var a struct{ Name, Password string }
	if !read(w, r, &a) {
		return
	}
	ip, _, _ := net.SplitHostPort(r.RemoteAddr)
	if !s.dev && net.ParseIP(ip).IsLoopback() && net.ParseIP(r.Header.Get("X-Real-IP")) != nil {
		ip = r.Header.Get("X-Real-IP")
	}
	now := time.Now()
	s.Lock()
	for k, attempts := range s.attempts {
		if now.Sub(attempts[len(attempts)-1]) > 5*time.Minute {
			delete(s.attempts, k)
		}
	}
	for k, session := range s.sessions {
		if now.After(session.Until) {
			delete(s.sessions, k)
		}
	}
	list := s.attempts[ip]
	if len(list) >= 12 || len(s.attempts) > 5000 {
		s.Unlock()
		reject(w, 429)
		return
	}
	s.attempts[ip] = append(list, now)
	var u account
	for _, it := range s.db.Users {
		if strings.EqualFold(it.Name, a.Name) {
			u = it
			break
		}
	}
	s.Unlock()
	select {
	case s.passwords <- true:
		defer func() { <-s.passwords }()
	default:
		reject(w, 429)
		return
	}
	// Record only completed credential checks. Never pass the submitted
	// username or password to the history writer, even on a failed login.
	success := false
	defer func() { s.recordLogin(u.ID, u.Name, success) }()
	if !passwordOK(a.Password) || subtle.ConstantTimeCompare([]byte(hash(a.Password, u.Salt)), []byte(u.Hash)) != 1 || u.Disabled {
		reject(w, 401)
		return
	}
	s.Lock()
	defer s.Unlock()
	if v, ok := s.db.Users[u.ID]; !ok || v.Disabled || v.Hash != u.Hash || v.Name != u.Name {
		reject(w, 401)
		return
	}
	delete(s.attempts, ip)
	token := random(32)
	s.sessions[digest(token)] = session{u.ID, now.Add(8 * time.Hour)}
	success = true
	http.SetCookie(w, &http.Cookie{Name: s.cookie(), Value: token, Path: "/", Secure: !s.dev, HttpOnly: true, SameSite: http.SameSiteStrictMode})
	reply(w, true)
}

const writeLevel = 3

type accountChange struct {
	ID, Folder, Version string
	Level               int
	IsFile              bool
	Name                *string
}

func (u account) grantVersion() string {
	data, _ := json.Marshal([]any{u.Name, u.Grants, u.FileRules})
	return digest(string(data))
}

func (s *server) setGrant(u *account, p string, level int, file bool) int {
	if !visiblePath(p) || level < -1 || level > writeLevel || file && (level == 1 || !strings.Contains(p, "/")) {
		return 400
	}
	if level == -1 {
		delete(u.Grants, p)
		delete(u.FileRules, p)
		return 0
	}
	info, err := safeStat(s.root, p)
	if err != nil || info.IsDir() == file || file && !s.listedFile(p) {
		return 404
	}
	if file {
		if u.FileRules == nil {
			u.FileRules = make(map[string]bool)
		}
		u.FileRules[p] = true
	} else {
		delete(u.FileRules, p)
	}
	u.Grants[p] = level
	return 0
}

func (s *server) admin(w http.ResponseWriter, r *http.Request, me account) {
	var q struct {
		Op, ID, Name, Password, Folder, Source, Identity string
		Level                                            int
		Generate, IsFile                                 bool
		Changes                                          []accountChange
		Logo                                             *[]byte
		LogoVersion                                      string
	}
	if !read(w, r, &q) {
		return
	}
	if !me.Admin {
		reject(w, 403)
		return
	}
	if q.Logo != nil {
		if q.Op != "editUsers" {
			reject(w, 400)
			return
		}
		if len(*q.Logo) != 0 {
			logo, ok := headerPNG(*q.Logo)
			if !ok {
				reject(w, 422)
				return
			}
			q.Logo = &logo
		}
	}
	var salt, hashed, generated string
	if q.Op == "create" || q.Op == "password" {
		if q.Generate {
			generated = random(18)
			q.Password = generated
		}
		if !passwordOK(q.Password) {
			reject(w, 400)
			return
		}
		select {
		case s.passwords <- true:
			defer func() { <-s.passwords }()
		default:
			reject(w, 429)
			return
		}
		salt = random(16)
		hashed = hash(q.Password, salt)
	}
	// Match the upload lock order. No publication may recreate a removed root.
	if q.Op == "removeSource" {
		s.publishing.Lock()
		defer s.publishing.Unlock()
	}
	s.Lock()
	defer s.Unlock()
	if s.sessions[s.sessionID(r)].User != me.ID {
		reject(w, 403)
		return
	}
	d := s.clone()
	u, found := d.Users[q.ID]
	q.Name = strings.TrimSpace(q.Name)
	revoke := false
	renamed := map[string]bool{}
	switch q.Op {
	case "editUsers":
		// Validate against the original snapshot. Save the private clone once,
		// only if every edited account and target is still valid.
		if (len(q.Changes) == 0 && q.Logo == nil) || len(q.Changes) > 4096 {
			reject(w, 400)
			return
		}
		if q.Logo != nil {
			if q.LogoVersion != digest(string(d.HeaderLogo)) {
				reject(w, 412)
				return
			}
			d.HeaderLogo = *q.Logo
		}
		versions := map[string]string{}
		for _, change := range q.Changes {
			target, ok := d.Users[change.ID]
			if !ok || target.Admin {
				reject(w, 400)
				return
			}
			if versions[change.ID] == "" {
				versions[change.ID] = s.db.Users[change.ID].grantVersion()
			}
			if change.Version != versions[change.ID] {
				reject(w, 412)
				return
			}
			if change.Name != nil {
				name := strings.TrimSpace(*change.Name)
				if change.Folder != "" || name == "" || len(name) > 100 || renamed[change.ID] {
					reject(w, 400)
					return
				}
				for id, other := range d.Users {
					if id != change.ID && strings.EqualFold(name, other.Name) {
						reject(w, 409)
						return
					}
				}
				target.Name = name
				renamed[change.ID] = true
			} else if code := s.setGrant(&target, change.Folder, change.Level, change.IsFile); code != 0 {
				reject(w, code)
				return
			}
			d.Users[change.ID] = target
		}
	case "create":
		if q.Name == "" || len(q.Name) > 100 {
			reject(w, 400)
			return
		}
		for _, it := range d.Users {
			if strings.EqualFold(it.Name, q.Name) {
				reject(w, 409)
				return
			}
		}
		id := random(16)
		d.Users[id] = account{ID: id, Name: q.Name, Salt: salt, Hash: hashed, Grants: map[string]int{}}
	case "password", "disable", "enable", "delete", "grant":
		if !found || u.Admin && q.Op != "password" {
			reject(w, 400)
			return
		}
		switch q.Op {
		case "password":
			u.Salt = salt
			u.Hash = hashed
			revoke = true
		case "disable", "enable":
			u.Disabled = q.Op == "disable"
			revoke = true
		case "delete":
			revoke = true
		case "grant":
			if code := s.setGrant(&u, q.Folder, q.Level, q.IsFile); code != 0 {
				reject(w, code)
				return
			}
		}
		if q.Op == "delete" {
			delete(d.Users, u.ID)
		} else {
			d.Users[u.ID] = u
		}
	case "pair":
		q.Identity = strings.TrimSpace(q.Identity)
		if q.Identity == "" || len(q.Identity) > 128 {
			reject(w, 400)
			return
		}
		if q.Source == "" {
			if q.Name == "" || len(q.Name) > 128 {
				reject(w, 400)
				return
			}
			for _, name := range d.Sources {
				if strings.EqualFold(strings.TrimSpace(name), q.Name) {
					reject(w, 409)
					return
				}
			}
			q.Source = hex.EncodeToString([]byte(random(12)))
			if err := s.root.Mkdir(q.Source, 0700); err != nil {
				reject(w, 500)
				return
			}
			d.Sources[q.Source] = q.Name
		} else if d.Sources[q.Source] == "" {
			reject(w, 404)
			return
		}
		generated = random(16)
	case "removeSource":
		if name, ok := d.Sources[q.Source]; !ok || name != q.Name || q.Source == "." || strings.ContainsAny(q.Source, "/\\") {
			reject(w, 404)
			return
		}
		for _, device := range d.Devices {
			if device.Source == q.Source {
				reject(w, 409)
				return
			}
		}
		for _, user := range d.Users {
			for p := range user.Grants {
				if p == q.Source || strings.HasPrefix(p, q.Source+"/") {
					reject(w, 409)
					return
				}
			}
		}
		// Check the real directory including hidden files. Remove is nonrecursive.
		dir, err := safeOpen(s.root, q.Source, true)
		if err != nil {
			reject(w, 409)
			return
		}
		_, err = dir.Readdirnames(1)
		if dir.Close() != nil || err != io.EOF || s.root.Remove(q.Source) != nil {
			reject(w, 409)
			return
		}
		delete(d.Sources, q.Source)
	case "revoke":
		if _, ok := d.Devices[q.ID]; !ok {
			reject(w, 404)
			return
		}
		delete(d.Devices, q.ID)
	default:
		reject(w, 400)
		return
	}
	if err := s.save(d); err != nil {
		if q.Op == "removeSource" {
			if err := s.root.Mkdir(q.Source, 0700); err != nil {
				log.Print("Cannot restore empty source directory after account save failure")
			}
		}
		reject(w, 500)
		return
	}
	if revoke || len(renamed) != 0 {
		for k, v := range s.sessions {
			if revoke && v.User == u.ID || renamed[v.User] {
				delete(s.sessions, k)
			}
		}
	}
	if q.Op == "pair" || q.Op == "removeSource" {
		for key, i := range s.codes {
			if time.Now().After(i.Until) || q.Op == "removeSource" && i.Source == q.Source {
				delete(s.codes, key)
			}
		}
	}
	if q.Op == "pair" {
		s.codes[digest(generated)] = invite{q.Source, q.Identity, time.Now().Add(10 * time.Minute)}
		reply(w, map[string]string{"Secret": generated, "Source": q.Source})
		return
	}
	reply(w, map[string]string{"Secret": generated})
}
func (s *server) pair(w http.ResponseWriter, r *http.Request) {
	var q struct{ Code, Label string }
	if !read(w, r, &q) {
		return
	}
	s.Lock()
	defer s.Unlock()
	k := digest(q.Code)
	inv, ok := s.codes[k]
	if !ok || time.Now().After(inv.Until) || len(q.Label) > 128 {
		reject(w, 403)
		return
	}
	token := random(32)
	id := random(16)
	d := s.clone()
	d.Devices[id] = device{id, inv.Source, inv.Identity, q.Label, digest(token)}
	if s.save(d) != nil {
		reject(w, 500)
		return
	}
	delete(s.codes, k)
	reply(w, map[string]string{"Token": token, "Source": inv.Source, "Identity": inv.Identity, "Name": d.Sources[inv.Source]})
}
