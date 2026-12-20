package main

import (
	"archive/zip"
	"bufio"
	"bytes"
	"errors"
	"golang.org/x/net/html"
	"io"
	"io/fs"
	"mime"
	"net/http"
	"os"
	"path"
	"sort"
	"strconv"
	"strings"
	"time"
)

func visiblePath(p string) bool { return validPath(p, false) }

// Private device transfers can include index data, which is never a portal path.
func validPath(p string, index bool) bool {
	if !fs.ValidPath(p) || len(p) > 2048 || strings.ContainsAny(p, "\\:\x00\r\n") {
		return false
	}
	for _, piece := range strings.Split(p, "/") {
		if strings.HasPrefix(piece, ".") || strings.HasSuffix(piece, ".") || strings.HasSuffix(piece, " ") || (strings.EqualFold(piece, "0000-index") && (!index || piece != "0000-index")) || strings.EqualFold(piece, "ftp-server.conf") || strings.HasSuffix(piece, ".part") || strings.HasSuffix(piece, ".tmp") {
			return false
		}
	}
	return true
}
func (a account) level(p string) int {
	if a.Admin {
		return 2
	}
	for ; p != "." && p != ""; p = path.Dir(p) {
		if v, ok := a.Grants[p]; ok && !a.FileRules[p] {
			return v
		}
	}
	return 0
}
func (a account) fileLevel(p string) int {
	if !a.Admin && a.FileRules[p] {
		return a.Grants[p]
	}
	return a.level(path.Dir(p))
}
func (a account) canReadFile(p string) bool {
	return a.fileLevel(p) >= 2
}
func (a account) sees(p string) bool {
	if p == "." || a.level(p) > 0 {
		return true
	}
	for key, level := range a.Grants {
		if level > 0 && strings.HasPrefix(key, p+"/") {
			return true
		}
	}
	return false
}
func safeStat(root *os.Root, p string) (fs.FileInfo, error) {
	if !fs.ValidPath(p) || strings.ContainsAny(p, "\\:\x00") {
		return nil, fs.ErrInvalid
	}
	var info fs.FileInfo
	prefix := "."
	for _, part := range strings.Split(p, "/") {
		prefix = path.Join(prefix, part)
		var err error
		info, err = root.Lstat(prefix)
		if err != nil {
			return nil, err
		}
		if !info.IsDir() && !info.Mode().IsRegular() {
			return nil, fs.ErrPermission
		}
	}
	return info, nil
}
func safeOpen(root *os.Root, p string, dir bool) (*os.File, error) {
	info, err := safeStat(root, p)
	if err != nil || info.IsDir() != dir {
		return nil, fs.ErrNotExist
	}
	f, err := root.Open(p)
	if err != nil {
		return nil, err
	}
	actual, err := f.Stat()
	if err != nil || !os.SameFile(info, actual) {
		f.Close()
		return nil, fs.ErrPermission
	}
	return f, nil
}
func (s *server) index(dir, name string) []byte {
	f, err := safeOpen(s.root, path.Join(dir, "0000-index", name), false)
	if err != nil {
		return nil
	}
	defer f.Close()
	b, _ := io.ReadAll(io.LimitReader(f, 1<<20))
	return b
}

type ini map[string]string

func parse(data []byte) ini { return readINI(data, false) }

func readINI(data []byte, publication bool) ini {
	m := ini{}
	section := ""
	scan := bufio.NewScanner(bytes.NewReader(bytes.TrimPrefix(data, []byte{0xef, 0xbb, 0xbf})))
	for scan.Scan() {
		line := strings.TrimSpace(scan.Text())
		if strings.HasPrefix(line, "[") && strings.HasSuffix(line, "]") {
			section = strings.Trim(line, "[]")
			continue
		}
		if key, v, ok := strings.Cut(line, "="); ok {
			if publication {
				// Publication lists predate the QSettings metadata format.
				m[strings.ToLower(section+"/"+strings.ReplaceAll(strings.TrimSpace(key), "\\", "/"))] = strings.Trim(strings.TrimSpace(v), "\"")
			} else {
				k := qtKey(section + "/" + strings.TrimSpace(key))
				if _, set := m[k]; !set || !strings.Contains(strings.ToLower(key), "%5c") {
					m[k] = qtValue(strings.TrimSpace(v))
				}
			}
		}
	}
	return m
}
func dirLabel(fallback, lang string, m ini) string {
	for _, key := range []string{"directory/label/" + lang, "directory/label", "directory/label/en", "directory/label/cs"} {
		if v := strings.TrimSpace(m[key]); v != "" && len(v) <= 300 {
			return v
		}
	}
	return fallback
}

// Keep the plain text field for older clients. Markup is only served in an isolated frame.
func overviewText(doc *html.Node) string {
	var text strings.Builder
	var visit func(*html.Node)
	visit = func(n *html.Node) {
		if text.Len() > 12000 {
			return
		}
		if n.Type == html.ElementNode {
			switch n.Data {
			case "script", "style", "head", "noscript", "nav", "iframe", "object", "svg", "form":
				return
			}
		}
		if n.Type == html.TextNode {
			v := strings.Join(strings.Fields(n.Data), " ")
			if v != "" {
				text.WriteString(v)
				text.WriteString("\n")
			}
		}
		for child := n.FirstChild; child != nil; child = child.NextSibling {
			visit(child)
		}
	}
	visit(doc)
	return text.String()
}

type entry struct {
	Name, Path, Label, Thumb string
	Logo                     string   `json:",omitempty"`
	LogoOnly                 bool     `json:",omitempty"`
	Type, SortKey            string   `json:",omitempty"`
	Values                   []string `json:",omitempty"`
	Dir                      bool
	Size, Changed            int64
	Level                    int
}

func fileMatch(name, patterns string) bool {
	for _, pattern := range strings.Split(patterns, ",") {
		if yes, _ := path.Match(strings.ToLower(strings.TrimSpace(pattern)), strings.ToLower(name)); yes {
			return true
		}
	}
	return false
}
func hiddenFolder(policy ini, name string) bool {
	return fileMatch(name, policy["filters/hide"])
}

func version(name string) (string, int) {
	prefix, ext := strings.TrimSuffix(name, path.Ext(name)), path.Ext(name)
	if n, err := strconv.Atoi(strings.TrimPrefix(ext, ".")); err == nil && n > 0 {
		return prefix, n
	}
	return name, 0
}

// A preview key can be one sibling's full name and another's stem
// (e.g. part.prtz and part.prtz.2). Reserve both keys for every hidden file.
func blockedPreviews(dir string, items []fs.DirEntry, include func(string) bool, u account) map[string]bool {
	blocked := make(map[string]bool)
	for _, item := range items {
		if !item.Type().IsRegular() {
			continue
		}
		name := item.Name()
		p := path.Join(dir, name)
		if !visiblePath(p) || !u.canReadFile(p) || !include(name) {
			for _, alias := range previewKeys(name) {
				blocked[strings.ToLower(alias)] = true
			}
		}
	}
	return blocked
}

// All delivery paths use the same file filters, including direct links and ZIPs.
func (s *server) selection(dir string, items []fs.DirEntry) func(string) bool {
	return applyFilters(s.publication(dir, items), parse(s.index(dir, "filters.ini")), items)
}
func applyFilters(published func(string) bool, policy ini, items []fs.DirEntry) func(string) bool {
	desktop := desktopFilter(policy, items)
	return func(name string) bool { return published(name) && desktop(name) }
}

// Only publication rules and permissions reserve shared preview keys. A
// filtered .crc sidecar should not hide a readable model's data or image.
func (s *server) publication(dir string, items []fs.DirEntry) func(string) bool {
	rules := readINI(s.index(dir, "files.ini"), true)
	highest := map[string]int{}
	versions := rules["files/includeversionfiles"]
	if strings.EqualFold(rules["files/versionfiles"], "latest") && versions != "" {
		for _, it := range items {
			if it.Type().IsRegular() && fileMatch(it.Name(), versions) {
				base, n := version(it.Name())
				highest[base] = max(highest[base], n)
			}
		}
	}
	return func(name string) bool {
		if patterns := rules["files/include"]; patterns != "" && !fileMatch(name, patterns) && !fileMatch(name, versions) {
			return false
		}
		base, n := version(name)
		return n == 0 || n >= highest[base]
	}
}
func (u account) canReadIndex(p string) bool {
	if p == "." || u.level(p) < 2 {
		return false
	}
	for key, level := range u.Grants {
		if level < 2 && strings.HasPrefix(key, p+"/") {
			return false
		}
	}
	return true
}

// Only routes to readable folder shares can show an ancestor label and icon.
// File-only shares and list-only grants do not publish this branding.
func (u account) leadsToSharedFolder(dir string) bool {
	for p, level := range u.Grants {
		if level >= 2 && !u.FileRules[p] && strings.HasPrefix(p, dir+"/") {
			return true
		}
	}
	return false
}

func (s *server) listing(w http.ResponseWriter, r *http.Request, u account) {
	p := r.URL.Query().Get("p")
	if p == "" {
		p = "."
	}
	if p != "." && !visiblePath(p) || !u.sees(p) {
		reject(w, 404)
		return
	}
	lang := r.URL.Query().Get("lang")
	switch lang {
	case "cs", "en", "de", "fr", "pl", "it", "ru":
	default:
		lang = "en"
	}
	f, e := safeOpen(s.root, p, true)
	if e != nil {
		reject(w, 404)
		return
	}
	defer f.Close()
	items, err := f.ReadDir(-1)
	if err != nil {
		reject(w, 404)
		return
	}
	readFiles := p != "." && u.level(p) >= 2

	// Both routes require full read access. Any restricted descendant
	// disqualifies the parent page, including a single file exception.
	var page *html.Node
	fullIndex := u.canReadIndex(p)
	if fullIndex {
		page = s.indexPage(p, lang)
	}
	if r.URL.Path == "/overview" {
		if page == nil {
			reject(w, 404)
			return
		}
		s.renderIndex(w, p, lang, page, items, u)
		return
	}
	sort.Slice(items, func(i, j int) bool { return items[i].Name() < items[j].Name() })
	s.Lock()
	sources := s.db.Sources
	s.Unlock()
	rows := []entry{}
	logoBudget := int64(4 << 20)
	policy := parse(s.index(p, "filters.ini"))
	published := s.publication(p, items)
	include := applyFilters(published, policy, items)
	blocked := blockedPreviews(p, items, published, u)
	sheet := s.folderSheet(p, lang, u, blocked)
	thumbs := sheet.thumbnails(p, blocked)
	for _, it := range items {
		name := it.Name()
		key := path.Join(p, name)
		if !visiblePath(key) || it.Type()&os.ModeSymlink != 0 {
			continue
		}
		row := entry{Name: name, Path: key, Label: name, Dir: it.IsDir(), Level: u.level(key)}
		if it.IsDir() {
			if !u.sees(key) || readFiles && hiddenFolder(policy, name) {
				continue
			}
			if p == "." && sources[key] == "" {
				continue
			}
			if fullIndex {
				row.SortKey = policy["sortkeys/"+strings.ToLower(name)]
			}
			metadata := parse(s.index(key, "metadata.ini"))
			if p == "." {
				row.Label = sources[key]
			}
			traversal := row.Level < 2 && u.leadsToSharedFolder(key)
			branding := traversal || u.canReadIndex(key)
			// A source otherwise keeps its paired name. A directly readable
			// subfolder retains its existing label even with restricted children.
			if branding || (p != "." && row.Level >= 2) {
				row.Label = dirLabel(row.Label, lang, metadata)
			}
			if logoBudget > 0 && branding {
				row.Logo, row.LogoOnly = s.treeLogo(key, metadata, &logoBudget, traversal)
			}
		} else {
			if p == "." || !it.Type().IsRegular() || !u.canReadFile(key) {
				continue
			}
			if !include(name) {
				continue
			}
			row.Level = u.fileLevel(key)
			info, e := it.Info()
			if e != nil || !info.Mode().IsRegular() {
				continue
			}
			row.Size = info.Size()
			row.Changed = info.ModTime().Unix()
			row.Type = fileType(name)
			if s.thumbnailPath(name, readFiles, thumbs, true) != "" {
				row.Thumb = key
			}
		}
		if row.Level >= 2 {
			row.Values = sheet.values(name, lang)
		}
		rows = append(rows, row)
	}
	text := ""
	if page != nil {
		text = overviewText(page)
	}
	var overview *overviewSettings
	if page == nil && len(sheet.params) > 0 {
		overview = s.automaticOverview(p, lang, sheet.params[0].data, &logoBudget)
	}
	reply(w, map[string]any{"Settings": overview, "Descending": len(sheet.params) > 0 && strings.EqualFold(sheet.params[0].data["directory/sortorder"], "descending"), "Items": rows, "Columns": sheet.labels, "HideFolders": sheet.hideFolders, "Overview": text, "OverviewPage": page != nil, "Writable": p != "." && u.level(p) == writeLevel})
}

func (s *server) allowed(r *http.Request, p string) bool {
	u, ok := s.user(r)
	return ok && visiblePath(p) && strings.Contains(p, "/") && u.canReadFile(p)
}

type guarded struct {
	io.ReadSeeker
	valid func() bool
}

func (g guarded) Read(b []byte) (int, error) {
	if !g.valid() {
		return 0, fs.ErrPermission
	}
	return g.ReadSeeker.Read(b)
}
func (s *server) fileSelection(p string) ([]fs.DirEntry, func(string) bool) {
	dir, err := safeOpen(s.root, path.Dir(p), true)
	if err != nil {
		return nil, nil
	}
	items, err := dir.ReadDir(-1)
	dir.Close()
	if err != nil {
		return nil, nil
	}
	return items, s.selection(path.Dir(p), items)
}
func (s *server) listedFile(p string) bool {
	_, include := s.fileSelection(p)
	return include != nil && include(path.Base(p))
}
func (s *server) download(w http.ResponseWriter, r *http.Request) {
	p := r.URL.Query().Get("p")
	if !s.allowed(r, p) {
		reject(w, 404)
		return
	}
	items, include := s.fileSelection(p)
	if include == nil || !include(path.Base(p)) {
		reject(w, 404)
		return
	}
	f, err := safeOpen(s.root, p, false)
	if err != nil {
		reject(w, 404)
		return
	}
	if r.URL.Path == "/thumb" {
		f.Close()
		u, ok := s.user(r)
		if !ok || !u.canReadFile(p) {
			reject(w, 404)
			return
		}
		dir := path.Dir(p)
		blocked := blockedPreviews(dir, items, s.publication(dir, items), u)
		sheet := s.folderSheet(dir, "", u, blocked)
		target := s.thumbnailPath(path.Base(p), u.level(dir) >= 2, sheet.thumbnails(dir, blocked), false)
		f, err = safeOpen(s.root, target, false)
		if err != nil {
			reject(w, 404)
			return
		}
		defer f.Close()
		var buf [512]byte
		n, _ := f.Read(buf[:])
		t := http.DetectContentType(buf[:n])
		if t != "image/png" && t != "image/jpeg" && t != "image/webp" && t != "image/gif" {
			reject(w, 404)
			return
		}
		w.Header().Set("Content-Type", t)
		f.Seek(0, 0)
	} else {
		defer f.Close()
		disposition := "attachment"
		contentType := "application/octet-stream"
		if r.URL.Path == "/pdf" {
			// Check the opened file, including for HEAD and range requests.
			// ReadAt leaves the stream at the start for ServeContent.
			var header [5]byte
			if !strings.EqualFold(path.Ext(p), ".pdf") {
				reject(w, 404)
				return
			}
			if _, err := f.ReadAt(header[:], 0); err != nil || http.DetectContentType(header[:]) != "application/pdf" {
				reject(w, 404)
				return
			}
			disposition, contentType = "inline", "application/pdf"
		}
		w.Header().Set("Content-Type", contentType)
		w.Header().Set("Content-Disposition", mime.FormatMediaType(disposition, map[string]string{"filename": path.Base(p)}))
	}
	fi, err := f.Stat()
	if err != nil {
		reject(w, 404)
		return
	}
	http.ServeContent(w, r, path.Base(p), fi.ModTime(), guarded{f, func() bool { return s.allowed(r, p) }})
}
func (s *server) zip(w http.ResponseWriter, r *http.Request) {
	select {
	case s.archives <- true:
		defer func() { <-s.archives }()
	default:
		reject(w, 429)
		return
	}
	r.Body = http.MaxBytesReader(w, r.Body, 2<<20)
	if r.ParseForm() != nil || len(r.PostForm["p"]) == 0 || len(r.PostForm["p"]) > 10000 {
		reject(w, 400)
		return
	}
	u, ok := s.user(r)
	if !ok {
		reject(w, 401)
		return
	}
	files := map[string]bool{}
	checked := map[string]bool{}
	filters := map[string]func(string) bool{}
	var collect func(string, int) bool
	collect = func(p string, depth int) bool {
		if !visiblePath(p) || len(checked) > 100000 || depth > 128 {
			return false
		}
		if checked[p] {
			return true
		}
		info, e := safeStat(s.root, p)
		if e != nil {
			return false
		}
		checked[p] = true
		if info.IsDir() {
			if u.level(p) < 2 {
				return false
			}
			f, err := safeOpen(s.root, p, true)
			if err != nil {
				return false
			}
			items, err := f.ReadDir(-1)
			f.Close()
			if err != nil {
				return false
			}
			policy := parse(s.index(p, "filters.ini"))
			filters[p] = applyFilters(s.publication(p, items), policy, items)
			for _, it := range items {
				key := path.Join(p, it.Name())
				if !visiblePath(key) || it.Type()&os.ModeSymlink != 0 {
					continue
				}
				if it.IsDir() && (u.level(key) < 2 || hiddenFolder(policy, it.Name())) || !it.IsDir() && (!u.canReadFile(key) || !filters[p](it.Name())) {
					continue
				}
				if !collect(key, depth+1) {
					return false
				}
			}
			return true
		}
		if !s.allowed(r, p) {
			return false
		}
		parent := path.Dir(p)
		if filters[parent] == nil {
			f, err := safeOpen(s.root, parent, true)
			if err != nil {
				return false
			}
			items, err := f.ReadDir(-1)
			f.Close()
			if err != nil {
				return false
			}
			filters[parent] = s.selection(parent, items)
		}
		if !filters[parent](path.Base(p)) {
			return false
		}
		files[p] = true
		return true
	}
	for _, p := range r.PostForm["p"] {
		if !collect(p, 0) {
			reject(w, 404)
			return
		}
	}
	if len(files) == 0 {
		reject(w, 404)
		return
	}
	names := make([]string, 0, len(files))
	for p := range files {
		names = append(names, p)
	}
	sort.Strings(names)
	w.Header().Set("Content-Type", "application/zip")
	w.Header().Set("Content-Disposition", "attachment; filename=STORAGE.zip")
	z := zip.NewWriter(w)
	for _, p := range names {
		if !s.allowed(r, p) {
			panic(http.ErrAbortHandler)
		}
		f, err := safeOpen(s.root, p, false)
		if err != nil {
			panic(http.ErrAbortHandler)
		}
		header := zip.FileHeader{Name: p, Method: zip.Store, Modified: time.Now()}
		out, err := z.CreateHeader(&header)
		if err == nil {
			_, err = io.Copy(out, struct{ io.Reader }{guarded{f, func() bool { return s.allowed(r, p) }}})
		}
		f.Close()
		if err != nil && !errors.Is(err, io.EOF) {
			panic(http.ErrAbortHandler)
		}
	}
	if z.Close() != nil {
		panic(http.ErrAbortHandler)
	}
}
