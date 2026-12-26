package main

import (
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"path/filepath"
	"regexp"
	"strconv"
	"strings"
	"sync"
	"time"
)

// All identities belong to a single isolated trial. They are never STORAGE accounts.
type Identity struct{ ID, Name, Role string }

var team = []Identity{{"eva", "Eva Nová", "lead"}, {"jan1", "Jan Malý", "author"}, {"jan2", "Jan Malý", "author"}, {"iva", "Iva Veselá", "reader"}}

func role(id string) string {
	for _, u := range team {
		if u.ID == id {
			return u.Role
		}
	}
	return ""
}

type Range struct {
	User     string
	From, To int
	Closed   bool
}
type Folder struct {
	Name, Mode, Prefix string
	Width              int
	Extensions         []string
	Ranges             []Range
}
type Project struct {
	ID, Title string
	Config    string
	Folders   []Folder
	Main      map[string]int
	Files     map[string][]*Version
	Locks     map[string]string
}
type Version struct {
	reviewers                                                                         map[string]bool // Derived only from exact versions handed to a reviewer.
	PreviewHash                                                                       string          `json:",omitempty"`
	Path, Title, Author, Date, Message, Comment, Batch, Status, Reason, Hash, Drawing string
	N, Base, Bytes                                                                    int
	Deps                                                                              map[string]int
}
type Event struct {
	At, Actor, Project, Op, ID string
	Refs                       map[string]int
}
type Store struct {
	Projects map[string]*Project
	Receipts map[string]string
	Events   []Event
	Board    Board
}
type Server struct {
	mu    sync.Mutex
	home  string
	state Store
}
type Input struct {
	Thumbnail                     []byte `json:",omitempty"`
	Path, Title, Comment, Drawing string
	Base                          int
	Deps                          map[string]int
	Data                          []byte
}
type Request struct {
	Action                         *Action
	Op, Project, ID, Message, User string
	Setup                          *Project
	Items                          []Input
	Refs                           map[string]int
	Expected                       map[string]int
}
type Local struct {
	Base      int
	State     string
	CanSubmit bool
}
type Result struct {
	Board                     Board
	Required                  []string `json:",omitempty"`
	Error, Detail, User, Root string
	Team                      []Identity
	Projects                  []*Project
	Events                    []Event
	Data                      map[string][]byte
	Files                     map[string]Local
	Preview                   map[string]int
}
type problem struct {
	code, detail string
	required     []string
}

func (p problem) Error() string { return p.code + " " + p.detail }
func fail(code string, detail ...any) error {
	return problem{code: code, detail: fmt.Sprint(detail...)}
}
func report(e error) Result {
	var p problem
	if errors.As(e, &p) {
		return Result{Error: p.code, Detail: p.detail, Required: p.required}
	}
	return Result{Error: "storage"}
}
func sha(data []byte) string { h := sha256.Sum256(data); return hex.EncodeToString(h[:]) }
func atomic(name string, data []byte) error {
	f, e := os.CreateTemp(filepath.Dir(name), ".txn-")
	if e != nil {
		return e
	}
	defer os.Remove(f.Name())
	if _, e = f.Write(data); e == nil {
		e = f.Sync()
	}
	ce := f.Close()
	if e != nil {
		return e
	}
	if ce != nil {
		return ce
	}
	return os.Rename(f.Name(), name)
}
func openStore(home string) (*Server, error) {
	if e := os.MkdirAll(filepath.Join(home, "objects"), 0700); e != nil {
		return nil, e
	}
	s := &Server{home: home, state: Store{Projects: map[string]*Project{}, Receipts: map[string]string{}}}
	b, e := os.ReadFile(filepath.Join(home, "index.json"))
	if errors.Is(e, os.ErrNotExist) {
		return s, nil
	}
	if e != nil {
		return nil, e
	}
	if e = json.Unmarshal(b, &s.state); e != nil {
		return nil, e
	}
	// Recover the optimistic edit token for projects created by the first trial.
	s.state.indexReviews()
	for i := len(s.state.Events) - 1; i >= 0; i-- {
		ev := s.state.Events[i]
		if p := s.state.Projects[ev.Project]; p != nil && p.Config == "" && ev.Op == "setup" {
			p.Config = ev.ID
		}
	}
	return s, nil
}

var idPattern = regexp.MustCompile("^[A-Za-z0-9][A-Za-z0-9_-]{0,43}$")
var extPattern = regexp.MustCompile("^[a-z0-9]{1,10}$")
var dateVersion = regexp.MustCompile("^[0-9]{2}$")
var projectPrefix = regexp.MustCompile("^[A-Z][A-Z0-9-]{0,29}$")
var treeTail = regexp.MustCompile("^-[0-9]{4}-[0-9]{4}$")
var device = regexp.MustCompile("(?i)^(CON|PRN|AUX|NUL|COM[1-9]|LPT[1-9])$")

func validID(x string) bool { return idPattern.MatchString(x) && !device.MatchString(x) }
func (p *Project) validate() error {
	if !validID(p.ID) || len(p.Folders) == 0 || strings.TrimSpace(p.Title) == "" || len(p.Title) > 180 {
		return fail("setup")
	}
	used := map[string]bool{}
	for _, f := range p.Folders {
		lower := strings.ToLower(f.Name)
		if !validID(f.Name) || used[lower] || !projectPrefix.MatchString(f.Prefix) || len(f.Extensions) == 0 {
			return fail("setup", f.Name)
		}
		used[lower] = true
		if f.Mode != "tree" && f.Mode != "line" && f.Mode != "docs" || f.Width < 1 || f.Width > 8 || f.Mode == "tree" && f.Width != 2 {
			return fail("setup", f.Name)
		}
		for _, ext := range f.Extensions {
			if !extPattern.MatchString(ext) {
				return fail("setup", ext)
			}
		}
		for i, r := range f.Ranges {
			if role(r.User) != "author" || r.From < 0 || r.To < r.From || len(strconv.Itoa(r.To)) > f.Width {
				return fail("range", r.User)
			}
			for _, other := range f.Ranges[:i] {
				if r.From <= other.To && other.From <= r.To {
					return fail("overlap", r.User)
				}
			}
		}
	}
	return nil
}
func (p *Project) accept(user, path string) error {
	folder, file, ok := strings.Cut(path, "/")
	if !ok {
		return fail("name", path)
	}
	stem, ext, _ := strings.Cut(file, ".")
	for _, f := range p.Folders {
		if f.Name != folder {
			continue
		}
		good := false
		for _, allowed := range f.Extensions {
			if ext == allowed {
				good = true
			}
		}
		if !good {
			return fail("extension", file)
		}
		num, ok := strings.CutPrefix(stem, f.Prefix)
		if !ok {
			return fail("name", file)
		}
		if f.Mode == "tree" {
			if !treeTail.MatchString(num) || (ext == "prtz" && strings.HasSuffix(num, "00")) || (ext == "asmz" && !strings.HasSuffix(num, "00")) {
				return fail("name", file)
			}
			num = num[1:3]
		}
		if len(num) != f.Width || strings.Trim(num, "0123456789") != "" {
			return fail("name", file)
		}
		n, _ := strconv.Atoi(num)
		if role(user) == "lead" {
			return nil
		}
		for _, r := range f.Ranges {
			if r.User == user && !r.Closed && n >= r.From && n <= r.To {
				return nil
			}
		}
		return fail("range", file)
	}
	return fail("name", path)
}
func (p *Project) at(path string, n int) *Version {
	list := p.Files[path]
	if n < 1 || n > len(list) {
		return nil
	}
	return list[n-1]
}
func visible(u string, v *Version) bool {
	return v != nil && (v.Status == "main" || v.Author == u || v.reviewers[u] || role(u) == "lead")
}
func (s *Server) view(user string) Result {
	r := Result{User: user, Team: team, Projects: []*Project{}}
	r.Board = s.state.Board.forUser(user)
	for _, p := range s.state.Projects {
		x := *p
		x.Files = map[string][]*Version{}
		x.Folders = append([]Folder{}, p.Folders...)
		if role(user) != "lead" {
			for i, f := range x.Folders {
				x.Folders[i].Ranges = []Range{}
				for _, a := range f.Ranges {
					if a.User == user {
						x.Folders[i].Ranges = append(x.Folders[i].Ranges, a)
					}
				}
			}
		}
		for path, list := range p.Files {
			for _, v := range list {
				if visible(user, v) {
					x.Files[path] = append(x.Files[path], v)
				}
			}
		}
		r.Projects = append(r.Projects, &x)
	}
	for _, e := range s.state.Events {
		if role(user) == "lead" || e.Actor == user {
			r.Events = append(r.Events, e)
		}
	}
	return r
}

// Resolve file references from the common native JSON payload in this lab's
// flat CAD folders. Reject paths outside the folder and ambiguous names.
var nativePath = regexp.MustCompile("(?i)\"([^\"\\r\\n]*[.](?:prtz|asmz|drwz))\"")

func dependencies(file Input) (map[string]bool, error) {
	refs := map[string]bool{}
	ext := filepath.Ext(file.Path)
	if ext != ".prtz" && ext != ".asmz" && ext != ".drwz" {
		return refs, nil
	}
	folder, _, _ := strings.Cut(file.Path, "/")
	for _, m := range nativePath.FindAllSubmatch(file.Data, -1) {
		n := string(m[1])
		if strings.ContainsAny(n, "/\\:") {
			return nil, fail("dependency", n)
		}
		path := folder + "/" + n
		if path != file.Path {
			refs[path] = true
		}
	}
	return refs, nil
}
func (p *Project) walk(u string, refs map[string]int, operation string) (map[string]int, error) {
	found := map[string]int{}
	active := map[string]bool{}
	var visit func(string, int) error
	visit = func(path string, n int) error {
		v := p.at(path, n)
		if !visible(u, v) || v.Status == "returned" && operation != "get" {
			return fail("dependency", path)
		}
		if active[path] {
			return fail("cycle", path)
		}
		if old, ok := found[path]; ok {
			if old != n {
				return fail("dependency", path, " · ", v.Author, " · r", n)
			}
			return nil
		}
		if operation == "approve" && refs[path] != n && p.Main[path] != n {
			return fail("dependency", path, " · ", v.Author, " · r", n)
		}
		found[path] = n
		active[path] = true
		for k, x := range v.Deps {
			if err := visit(k, x); err != nil {
				return err
			}
		}
		delete(active, path)
		return nil
	}
	for path, n := range refs {
		if e := visit(path, n); e != nil {
			return nil, e
		}
	}
	return found, nil
}
func (s *Server) checkin(u string, p *Project, r *Request, at string) error {
	if len(r.Items) == 0 || strings.TrimSpace(r.Message) == "" || len(r.Message) > 1600 {
		return fail("message")
	}
	r.Refs = map[string]int{}
	for _, f := range r.Items {
		if err := p.accept(u, f.Path); err != nil {
			return err
		}
		if f.Drawing != "" && (!strings.HasSuffix(f.Path, ".drwz") || !dateVersion.MatchString(f.Drawing)) {
			return fail("drawing")
		}
		if r.Refs[f.Path] != 0 || len(f.Data) == 0 || len(f.Title) > 256 || len(f.Comment) > 1600 {
			return fail("invalid", f.Path)
		}
		if p.Main[f.Path] != f.Base {
			return fail("conflict", f.Path)
		}
		if owner := p.Locks[f.Path]; owner != "" && owner != u {
			return fail("locked", f.Path)
		}
		r.Refs[f.Path] = len(p.Files[f.Path]) + 1
	}
	for _, f := range r.Items {
		deps, e := dependencies(f)
		if e != nil {
			return e
		}
		if f.Deps == nil {
			f.Deps = map[string]int{}
		}
		for dep := range deps {
			if r.Refs[dep] > 0 {
				f.Deps[dep] = r.Refs[dep]
			}
			if f.Deps[dep] == 0 {
				return fail("dependency", dep)
			}
		}
		v := &Version{Path: f.Path, Title: f.Title, Author: u, Date: at, Message: r.Message, Comment: f.Comment, Batch: r.ID, Status: "pending", Hash: sha(f.Data), N: r.Refs[f.Path], Base: f.Base, Bytes: len(f.Data), Drawing: f.Drawing, Deps: f.Deps}
		if len(f.Thumbnail) > 0 {
			if err := s.attachPreview(v, f.Thumbnail); err != nil {
				return err
			}
		}
		p.Files[f.Path] = append(p.Files[f.Path], v)
	}
	for k, n := range r.Refs {
		if _, e := p.walk(u, map[string]int{k: n}, "checkin"); e != nil {
			return e
		}
	}
	for _, f := range r.Items {
		path := filepath.Join(s.home, "objects", sha(f.Data))
		if data, e := os.ReadFile(path); e == nil && sha(data) == sha(f.Data) {
			continue
		}
		if e := atomic(path, f.Data); e != nil {
			return e
		}
	}
	return nil
}
func (s *Server) execute(user string, r Request) (Result, error) {
	s.mu.Lock()
	defer s.mu.Unlock()
	ro := role(user)
	if ro == "" {
		return Result{}, fail("denied")
	}
	if r.Op == "state" {
		return s.view(user), nil
	}
	p := s.state.Projects[r.Project]
	if r.Op != "setup" && p == nil {
		return Result{}, fail("project")
	}
	if r.Op == "thumbnail" {
		return s.readPreview(p, user, r.Refs)
	}
	if r.Op == "get" {
		if len(r.Refs) == 0 {
			return Result{}, fail("selection")
		}
		refs, e := p.walk(user, r.Refs, "get")
		if e != nil {
			return Result{}, e
		}
		a := Result{Data: map[string][]byte{}, Preview: refs}
		total := 0
		for k, n := range refs {
			v := p.at(k, n)
			total += v.Bytes
			if total > 64<<20 {
				return Result{}, fail("size")
			}
			b, err := os.ReadFile(filepath.Join(s.home, "objects", v.Hash))
			if err != nil || sha(b) != v.Hash {
				return Result{}, fail("storage")
			}
			a.Data[k] = b
		}
		return a, nil
	}
	if r.Op != "collaborate" && (ro == "reader" || ro != "lead" && (r.Op != "checkin" && r.Op != "reserve" && r.Op != "unlock")) {
		return Result{}, fail("denied")
	}
	if r.Op == "archive" {
		protected := map[string]map[int]bool{}
		var keep func(*Version)
		keep = func(v *Version) {
			if v == nil || protected[v.Path][v.N] {
				return
			}
			if protected[v.Path] == nil {
				protected[v.Path] = map[int]bool{}
			}
			protected[v.Path][v.N] = true
			for k, n := range v.Deps {
				keep(p.at(k, n))
			}
		}
		for _, list := range p.Files {
			for _, v := range list {
				if v.Status != "returned" {
					keep(v)
				}
			}
		}
		s.state.Board.protect(p, keep)
		res := Result{Preview: map[string]int{}}
		for k, list := range p.Files {
			for _, v := range list {
				if !protected[k][v.N] {
					res.Preview[fmt.Sprintf("%s.%d", k, v.N)] = v.Bytes
				}
			}
		}
		return res, nil
	}
	if !validID(r.ID) {
		return Result{}, fail("invalid")
	}
	key := user + ":" + r.ID
	raw, e := json.Marshal(r)
	if e != nil {
		return Result{}, e
	}
	if old := s.state.Receipts[key]; old != "" {
		if old != sha(raw) {
			return Result{}, fail("retry")
		}
		return s.view(user), nil
	}
	original := s.state
	clone, err := json.Marshal(original)
	if err != nil {
		return Result{}, err
	}
	var next Store
	if err = json.Unmarshal(clone, &next); err != nil {
		return Result{}, err
	}
	next.indexReviews()
	p = next.Projects[r.Project]
	at := time.Now().UTC().Format(time.RFC3339)
	switch r.Op {
	case "collaborate":
		if err = next.Board.apply(user, p, r, at); err != nil {
			return Result{}, err
		}
	case "setup":
		z := r.Setup
		if z == nil || r.Project != z.ID {
			return Result{}, fail("setup")
		}
		if err = z.validate(); err != nil {
			return Result{}, err
		}
		if p == nil {
			for id := range next.Projects {
				if strings.EqualFold(z.ID, id) {
					return Result{}, fail("project")
				}
			}
			p = &Project{ID: z.ID, Main: map[string]int{}, Files: map[string][]*Version{}, Locks: map[string]string{}}
			next.Projects[z.ID] = p
		}
		if p.Config != z.Config {
			return Result{}, fail("conflict", p.ID)
		}
		p.Config = r.ID
		p.Title = z.Title
		p.Folders = z.Folders
		for path := range p.Files {
			if err = p.accept(user, path); err != nil {
				return Result{}, err
			}
			if holder := p.Locks[path]; holder != "" && p.accept(holder, path) != nil {
				return Result{}, fail("locked", path)
			}
		}
	case "attach":
		// The lead can supply a missing preview of an existing snapshot
		// without modifying the submitted file or advancing its revision.
		if len(r.Items) == 0 {
			return Result{}, fail("selection")
		}
		r.Refs = map[string]int{}
		for _, item := range r.Items {
			v := p.at(item.Path, item.Base)
			if v == nil || r.Refs[item.Path] != 0 {
				return Result{}, fail("selection")
			}
			if err = s.attachPreview(v, item.Thumbnail); err != nil {
				return Result{}, err
			}
			r.Refs[item.Path] = item.Base
		}
	case "checkin":
		if err = s.checkin(user, p, &r, at); err != nil {
			return Result{}, err
		}
	case "approve", "return", "reserve", "unlock":
		if len(r.Refs) == 0 {
			return Result{}, fail("selection")
		}
		if r.Op == "return" && strings.TrimSpace(r.Message) == "" {
			return Result{}, fail("reason")
		}
		for k, n := range r.Refs {
			v := p.at(k, n)
			if !visible(user, v) {
				return Result{}, fail("selection")
			}
			if r.Op == "reserve" || r.Op == "unlock" {
				if err = p.accept(user, k); err != nil {
					return Result{}, err
				}
				if p.Main[k] != n {
					return Result{}, fail("conflict", k)
				}
				if p.Locks[k] != "" && p.Locks[k] != user {
					return Result{}, fail("locked", k)
				}
				if r.Op == "reserve" {
					p.Locks[k] = user
				} else {
					delete(p.Locks, k)
				}
				continue
			}
			if v.Status != "pending" {
				return Result{}, fail("conflict", k)
			}
			if r.Op == "return" {
				v.Status = "returned"
				v.Reason = r.Message
				continue
			}
			expected, ok := r.Expected[k]
			if !ok || expected != p.Main[k] || expected != v.Base || n <= expected {
				return Result{}, fail("conflict", k)
			}
			if lock := p.Locks[k]; lock != "" && lock != v.Author {
				return Result{}, fail("locked", k)
			}
		}
		if r.Op == "approve" {
			if _, err = p.walk(user, r.Refs, "approve"); err != nil {
				return Result{}, err
			}
			for k, n := range r.Refs {
				p.at(k, n).Status = "main"
				p.Main[k] = n
				delete(p.Locks, k)
			}
		}
	default:
		return Result{}, fail("invalid")
	}
	next.Receipts[key] = sha(raw)
	if r.Op != "collaborate" {
		next.Events = append(next.Events, Event{at, user, r.Project, r.Op, r.ID, r.Refs})
	} else if r.Action.Kind == "skills" || r.Action.Kind == "group" || r.Action.Kind == "assign" {
		next.Events = append(next.Events, Event{at, user, r.Project, r.Action.Kind, r.ID, nil})
	}
	b, e := json.Marshal(next)
	if e != nil {
		return Result{}, e
	}
	if err = atomic(filepath.Join(s.home, "index.json"), b); err != nil {
		return Result{}, err
	}
	s.state = next
	return s.view(user), nil
}
