package main

import (
	"archive/zip"
	"bytes"
	"encoding/base64"
	"encoding/json"
	"errors"
	"image"
	"image/png"
	"io"
	"net/http"
	"net/http/cookiejar"
	"net/http/httptest"
	"net/url"
	"os"
	"path/filepath"
	"strings"
	"testing"

	"github.com/zalando/go-keyring"
)

type browser struct {
	*testing.T
	*http.Client
	url string
}

func sessionFor(t *testing.T, server string) browser {
	jar, _ := cookiejar.New(nil)
	return browser{t, &http.Client{Jar: jar}, server}
}
func (b browser) do(route string, data any, want int) []byte {
	b.Helper()
	method := "GET"
	var body io.Reader
	contentType := "application/json"
	if data != nil {
		method = "POST"
		if form, ok := data.(url.Values); ok {
			body = strings.NewReader(form.Encode())
			contentType = "application/x-www-form-urlencoded"
		} else {
			raw, _ := json.Marshal(data)
			body = bytes.NewReader(raw)
		}
	}
	req, _ := http.NewRequest(method, b.url+route, body)
	req.Header.Set("Content-Type", contentType)
	resp, err := b.Do(req)
	if err != nil {
		b.Fatal(err)
	}
	defer resp.Body.Close()
	if resp.StatusCode != want {
		b.Fatalf("%s status %d want %d", route, resp.StatusCode, want)
	}
	raw, err := io.ReadAll(resp.Body)
	if err != nil {
		b.Fatal(err)
	}
	return raw
}
func (b browser) login(name, pass string) {
	b.Helper()
	b.do("/api/login", map[string]string{"Name": name, "Password": pass}, 200)
}
func (b browser) admin(data map[string]any) string {
	b.Helper()
	var reply map[string]string
	json.Unmarshal(b.do("/api/admin", data, 200), &reply)
	return reply["Secret"]
}
func fixture(t *testing.T) (*server, browser) {
	t.Helper()
	pass := random(16)
	s, err := start(t.TempDir(), pass, true)
	if err != nil {
		t.Fatal(err)
	}
	t.Cleanup(func() { s.root.Close() })
	srv := httptest.NewServer(s.handler())
	t.Cleanup(srv.Close)
	b := sessionFor(t, srv.URL)
	b.login("admin", pass)
	return s, b
}
func write(t *testing.T, base, p string, body string) {
	t.Helper()
	full := filepath.Join(base, filepath.FromSlash(p))
	if err := os.MkdirAll(filepath.Dir(full), 0700); err != nil {
		t.Fatal(err)
	}
	if err := os.WriteFile(full, []byte(body), 0600); err != nil {
		t.Fatal(err)
	}
}
func (b browser) customer(name string) (browser, string) {
	b.Helper()
	password := b.admin(map[string]any{"Op": "create", "Name": name, "Generate": true})
	c := sessionFor(b.T, b.url)
	c.login(name, password)
	raw := b.do("/api/admin", nil, 200)
	if bytes.Contains(raw, []byte("Hash")) || bytes.Contains(raw, []byte("Salt")) || bytes.Contains(raw, []byte("Key")) {
		b.Fatal("private admin data")
	}
	var db struct{ Users []account }
	json.Unmarshal(raw, &db)
	for _, u := range db.Users {
		if u.Name == name {
			return c, u.ID
		}
	}
	b.Fatal("missing user")
	return c, ""
}
func (b browser) grant(id, p string, level int) {
	b.Helper()
	b.admin(map[string]any{"Op": "grant", "ID": id, "Folder": p, "Level": level})
}
func (b browser) fileGrant(id, p string, level int) {
	b.Helper()
	b.admin(map[string]any{"Op": "grant", "ID": id, "Folder": p, "Level": level, "IsFile": true})
}
func TestRemoveEmptySource(t *testing.T) {
	s, admin := fixture(t)
	user, uid := admin.customer("Viewer")
	newSource := map[string]string{"Op": "pair", "Name": "01-DOC", "Identity": "Publisher"}
	var created struct{ Source, Secret string }
	if err := json.Unmarshal(admin.do("/api/admin", newSource, 200), &created); err != nil || created.Source == "" {
		t.Fatal("missing source selection")
	}
	id := created.Source
	newSource["Name"] = " 01-doc "
	admin.do("/api/admin", newSource, 409)
	rm := map[string]string{"Op": "removeSource", "Source": id, "Name": "Wrong"}
	admin.do("/api/admin", rm, 404)
	rm["Name"] = "01-DOC"
	user.do("/api/admin", rm, 403)
	admin.grant(uid, id, 0)
	admin.do("/api/admin", rm, 409)
	admin.grant(uid, id, -1)
	write(t, s.root.Name(), id+"/.hidden", "keep")
	admin.do("/api/admin", rm, 409)
	if b, err := s.root.ReadFile(id + "/.hidden"); err != nil || string(b) != "keep" {
		t.Fatal("hidden contents lost")
	}
	if err := s.root.Remove(id + "/.hidden"); err != nil {
		t.Fatal(err)
	}
	admin.do("/api/pair", map[string]string{"Code": created.Secret}, 200)
	admin.do("/api/admin", rm, 409)
	var state struct{ Devices []device }
	if err := json.Unmarshal(admin.do("/api/admin", nil, 200), &state); err != nil || len(state.Devices) != 1 {
		t.Fatal("missing paired device")
	}
	admin.admin(map[string]any{"Op": "revoke", "ID": state.Devices[0].ID})
	reissue := admin.admin(map[string]any{"Op": "pair", "Source": id, "Identity": "Publisher"})
	other := admin.admin(map[string]any{"Op": "pair", "Name": "02-CAD", "Identity": "Publisher"})
	admin.do("/api/admin", rm, 200)
	admin.do("/api/admin", rm, 404)
	admin.do("/api/pair", map[string]string{"Code": reissue}, 403)
	admin.do("/api/pair", map[string]string{"Code": other}, 200)
	if _, err := s.root.Stat(id); !os.IsNotExist(err) {
		t.Fatal("source directory still present")
	}
	if bytes.Contains(admin.do("/api/admin", nil, 200), []byte(id)) {
		t.Fatal("source still registered")
	}
}
func TestFilePermissions(t *testing.T) {
	s, admin := fixture(t)
	admin.admin(map[string]any{"Op": "pair", "Name": "Workshop", "Identity": "Publisher"})
	var src string
	for key := range s.db.Sources {
		src = key
	}
	folder := src + "/A"
	file, other := folder+"/part.pdf", folder+"/part.prtz"
	write(t, s.root.Name(), file, "allowed")
	write(t, s.root.Name(), other, "sibling")
	write(t, s.root.Name(), folder+"/0000-index/index_en.html", "private overview")
	write(t, s.root.Name(), folder+"/0000-index/thumbnails/part.png", "\x89PNG\r\n\x1a\n")
	write(t, s.root.Name(), folder+"/0000-index/thumbnails/part.pdf.png", "\x89PNG\r\n\x1a\n")
	write(t, s.root.Name(), src+"/B/report.txt", "report")
	write(t, s.root.Name(), src+"/C/blocked.txt", "private")
	user, id := admin.customer("Alice")
	for _, bad := range []struct {
		path          string
		level, status int
	}{
		{file, 1, 400}, {folder, 2, 404}, {folder + "/0000-index/index_en.html", 2, 400}, {folder + "/missing", 2, 404},
	} {
		admin.do("/api/admin", map[string]any{"Op": "grant", "ID": id, "Folder": bad.path, "IsFile": true, "Level": bad.level}, bad.status)
	}
	admin.grant(id, src+"/B", 2)
	admin.fileGrant(id, file, 2)
	admin.fileGrant(id, file, 2)
	if len(s.db.Users[id].Grants) != 2 {
		t.Fatal("duplicate permission")
	}
	checkPartial := func() {
		t.Helper()
		user.do("/overview?p="+folder, nil, 404)
		view := string(user.do("/api/list?p="+folder, nil, 200))
		if !strings.Contains(view, file) || strings.Contains(view, "private") || strings.Contains(view, "part.prtz") {
			t.Fatal(view)
		}
		if strings.Contains(string(user.do("/api/list?p="+src, nil, 200)), src+"/C") {
			t.Fatal("unrelated directory exposed")
		}
		user.do("/file?p="+file, nil, 200)
		user.do("/thumb?p="+file, nil, 200)
		user.do("/file?p="+other, nil, 404)
		user.do("/thumb?p="+other, nil, 404)
		user.do("/zip", url.Values{"p": {file, other}}, 404)
		user.do("/zip", url.Values{"p": {folder}}, 404)
		raw := user.do("/zip", url.Values{"p": {file}}, 200)
		z, err := zip.NewReader(bytes.NewReader(raw), int64(len(raw)))
		if err != nil || len(z.File) != 1 || z.File[0].Name != file {
			t.Fatal("unexpected file ZIP", err)
		}
		user.do("/file?p="+src+"/B/report.txt", nil, 200)
	}
	checkPartial()
	admin.grant(id, folder, 0)
	checkPartial()
	admin.grant(id, folder, 1)
	checkPartial()
	admin.fileGrant(id, file, -1)
	user.do("/file?p="+file, nil, 404)
	admin.grant(id, folder, 2)
	admin.fileGrant(id, file, 0)
	user.do("/file?p="+file, nil, 404)
	user.do("/thumb?p="+file, nil, 404)
	user.do("/thumb?p="+other, nil, 404)
	user.do("/file?p="+other, nil, 200)
	if strings.Contains(string(user.do("/api/list?p="+folder, nil, 200)), "private") {
		t.Fatal("overview exposed")
	}
	user.do("/overview?p="+folder, nil, 404)
	raw := user.do("/zip", url.Values{"p": {folder}}, 200)
	z, err := zip.NewReader(bytes.NewReader(raw), int64(len(raw)))
	if err != nil || len(z.File) != 1 || z.File[0].Name != other {
		t.Fatal("folder ZIP exposed denied file", err)
	}
	admin.fileGrant(id, file, -1)
	user.do("/file?p="+file, nil, 200)
	admin.grant(id, folder, -1)
	admin.fileGrant(id, file, 2)
	reopened, err := start(filepath.Dir(s.state), "", true)
	if err != nil {
		t.Fatal(err)
	}
	defer reopened.root.Close()
	saved := reopened.db.Users[id]
	if !saved.canReadFile(file) || saved.canReadFile(other) || saved.level(file+"/nested") != 0 {
		t.Fatal("file grant not exact after restart")
	}
	admin.fileGrant(id, file, -1)
	user.do("/api/list?p="+folder, nil, 404)
	user.do("/file?p="+src+"/B/report.txt", nil, 200)
}
func TestThumbnailAliases(t *testing.T) {
	s, admin := fixture(t)
	admin.admin(map[string]any{"Op": "pair", "Name": "Workshop", "Identity": "Publisher"})
	var src string
	for key := range s.db.Sources {
		src = key
	}
	user, id := admin.customer("Alice")
	for _, tc := range []struct {
		dir, allowed, hidden, alias string
	}{
		{"version", "part.prtz.2", "part.prtz", "part.prtz"},
		{"base", "part.prtz", "part.prtz.2", "part.prtz"},
		{"shared", "part.pdf", "part.prtz", "part"},
	} {
		dir := src + "/" + tc.dir
		allowed, hidden := dir+"/"+tc.allowed, dir+"/"+tc.hidden
		write(t, s.root.Name(), allowed, "public")
		write(t, s.root.Name(), hidden, "private")
		write(t, s.root.Name(), dir+"/0000-index/thumbnails/"+tc.alias+".png", "\x89PNG\r\n\x1a\n")
		checkHidden := func() {
			t.Helper()
			user.do("/thumb?p="+allowed, nil, 404)
			var list struct{ Items []entry }
			if err := json.Unmarshal(user.do("/api/list?p="+dir, nil, 200), &list); err != nil ||
				len(list.Items) != 1 || list.Items[0].Path != allowed || list.Items[0].Thumb != "" {
				t.Fatalf("ambiguous thumbnail in %s: %v %v", dir, list, err)
			}
		}
		admin.fileGrant(id, allowed, 2)
		checkHidden()
		admin.fileGrant(id, allowed, -1)
		admin.grant(id, dir, 2)
		admin.fileGrant(id, hidden, 0)
		checkHidden()
		admin.fileGrant(id, hidden, -1)
		user.do("/thumb?p="+allowed, nil, 200)
		write(t, s.root.Name(), dir+"/0000-index/files.ini", "[Files]\nInclude="+tc.allowed+"\n")
		checkHidden()
	}
}

func TestTreeBranding(t *testing.T) {
	s, admin := fixture(t)
	admin.admin(map[string]any{"Op": "pair", "Name": "Workshop", "Identity": "Engineer"})
	var src string
	for k := range s.db.Sources {
		src = k
	}
	user, id := admin.customer("Viewer")
	dir := src + "/box"
	index := dir + "/0000-index/"
	write(t, s.root.Name(), index+"logo-text.png", "\x89PNG\r\n\x1a\n")
	logo := func() entry {
		t.Helper()
		var result struct{ Items []entry }
		if err := json.Unmarshal(user.do("/api/list?p="+src, nil, 200), &result); err != nil || len(result.Items) != 1 {
			t.Fatal("missing tree folder", err)
		}
		return result.Items[0]
	}
	admin.grant(id, dir, 1)
	if logo().Logo != "" {
		t.Fatal("list-only access exposed index data")
	}
	admin.grant(id, dir, 2)
	if row := logo(); row.LogoOnly || !strings.HasPrefix(row.Logo, "data:image/png;base64,") || row.Label != "box" {
		t.Fatal("missing logo with label")
	}
	write(t, s.root.Name(), index+"logo.svg", "<svg><script>hidden</script></svg>")
	if row := logo(); !row.LogoOnly || !strings.HasPrefix(row.Logo, "data:image/svg+xml;base64,") || strings.Contains(row.Logo, "<") {
		t.Fatal("unsafe or missing wordmark")
	}
	write(t, s.root.Name(), index+"metadata.ini", "[Directory]\nLogoMode=logo-text\nLogo=logo-text.png")
	if row := logo(); row.LogoOnly || !strings.HasPrefix(row.Logo, "data:image/png;base64,") {
		t.Fatal("explicit logo settings ignored")
	}
	write(t, s.root.Name(), index+"metadata.ini", "[Directory]\nLogoMode=none")
	if logo().Logo != "" {
		t.Fatal("disabled logo exposed")
	}
	write(t, s.root.Name(), index+"backup/private.png", "\x89PNG\r\n\x1a\n")
	write(t, s.root.Name(), index+"metadata.ini", "[Directory]\nLogoMode=logo-text\nLogo=backup/private.png")
	write(t, s.root.Name(), index+"logo-text.png", strings.Repeat("x", 257<<10))
	if logo().Logo != "" {
		t.Fatal("private path or oversized logo exposed")
	}
	write(t, s.root.Name(), index+"metadata.ini", "[Directory]\nLogoMode=logo")
	write(t, s.root.Name(), dir+"/hidden/a.txt", "test")
	admin.grant(id, dir+"/hidden", 0)
	if logo().Logo != "" {
		t.Fatal("restricted folder logo exposed")
	}
}

func TestTreeLogosOnRouteToShare(t *testing.T) {
	s, admin := fixture(t)
	admin.admin(map[string]any{"Op": "pair", "Name": "Workshop", "Identity": "Engineer"})
	var src string
	for k := range s.db.Sources {
		src = k
	}
	user, id := admin.customer("Viewer")
	dir := src + "/projects"
	share := dir + "/shared"
	var icon bytes.Buffer
	if err := png.Encode(&icon, image.NewRGBA(image.Rect(0, 0, 8, 8))); err != nil {
		t.Fatal(err)
	}
	for _, p := range []string{src, dir} {
		write(t, s.root.Name(), p+"/0000-index/logo-text.png", icon.String()+"private")
		write(t, s.root.Name(), p+"/0000-index/metadata.ini", "[Directory]\nLabel\\cs=Projekty\nLabel\\en=Projects\nParameters=secret\n[Project]\nTitle=private")
		write(t, s.root.Name(), p+"/0000-index/index.html", "<p>private</p>")
		write(t, s.root.Name(), p+"/private.txt", "secret")
	}
	write(t, s.root.Name(), share+"/public.txt", "test")
	write(t, s.root.Name(), dir+"/other/0000-index/logo.png", icon.String())
	only := func(p string) entry {
		t.Helper()
		var result struct{ Items []entry }
		if err := json.Unmarshal(user.do("/api/list?p="+p, nil, 200), &result); err != nil || len(result.Items) != 1 {
			t.Fatal("unexpected listing", err)
		}
		return result.Items[0]
	}
	admin.fileGrant(id, share+"/public.txt", 2)
	if only(".").Logo != "" || only(src).Logo != "" || only(".").Label != "Workshop" || only(src).Label != "projects" {
		t.Fatal("file-only grant exposed path branding")
	}
	admin.grant(id, share, 2)
	want := imageData("logo-text.png", icon.Bytes())
	for _, p := range []string{src, dir} {
		parent := filepath.ToSlash(filepath.Dir(p))
		if row := only(parent); row.Path != p || row.Level != 0 || row.LogoOnly || row.Logo != want || row.Label != "Projects" {
			t.Fatal("expected localized name and PNG pixels only", p)
		}
		if row := only(parent + "&lang=cs"); row.Label != "Projekty" || row.Path != p {
			t.Fatal("localized label changed the route", p)
		}
		if data := string(user.do("/api/list?p="+p, nil, 200)); strings.Contains(data, "secret") || strings.Contains(data, "private") {
			t.Fatal("private ancestor metadata exposed")
		}
		user.do("/file?p="+p+"/private.txt", nil, 404)
		user.do("/file?p="+p+"/0000-index/metadata.ini", nil, 404)
		user.do("/file?p="+p+"/0000-index/logo-text.png", nil, 404)
		user.do("/overview?p="+p, nil, 404)
	}
	if only(dir).Path != share {
		t.Fatal("unshared folder visible")
	}
	write(t, s.root.Name(), dir+"/0000-index/metadata.ini", "[Directory]\nLogoMode=none")
	if only(src).Logo != "" {
		t.Fatal("disabled logo visible")
	}
	write(t, s.root.Name(), dir+"/0000-index/metadata.ini", "[Directory]\nLogo=other.png")
	write(t, s.root.Name(), dir+"/0000-index/other.png", icon.String())
	write(t, s.root.Name(), dir+"/0000-index/logo.svg", "<svg/>")
	write(t, s.root.Name(), dir+"/0000-index/logo-text.png", "invalid")
	if only(src).Logo != "" {
		t.Fatal("custom file, vector or invalid image exposed")
	}
	write(t, s.root.Name(), dir+"/0000-index/logo.png", icon.String())
	if row := only(src); row.Logo != want || !row.LogoOnly {
		t.Fatal("expected standard PNG wordmark")
	}
	admin.grant(id, share, -1)
	if only(src).Logo != "" || only(".").Label != "Workshop" {
		t.Fatal("folder grant revocation did not hide the icon and source label")
	}
	admin.grant(id, src, 2)
	if row := only("."); row.Label != "Projects" || row.Logo == "" {
		t.Fatal("full source access did not show the source label and icon")
	}
	for _, level := range []int{0, 1} {
		admin.grant(id, dir+"/other", level)
		if row := only("."); row.Label != "Workshop" || row.Logo != "" {
			t.Fatal("restricted descendant exposed source branding", level)
		}
	}
}

func TestCustomerBoundary(t *testing.T) {
	s, admin := fixture(t)
	admin.admin(map[string]any{"Op": "pair", "Name": "Workshop", "Identity": "Engineer"})
	var src string
	for id := range s.db.Sources {
		src = id
	}
	data := s.root.Name()
	root := src + "/work"
	a, b := root+"/alpha", root+"/bravo"
	for _, dir := range []string{a, b} {
		write(t, data, dir+"/part.prt.1", "older")
		write(t, data, dir+"/part.prt.2", "latest")
		write(t, data, dir+"/internal.txt", "hidden")
		write(t, data, dir+"/0000-index/metadata.ini", "[Directory]\nLabel\\cs=Projekt "+filepath.Base(dir))
		write(t, data, dir+"/0000-index/files.ini", "[Files]\nInclude=*.pdf\nIncludeVersionFiles=*.prt.*\nVersionFiles=latest\n")
		write(t, data, dir+"/0000-index/thumbnails/part.prt.2.png", "\x89PNG\r\n\x1a\n")
		write(t, data, dir+"/0000-index/index_cs.html", "<script>unsafe()</script><p>Overview</p>")
	}
	write(t, data, root+"/invoice.pdf", "private")
	write(t, data, a+"/hidden/tender.pdf", "blocked")
	write(t, data, a+"/readable/public.pdf", "approved")
	os.Symlink(filepath.Join(data, filepath.FromSlash(b)), filepath.Join(data, filepath.FromSlash(a), "link"))
	alice, aid := admin.customer("Alice")
	bob, bid := admin.customer("Bob")
	if strings.Contains(string(alice.do("/api/list", nil, 200)), src) {
		t.Fatal("visible before grant")
	}
	admin.grant(aid, a, 2)
	admin.grant(aid, a+"/hidden", 0)
	admin.grant(bid, b, 2)
	sessionFor(t, admin.url).do("/overview?p="+b, nil, 401)
	alice.do("/overview?p="+a, nil, 404)
	alice.do("/overview?p="+b, nil, 404)
	bob.do("/overview?p=.", nil, 404)
	bob.do("/overview?p="+b+"/0000-index", nil, 404)
	if page := string(bob.do("/overview?p="+b+"&lang=de", nil, 200)); !strings.Contains(page, "<p>Overview</p>") || strings.Contains(page, "unsafe") {
		t.Fatal("Czech fallback or script removal failed", page)
	}
	for _, c := range []struct {
		browser
		allow, deny string
	}{{alice, a, b}, {bob, b, a}} {
		c.do("/api/admin", nil, 403)
		c.do("/api/admin", map[string]string{"Op": "pair"}, 403)
		result := string(c.do("/api/list?lang=cs&p="+root, nil, 200))
		if strings.Contains(result, c.deny) || strings.Contains(result, "invoice") || !strings.Contains(result, "Projekt "+filepath.Base(c.allow)) {
			t.Fatal("sibling leak or missing label", result)
		}
		c.do("/api/list?p="+c.deny, nil, 404)
		c.do("/file?p="+c.deny+"/part.prt.2", nil, 404)
		c.do("/thumb?p="+c.deny+"/part.prt.2", nil, 404)
		c.do("/thumb?p="+c.allow+"/part.prt.2", nil, 200)
		c.do("/zip", url.Values{"p": {c.allow, c.deny}}, 404)
		c.do("/file?p="+root+"/invoice.pdf", nil, 404)
		for _, rel := range []string{"/../bravo/part.prt.2", "/0000-index/metadata.ini", "/part.prt.1", "/internal.txt", "/link/part.prt.2", "/hidden/tender.pdf", "%5C..%5Cbravo/part.prt.2"} {
			c.do("/file?p="+c.allow+rel, nil, 404)
		}
	}
	if out := string(bob.do("/api/list?p="+b+"&lang=cs", nil, 200)); !strings.Contains(out, "Overview") || strings.Contains(out, "unsafe") || strings.Contains(out, "part.prt.1") {
		t.Fatal(out)
	}
	write(t, data, b+"/0000-index/01_fr.htm", `<h1>Projet</h1><img src="thumbnails/part.prt.2.png"><img src="thumbnails/internal.png"><img src="thumbnails/unrelated.png">`)
	for _, file := range []string{"internal.png", "unrelated.png"} {
		write(t, data, b+"/0000-index/thumbnails/"+file, "\x89PNG\r\n\x1a\n")
	}
	if page := string(bob.do("/overview?p="+b+"&lang=fr", nil, 200)); !strings.Contains(page, "<h1>Projet</h1>") || strings.Count(page, "data:image/png;base64,") != 1 {
		t.Fatal("wrong localized page or hidden thumbnail", page)
	}
	write(t, data, b+"/0000-index/metadata.ini", "[Directory]\nLabel\\de=<b>Werk & Plan</b>\n")
	write(t, data, b+"/0000-index/index_de.html", `<style id="nadpis"></style><div id="nadpis"></div><br id="nadpis"><h1 id="nadpis"></h1><p>Ende</p>`)
	page := string(bob.do("/overview?p="+b+"&lang=de", nil, 200))
	if strings.Count(page, "&lt;b&gt;Werk &amp; Plan&lt;/b&gt;") != 2 || strings.Contains(page, "<b>") ||
		!strings.Contains(page, `<style id="nadpis"></style>`) || !strings.Contains(page, "<p>Ende</p>") {
		t.Fatal("metadata must remain plain text in headings only", page)
	}
	raw := alice.do("/zip", url.Values{"p": {a, a + "/part.prt.2", a + "/readable"}}, 200)
	archive, e := zip.NewReader(bytes.NewReader(raw), int64(len(raw)))
	if e != nil || len(archive.File) != 2 {
		t.Fatal("wrong archive", e)
	}
	for _, item := range archive.File {
		if item.Name != a+"/part.prt.2" && item.Name != a+"/readable/public.pdf" {
			t.Fatal(item.Name)
		}
	}
	req, _ := http.NewRequest("GET", alice.url+"/file?p="+a+"/part.prt.2", nil)
	req.Header.Set("Range", "bytes=1-3")
	resp, e := alice.Do(req)
	if e != nil {
		t.Fatal(e)
	}
	chunk, _ := io.ReadAll(resp.Body)
	resp.Body.Close()
	if resp.StatusCode != 206 || string(chunk) != "ate" {
		t.Fatal("resume")
	}
	for _, c := range alice.Jar.Cookies(req.URL) {
		req.AddCookie(c)
	}
	reader := guarded{strings.NewReader("content"), func() bool { return s.allowed(req, a+"/part.prt.2") }}
	if _, e := reader.Read(make([]byte, 1)); e != nil {
		t.Fatal(e)
	}
	admin.grant(aid, a, 1)
	if _, e := reader.Read(make([]byte, 1)); e == nil {
		t.Fatal("revocation ignored")
	}
	alice.do("/file?p="+a+"/part.prt.2", nil, 404)
	if strings.Contains(string(alice.do("/api/list?p="+a, nil, 200)), "part.prt") {
		t.Fatal("see exposed files")
	}
	admin.admin(map[string]any{"Op": "disable", "ID": aid})
	alice.do("/api/me", nil, 401)
	admin.admin(map[string]any{"Op": "enable", "ID": aid})
	pass := admin.admin(map[string]any{"Op": "password", "ID": aid, "Generate": true})
	alice.login("Alice", pass)
	admin.admin(map[string]any{"Op": "delete", "ID": aid})
	alice.do("/api/me", nil, 401)
	admin.do("/file?p="+a+"/part.prt.2", nil, 200)
	admin.admin(map[string]any{"Op": "password", "ID": bid, "Password": random(16)})
	bob.do("/api/me", nil, 401)
	req, _ = http.NewRequest("POST", admin.url+"/api/logout", nil)
	req.Header.Set("Origin", "https://example.invalid")
	resp, e = admin.Do(req)
	if e != nil {
		t.Fatal(e)
	}
	resp.Body.Close()
	if resp.StatusCode != 403 {
		t.Fatal("cross origin request accepted")
	}
}
func TestPublishing(t *testing.T) {
	keyring.MockInit()
	s, b := fixture(t)
	t.Setenv("ZIMA_STORAGE_URL", b.url)
	local := t.TempDir()
	if e := os.MkdirAll(filepath.Join(local, "client/project/empty"), 0700); e != nil {
		t.Fatal(e)
	}
	write(t, local, "client/project/0000-index/metadata.ini", "[Directory]\nLabel\\cs=Čerpadlo")
	write(t, local, "client/project/0000-index/ftp-server.conf", "not public")
	write(t, local, "client/project/empty.pdf", "")
	write(t, local, "client/project/other-source/do-not-copy.pdf", "private")
	write(t, local, "client/project/design.prtz", strings.Repeat("x", 9<<20))
	write(t, local, "client/project/config.ini", "local")
	code := b.admin(map[string]any{"Op": "pair", "Name": "Data", "Identity": "Alice"})
	q := request{Source: "local-source", Identity: "local-person", Root: local, Folder: filepath.Join(local, "client", "project"), Code: code, Exclude: []string{"client/project/other-source"}}
	plan, e := run(q)
	if e != nil || plan.Folders != 3 || plan.New != 3 || plan.Skipped != 3 || plan.Identity != "Alice" {
		t.Fatalf("plan %+v %v", plan, e)
	}
	b.do("/api/pair", map[string]string{"Code": code}, 403)
	key := plan.Source + "/client/project/design.prtz"
	b.do("/file?p="+key, nil, 404)
	q.Code = ""
	q.Fingerprint = plan.Fingerprint
	originalInfo, _ := os.Stat(filepath.Join(local, "client/project/empty.pdf"))
	write(t, local, "client/project/empty.pdf", "race")
	if _, e = run(q); e == nil {
		t.Fatal("stale plan")
	}
	write(t, local, "client/project/empty.pdf", "")
	if err := os.Chtimes(filepath.Join(local, "client/project/empty.pdf"), originalInfo.ModTime(), originalInfo.ModTime()); err != nil {
		t.Fatal(err)
	}
	var deviceID string
	for id := range s.db.Devices {
		deviceID = id
	}
	part := filepath.Join(s.state, "incoming-"+digest(deviceID+"/"+key+"/"+digest(strings.Repeat("x", 9<<20))))
	if e = os.WriteFile(part, []byte("xxx"), 0600); e != nil {
		t.Fatal(e)
	}
	resume := q
	resume.Fingerprint, resume.Details = "", true
	if next, err := run(resume); err != nil || next.ResumedBytes != 3 || next.Fingerprint != plan.Fingerprint {
		t.Fatal("partial bytes or preview binding", next, err)
	}
	if _, e = run(q); e != nil {
		t.Fatal(e)
	}
	b.do("/api/list?p="+plan.Source+"/client/project/empty", nil, 200)
	if size := len(b.do("/file?p="+key, nil, 200)); size != 9<<20 {
		t.Fatal(size)
	}
	q.Fingerprint = ""
	if plan, e = run(q); e != nil || plan.Same != 3 || plan.Bytes != 0 {
		t.Fatal(plan, e)
	}
	if err := os.Remove(filepath.Join(local, "client/project/empty.pdf")); err != nil {
		t.Fatal(err)
	}
	write(t, local, "client/project/design.prtz", "changed")
	if plan, e = run(q); e != nil || plan.Changed != 1 {
		t.Fatal(plan, e)
	}
	q.Fingerprint = plan.Fingerprint
	if _, e = run(q); e != nil {
		t.Fatal(e)
	}
	b.do("/file?p="+plan.Source+"/client/project/empty.pdf", nil, 200)
	if string(b.do("/file?p="+key, nil, 200)) != "changed" {
		t.Fatal("update")
	}
	b.admin(map[string]any{"Op": "revoke", "ID": deviceID})
	if _, e = run(q); e == nil || e.Error() != "pair" {
		t.Fatal("revocation")
	}
	for _, bad := range []string{local, t.TempDir()} {
		q.Folder = bad
		if _, e = run(q); e == nil || e.Error() != "folder" {
			t.Fatal("outside source")
		}
	}
}

type clientTransport func(*http.Request) (*http.Response, error)

func (f clientTransport) RoundTrip(r *http.Request) (*http.Response, error) { return f(r) }

func TestInterruptedPublishing(t *testing.T) {
	keyring.MockInit()
	s, b := fixture(t)
	t.Setenv("ZIMA_STORAGE_URL", b.url)
	local := t.TempDir()
	data := strings.Repeat("x", 9<<20)
	write(t, local, "folder/part.bin", data)
	q := request{Root: local, Folder: filepath.Join(local, "folder"), Source: "docs", Identity: "owner",
		Code: b.admin(map[string]any{"Op": "pair", "Name": "Documents", "Identity": "Owner"})}
	old := transport.Transport
	defer func() { transport.Transport = old }()
	lost := map[string]bool{}
	uploads := 0
	transport.Transport = clientTransport(func(r *http.Request) (*http.Response, error) {
		resp, err := http.DefaultTransport.RoundTrip(r)
		if err == nil && resp.StatusCode == 200 && r.URL.Path != "/api/pair" {
			if r.URL.Path == "/api/upload" {
				uploads++
			}
			key := r.URL.Path + r.URL.Query().Get("directory") + r.URL.Query().Get("offset")
			if !lost[key] {
				lost[key] = true
				resp.Body.Close()
				return nil, errors.New("lost acknowledgement")
			}
		}
		return resp, err
	})
	p, err := run(q)
	if err != nil || p.New != 1 {
		t.Fatal(p, err)
	}
	q.Code, q.Fingerprint = "", p.Fingerprint
	if _, err = run(q); err != nil || uploads != 3 || len(lost) != 5 {
		t.Fatal("expected one directory and two chunks, without replay", uploads, lost, err)
	}
	transport.Transport = old
	q.Fingerprint = ""
	if p, err = run(q); err != nil || p.Same != 1 || p.Bytes != 0 {
		t.Fatal("resumed upload mismatch", p, err)
	}

	// A second publisher replaces the destination during a connection failure.
	write(t, local, "folder/part.bin", "new content")
	p, err = run(q)
	if err != nil || p.Changed != 1 {
		t.Fatal(p, err)
	}
	q.Fingerprint = p.Fingerprint
	key := p.Source + "/folder/part.bin"
	uploads = 0
	transport.Transport = clientTransport(func(r *http.Request) (*http.Response, error) {
		if r.URL.Path == "/api/upload" {
			r.Body.Close()
			uploads++
			write(t, s.root.Name(), key, "someone else's update")
			return nil, errors.New("interrupted")
		}
		return http.DefaultTransport.RoundTrip(r)
	})
	if _, err = run(q); err == nil || err.Error() != "changed" || uploads != 1 {
		t.Fatal("unconfirmed replacement attempted", uploads, err)
	}
	if string(b.do("/file?p="+key, nil, 200)) != "someone else's update" {
		t.Fatal("concurrent edit lost")
	}
}

func TestWholeSource(t *testing.T) {
	keyring.MockInit()
	s, admin := fixture(t)
	t.Setenv("ZIMA_STORAGE_URL", admin.url)
	local := t.TempDir()
	write(t, local, "Report.pdf", "root")
	write(t, local, "Project/Part.prtz", "child")
	write(t, local, "0000-index/index_en.html", `<p>Overview at source</p><img src="logo.png"><img data-name="01"><img src="../private.png">`)
	write(t, local, "0000-index/logo.png", "\x89PNG\r\n\x1a\n")
	write(t, local, "0000-index/01.jpg", "\xff\xd8\xff")
	write(t, local, "0000-index/thumbnails/Report.pdf.png", "thumbnail")
	write(t, local, "0000-index/private.png", "image")
	private := []string{"config.ini", "credentials.json", "ftp-server.conf", "secret.pem", ".env",
		"0000-index/secret.txt", "0000-index/thumbnails/test.exe", ".zima-backups/older", "Other/private.txt"}
	for _, file := range private {
		write(t, local, file, "private")
	}
	q := request{Root: local, Folder: local, Source: "docs", Identity: "owner", WholeSource: true, Exclude: []string{"Other"}}
	q.Code = admin.admin(map[string]any{"Op": "pair", "Name": "Documents", "Identity": "Owner"})
	for _, bad := range []string{filepath.Join(local, "Project"), t.TempDir()} {
		wrong := q
		wrong.Folder = bad
		if _, e := run(wrong); e == nil || e.Error() != "folder" {
			t.Fatal("whole-source flag accepted a different folder")
		}
	}
	plan, e := run(q)
	if e != nil || plan.New != 7 || plan.Folders != 3 || plan.Skipped != len(private) || plan.Folder != "." {
		t.Fatal(plan, e)
	}
	q.Code = ""
	q.Details = true
	details, err := run(q)
	if err != nil || details.Fingerprint != plan.Fingerprint || len(details.SkippedItems) != len(private) || len(plan.SkippedItems) != 0 {
		t.Fatal("skipped items changed the upload plan", err)
	}
	want := map[string]string{
		"config.ini": "protected", "credentials.json": "protected", "ftp-server.conf": "protected",
		"secret.pem": "protected", ".env": "hidden", "0000-index/secret.txt": "index",
		"0000-index/thumbnails/test.exe": "index", ".zima-backups": "hidden", "Other": "source",
	}
	for _, entry := range details.SkippedItems {
		if entry.Reason != want[entry.Path] || entry.Directory != (entry.Path == ".zima-backups" || entry.Path == "Other") {
			t.Fatalf("unexpected skipped item %+v", entry)
		}
		delete(want, entry.Path)
	}
	if len(want) != 0 {
		t.Fatal("missing skipped entries", want)
	}
	q.Fingerprint = plan.Fingerprint
	src := plan.Source
	admin.do("/file?p="+src+"/Report.pdf", nil, 404)
	orig, _ := os.Stat(filepath.Join(local, "Report.pdf"))
	write(t, local, "Report.pdf", "edit")
	if _, e = run(q); e == nil || e.Error() != "changed" {
		t.Fatal("accepted a stale preview")
	}
	write(t, local, "Report.pdf", "root")
	if err := os.Chtimes(filepath.Join(local, "Report.pdf"), orig.ModTime(), orig.ModTime()); err != nil {
		t.Fatal(err)
	}
	if _, e = run(q); e != nil {
		t.Fatal(e)
	}
	for _, file := range private {
		if _, err := s.root.Lstat(src + "/" + file); !os.IsNotExist(err) {
			t.Fatalf("unexpected file %s: %v", file, err)
		}
	}
	q.Fingerprint = ""
	if repeat, err := run(q); err != nil || repeat.Same != 7 || repeat.Bytes != 0 || repeat.Folders != 0 {
		t.Fatal(repeat, err)
	}
	doc := string(admin.do("/overview?p="+src, nil, 200))
	if !strings.Contains(doc, "data:image/png;base64,") || !strings.Contains(doc, "data:image/jpeg;base64,") || strings.Contains(doc, "private.png") {
		t.Fatal("unexpected overview images", doc)
	}
	admin.do("/file?p="+src+"/0000-index/logo.png", nil, 404)
	list := string(admin.do("/api/list?p="+src, nil, 200))
	if !strings.Contains(list, "Overview at source") || !strings.Contains(list, `"Thumb":"`+src+"/Report.pdf") {
		t.Fatal(list)
	}
	admin.do("/file?p="+src+"/Project/Part.prtz", nil, 200)
	q.LinkOnly = true
	link, e := run(q)
	token, ok := strings.CutPrefix(link.Link, admin.url+"/#item=")
	if e != nil || !ok {
		t.Fatal("source link", e)
	}
	user, uid := admin.customer("Visitor")
	user.do("/api/resolve", token, 404)
	admin.grant(uid, src+"/Project", 2)
	var got linkTarget
	if json.Unmarshal(user.do("/api/resolve", token, 200), &got) != nil || !got.Dir || got.Path != src {
		t.Fatal(got)
	}
	list = string(user.do("/api/list?p="+src, nil, 200))
	if !strings.Contains(list, "Project") || strings.Contains(list, "Report.pdf") || strings.Contains(list, "Overview at source") {
		t.Fatal(list)
	}
	user.do("/file?p="+src+"/Report.pdf", nil, 404)
	admin.grant(uid, src, 2)
	if string(user.do("/file?p="+src+"/Report.pdf", nil, 200)) != "root" {
		t.Fatal("root file changed")
	}
}

func TestPrivateLinks(t *testing.T) {
	keyring.MockInit()
	s, b := fixture(t)
	t.Setenv("ZIMA_STORAGE_URL", b.url)
	folder, name := "Client & Co/Čepy + 1", "Test #100%.pdf"
	root := t.TempDir()
	write(t, root, folder+"/"+name, "file")
	q := request{Root: root, Source: "test", Identity: "publisher", Folder: filepath.Join(root, folder), Code: b.admin(map[string]any{"Op": "pair", "Name": "Workshop", "Identity": "Publisher"})}
	plan, e := run(q)
	if e != nil {
		t.Fatal(e)
	}
	q.Code = ""
	link := q
	link.LinkOnly = true
	if _, e = run(link); e == nil || e.Error() != "http 404" {
		t.Fatal("unpublished folder", e)
	}
	q.Fingerprint = plan.Fingerprint
	if _, e = run(q); e != nil {
		t.Fatal(e)
	}
	token := func(req request) string {
		got, e := run(req)
		if e != nil {
			t.Fatal(e)
		}
		id, ok := strings.CutPrefix(got.Link, b.url+"/#item=")
		if !ok || len(id) < 32 || strings.ContainsAny(id, "/?#=&") || strings.Contains(id, "Client") {
			t.Fatal("bad link")
		}
		return id
	}
	dir := token(link)
	link.Folder = filepath.Join(link.Folder, name)
	file := token(link)
	p := plan.Source + "/" + folder
	user, uid := b.customer("Worker")
	const route = "/api/resolve"
	sessionFor(t, b.url).do(route, file, 401)
	for _, id := range []string{file, dir, file + "x", "invalid"} {
		user.do(route, id, 404)
	}
	b.fileGrant(uid, p+"/"+name, 2)
	user.do(route, file, 200)
	b.fileGrant(uid, p+"/"+name, -1)
	user.do(route, file, 404)
	b.grant(uid, p, 1)
	user.do(route, file, 404)
	user.do(route, dir, 200)
	b.grant(uid, p, 2)
	b.fileGrant(uid, p+"/"+name, 0)
	user.do(route, file, 404)
	b.fileGrant(uid, p+"/"+name, -1)
	user.do(route, dir+"x", 404)
	for id, want := range map[string]linkTarget{dir: {p, true}, file: {p + "/" + name, false}} {
		var v linkTarget
		if json.Unmarshal(user.do(route, id, 200), &v) != nil || v != want {
			t.Fatal("target", v)
		}
	}
	restarted, err := start(filepath.Dir(s.state), "", true)
	if err != nil {
		t.Fatal(err)
	}
	defer restarted.root.Close()
	a, err := restarted.linkCipher(false)
	raw, decodeErr := base64.RawURLEncoding.DecodeString(file)
	if err != nil || decodeErr != nil {
		t.Fatal("restart", err, decodeErr)
	}
	if _, err = a.Open(nil, nil, raw, nil); err != nil {
		t.Fatal("lost link after restart")
	}
	b.grant(uid, p, 0)
	user.do(route, file, 404)
	user.do(route, dir, 404)
	link.Exclude = []string{"Client & Co"}
	if _, e = run(link); e == nil {
		t.Fatal("nested source accepted")
	}
	link.Exclude = nil
	write(t, root, folder+"/not-sent.pdf", "other")
	link.Folder = filepath.Join(root, folder, "not-sent.pdf")
	if _, e = run(link); e == nil || e.Error() != "http 404" {
		t.Fatal("missing file", e)
	}
	if err := s.root.Remove(p + "/" + name); err != nil {
		t.Fatal(err)
	}
	b.do(route, file, 404)
	b.do(route, dir, 200)
}

func TestPrivatePDFPreview(t *testing.T) {
	s, admin := fixture(t)
	admin.admin(map[string]any{"Op": "pair", "Name": "PDF", "Identity": "Publisher"})
	var src string
	for key := range s.db.Sources {
		src = key
	}
	dir := src + "/Drawings"
	file := dir + "/Díl 1.PDF"
	const document = "%PDF-1.7\nsynthetic document\n%%EOF"
	write(t, s.root.Name(), file, document)
	write(t, s.root.Name(), dir+"/renamed.pdf", "<html>Not a drawing</html>")
	write(t, s.root.Name(), dir+"/other.dxf", document)
	write(t, s.root.Name(), dir+"/0000-index/private.pdf", document)
	user, id := admin.customer("Reader")
	path := "?p=" + url.QueryEscape(file)
	preview := "/pdf" + path
	sessionFor(t, admin.url).do(preview, nil, 401)
	user.do(preview, nil, 404)
	admin.grant(id, dir, 2)
	for _, name := range []string{"renamed.pdf", "other.dxf", "0000-index/private.pdf"} {
		user.do("/pdf?p="+dir+"/"+name, nil, 404)
	}
	for _, test := range []struct {
		route, method, byteRange, mime, disposition, body string
		status                                            int
	}{
		{preview, "GET", "", "application/pdf", "inline", document, 200},
		{preview, "HEAD", "", "application/pdf", "inline", "", 200},
		{preview, "GET", "bytes=5-7", "application/pdf", "inline", "1.7", 206},
		{"/file" + path, "GET", "", "application/octet-stream", "attachment", document, 200},
	} {
		req, err := http.NewRequest(test.method, user.url+test.route, nil)
		if err != nil {
			t.Fatal(err)
		}
		if test.byteRange != "" {
			req.Header.Set("Range", test.byteRange)
		}
		res, err := user.Do(req)
		if err != nil {
			t.Fatal(err)
		}
		body, err := io.ReadAll(res.Body)
		res.Body.Close()
		h := res.Header
		if err != nil || res.StatusCode != test.status || string(body) != test.body ||
			h.Get("Content-Type") != test.mime || !strings.HasPrefix(h.Get("Content-Disposition"), test.disposition+";") ||
			h.Get("Cache-Control") != "private, no-store" || h.Get("X-Content-Type-Options") != "nosniff" ||
			h.Get("Cross-Origin-Resource-Policy") != "same-origin" || h.Get("Referrer-Policy") != "no-referrer" {
			t.Fatalf("unexpected %s response: %s %v", test.method, res.Status, h)
		}
	}
	admin.fileGrant(id, file, 0)
	user.do(preview, nil, 404)
	admin.fileGrant(id, file, 2)
	user.do(preview, nil, 200)
	user.do("/api/logout", map[string]string{}, 200)
	user.do(preview, nil, 401)
}
