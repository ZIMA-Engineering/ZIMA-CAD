package main

import (
	"archive/zip"
	"bytes"
	"crypto/rand"
	"crypto/subtle"
	"embed"
	"encoding/hex"
	"encoding/json"
	"flag"
	"fmt"
	"io"
	"log"
	"net"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"strings"
	"sync"
	"time"
)

//go:embed ui/*
var ui embed.FS

func token() string {
	var b [32]byte
	if _, err := rand.Read(b[:]); err != nil {
		panic(err)
	}
	return hex.EncodeToString(b[:])
}
func equal(a, b string) bool {
	return len(a) == 64 && subtle.ConstantTimeCompare([]byte(a), []byte(b)) == 1
}

type session struct {
	who   string
	until time.Time
}
type portal struct {
	address, key string
	call         remote
	backend      bool
	lock         sync.Mutex
	sessions     map[string]session
}

// Cookies are shared across ports on the same host. The server and local
// working-copy portal must keep their selected identities independent.
func (g *portal) cookieName() string {
	if g.backend {
		return "PdmLabServer"
	}
	return "PdmLabClient"
}

func (g *portal) login(w http.ResponseWriter, user string) {
	id := token()
	g.lock.Lock()
	for k, v := range g.sessions {
		if time.Now().After(v.until) {
			delete(g.sessions, k)
		}
	}
	g.sessions[id] = session{user, time.Now().Add(10 * time.Hour)}
	g.lock.Unlock()
	http.SetCookie(w, &http.Cookie{Name: g.cookieName(), Value: id, HttpOnly: true, Path: "/", SameSite: http.SameSiteStrictMode})
}
func (g *portal) current(r *http.Request) string {
	c, e := r.Cookie(g.cookieName())
	if e != nil {
		return ""
	}
	g.lock.Lock()
	defer g.lock.Unlock()
	s := g.sessions[c.Value]
	if time.Now().After(s.until) {
		return ""
	}
	return s.who
}
func (g *portal) ServeHTTP(w http.ResponseWriter, r *http.Request) {
	w.Header().Set("Cache-Control", "no-store")
	w.Header().Set("X-Content-Type-Options", "nosniff")
	w.Header().Set("Content-Security-Policy", "default-src 'self'; frame-ancestors 'none'; base-uri 'none'; form-action 'none'; object-src 'none'; img-src 'self' data:")
	w.Header().Set("Referrer-Policy", "no-referrer")
	if r.Host != g.address {
		w.WriteHeader(403)
		return
	}
	valid := equal(r.Header.Get("X-Zima-Lab"), g.key)
	if r.Method == "GET" {
		name := r.URL.Path
		if name == "/" {
			name = "/index.html"
			if valid {
				g.login(w, "eva")
			}
		}
		typ := map[string]string{"/index.html": "text/html; charset=utf-8", "/app.css": "text/css", "/app.js": "text/javascript", "/board.js": "text/javascript", "/languages.json": "application/json"}[name]
		if typ != "" {
			b, e := ui.ReadFile("ui" + name)
			if e == nil {
				w.Header().Set("Content-Type", typ)
				w.Write(b)
				return
			}
		}
		http.NotFound(w, r)
		return
	}
	if r.Method != "POST" || r.URL.Path != "/api" && r.URL.Path != "/rpc" || r.Header.Get("Content-Type") != "application/json" || r.Header.Get("Origin") != "" && r.Header.Get("Origin") != "http://"+g.address {
		w.WriteHeader(403)
		return
	}
	w.Header().Set("Content-Type", "application/json")
	write := func(result Result) { _ = json.NewEncoder(w).Encode(result) }
	u := g.current(r)
	if r.URL.Path == "/rpc" {
		if !valid || !g.backend {
			w.WriteHeader(403)
			return
		}
		u = r.Header.Get("X-Lab-User")
	}
	if u == "" && !valid {
		write(Result{Error: "login"})
		return
	}
	var q Request
	input := json.NewDecoder(http.MaxBytesReader(w, r.Body, 48<<20))
	input.DisallowUnknownFields()
	if input.Decode(&q) != nil || input.Decode(&struct{}{}) != io.EOF {
		write(Result{Error: "invalid"})
		return
	}
	if prior := r.Header.Get("X-Pdm-Profile"); prior != "" && prior != u && q.Op != "state" {
		write(Result{Error: "conflict"})
		return
	}
	if q.Op == "profile" && r.URL.Path == "/api" && role(q.User) != "" {
		if c, e := r.Cookie(g.cookieName()); e == nil {
			g.lock.Lock()
			delete(g.sessions, c.Value)
			g.lock.Unlock()
		}
		g.login(w, q.User)
		u = q.User
		q.Op = "state"
	}
	if role(u) == "" {
		write(Result{Error: "login"})
		return
	}
	archive := r.URL.Path == "/api" && q.Op == "zip"
	if archive {
		q.Op = "get"
	}
	result, e := g.call(u, q)
	if e != nil {
		result = report(e)
	}
	if archive && result.Error == "" {
		w.Header().Set("Content-Type", "application/zip")
		w.Header().Set("Content-Disposition", "attachment; filename=pdm.zip")
		z := zip.NewWriter(w)
		defer z.Close()
		for path, data := range result.Data {
			f, err := z.Create(path)
			if err != nil {
				return
			}
			if _, err = f.Write(data); err != nil {
				return
			}
		}
		return
	}
	write(result)
}

func forward(upstream, key string) remote {
	c := http.Client{Timeout: 45 * time.Second, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}
	return func(u string, q Request) (Result, error) {
		data, e := json.Marshal(q)
		if e != nil {
			return Result{}, e
		}
		req, e := http.NewRequest("POST", upstream+"/rpc", bytes.NewReader(data))
		if e != nil {
			return Result{}, e
		}
		req.Header.Set("Content-Type", "application/json")
		req.Header.Set("X-Zima-Lab", key)
		req.Header.Set("X-Lab-User", u)
		res, e := c.Do(req)
		if e != nil {
			return Result{}, fail("offline")
		}
		defer res.Body.Close()
		var x Result
		if res.StatusCode != 200 || json.NewDecoder(io.LimitReader(res.Body, 96<<20)).Decode(&x) != nil {
			return Result{}, fail("offline")
		}
		if x.Error != "" {
			return x, fail(x.Error, x.Detail)
		}
		return x, nil
	}
}

func main() {
	desktop := flag.Bool("desktop-preview", false, "Run a self-contained local trial for ZIMA-CAD")
	address := flag.String("listen", "127.0.0.1:18786", "Loopback address")
	home := flag.String("home", "", "Private lab data directory")
	upstream := flag.String("upstream", "", "Loopback forwarding address for the local working copy")
	flag.Parse()
	if !filepath.IsAbs(*home) || !strings.HasPrefix(*address, "127.0.0.1:") {
		log.Fatal("PDM_LAB_CONFIG")
	}
	if e := os.MkdirAll(*home, 0700); e != nil {
		log.Fatal("PDM_LAB_HOME")
	}
	if *desktop {
		if *upstream != "" {
			log.Fatal("PDM_PREVIEW_CONFIG")
		}
		if err := runPreview(*home); err != nil {
			log.Fatal("PDM_PREVIEW_FAILED")
		}
		return
	}
	keypath := filepath.Join(*home, "lab.key")
	b, e := os.ReadFile(keypath)
	if os.IsNotExist(e) {
		b = []byte(token())
		if e = atomic(keypath, b); e != nil {
			log.Fatal("PDM_LAB_KEY")
		}
	}
	if len(b) != 64 {
		log.Fatal("PDM_LAB_KEY")
	}
	g := &portal{address: *address, key: string(b), sessions: map[string]session{}, backend: *upstream == ""}
	if g.backend {
		s, err := openStore(*home)
		if err != nil {
			log.Fatal("PDM_LAB_INDEX")
		}
		g.call = s.execute
	} else {
		target, err := url.Parse(*upstream)
		if err != nil || target.Scheme != "http" || target.Hostname() != "127.0.0.1" || target.User != nil || target.Path != "" {
			log.Fatal("PDM_LAB_CONFIG")
		}
		secret, err := io.ReadAll(io.LimitReader(os.Stdin, 80))
		key := strings.TrimSpace(string(secret))
		if err != nil || len(key) != 64 {
			log.Fatal("PDM_LAB_CONNECTION")
		}
		w := &worktree{home: filepath.Join(*home, "work")}
		send := forward(*upstream, key)
		g.call = func(u string, q Request) (Result, error) { return w.call(u, q, send) }
	}
	fmt.Println("PDM_LAB_READY")
	h := &http.Server{Addr: *address, Handler: g, ReadHeaderTimeout: 5 * time.Second, ReadTimeout: 60 * time.Second, WriteTimeout: 90 * time.Second, IdleTimeout: 60 * time.Second}
	if err := h.ListenAndServe(); err != nil {
		log.Fatal("PDM_LAB_LISTENER")
	}
}

// The desktop owns the private pipe and the data directory lock. No upstream
// connection, shared test key, saved browser profile or external mail.
func runPreview(home string) error {
	listener, err := net.Listen("tcp4", "127.0.0.1:0")
	if err != nil {
		return err
	}
	defer listener.Close()
	s, err := openStore(filepath.Join(home, "server"))
	if err != nil {
		return err
	}
	if len(s.state.Projects) == 0 {
		const id = "DEMO"
		p := &Project{ID: id, Title: "ZIMA-CAD · PDM", Folders: []Folder{
			{"CAD", "tree", id, 2, []string{"prtz", "asmz", "drwz"}, []Range{{"jan1", 1, 49, false}, {"jan2", 50, 99, false}}},
			{"Docs", "line", "K-", 4, []string{"pdf", "txt", "csv", "png"}, []Range{{"jan1", 100, 199, false}, {"jan2", 200, 299, false}}},
		}}
		if _, err = s.execute("eva", Request{Op: "setup", Project: id, ID: "demo", Setup: p}); err != nil {
			return err
		}
	}
	tree := &worktree{home: filepath.Join(home, "work")}
	g := &portal{address: listener.Addr().String(), key: token(), sessions: map[string]session{}}
	g.call = func(u string, q Request) (Result, error) { return tree.call(u, q, s.execute) }
	h := &http.Server{Handler: g, ReadHeaderTimeout: 5 * time.Second, ReadTimeout: 60 * time.Second, WriteTimeout: 90 * time.Second, IdleTimeout: 60 * time.Second}
	go func() { _, _ = io.Copy(io.Discard, os.Stdin); _ = h.Close() }()
	fmt.Println(listener.Addr().(*net.TCPAddr).Port, g.key)
	if err = h.Serve(listener); err == http.ErrServerClosed {
		return nil
	}
	return err
}
