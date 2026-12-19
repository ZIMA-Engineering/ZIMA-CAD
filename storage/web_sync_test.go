package main

import (
	"bytes"
	"encoding/json"
	"io"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"strconv"
	"testing"
)

func (b browser) syncRequest(route string, body []byte, want int) []byte {
	b.Helper()
	req, err := http.NewRequest("POST", b.url+"/api/sync/"+route, bytes.NewReader(body))
	if err != nil {
		b.Fatal(err)
	}
	req.Header.Set("X-Storage-Sync", "1")
	resp, err := b.Do(req)
	if err != nil {
		b.Fatal(err)
	}
	defer resp.Body.Close()
	raw, err := io.ReadAll(resp.Body)
	if err != nil || resp.StatusCode != want {
		b.Fatalf("%s status %d want %d, %v", route, resp.StatusCode, want, err)
	}
	return raw
}

func (b browser) sendChunk(key, previous, sum string, size, offset int, body []byte, want int) {
	b.Helper()
	params := url.Values{"p": {key}, "previous": {previous}, "sum": {sum}, "size": {strconv.Itoa(size)}, "offset": {strconv.Itoa(offset)}}
	b.syncRequest("upload?"+params.Encode(), body, want)
}

func TestWebSync(t *testing.T) {
	s, admin := fixture(t)
	user, id := admin.customer("Alice")
	other, _ := admin.customer("Bob")
	admin.admin(map[string]any{"Op": "pair", "Name": "Workshop", "Identity": "Publisher"})
	var src string
	for k := range s.db.Sources {
		src = k
	}
	dir := src + "/Inbox"
	key := dir + "/old.pdf"
	write(t, s.root.Name(), key, "old")
	write(t, s.root.Name(), dir+"/review.pdf", "read only")
	write(t, s.root.Name(), dir+"/restricted/part.pdf", "hidden")
	write(t, s.root.Name(), dir+"/filtered/0000-index/files.ini", "[Files]"+"\nInclude=*.pdf\n")
	write(t, s.root.Name(), dir+"/filtered/hidden.txt", "hidden")
	upload := func(b browser, key, prev, data string, code int) {
		t.Helper()
		b.sendChunk(key, prev, digest(data), len(data), 0, []byte(data), code)
	}
	admin.grant(id, dir, 2)
	upload(user, key, digest("old"), "read only", 403)
	admin.fileGrant(id, key, writeLevel)
	upload(user, dir+"/sibling.pdf", "", "outside", 403)
	upload(user, key, digest("old"), "exact", 200)
	admin.fileGrant(id, key, -1)
	admin.grant(id, dir, writeLevel)
	admin.grant(id, dir+"/restricted", 0)
	admin.fileGrant(id, dir+"/review.pdf", 2)
	user.do("/api/sync/plan", []string{key}, 403)
	user.do("/api/upload", map[string]string{}, 403)
	upload(admin, key, digest("exact"), "no implicit write", 403)
	upload(other, key, digest("exact"), "unauthorized", 403)
	blocked := []string{dir + "/review.pdf", dir + "/restricted/part.pdf", dir + "/restricted/new.pdf", src + "/outside.pdf",
		dir + "/.private", dir + "/0000-index/files.ini", dir + "/../outside.pdf", dir + "/config.ini", dir + "/private.key",
		dir + "/filtered/hidden.txt", dir + "/filtered/new.txt", dir + "/filtered", src, dir + "/review.pdf/child"}
	keys, _ := json.Marshal(append([]string{key, dir + "/new/sub.pdf"}, blocked...))
	var plan []comparison
	if err := json.Unmarshal(user.syncRequest("plan", keys, 200), &plan); err != nil || len(plan) != len(blocked)+2 || plan[0].Current != digest("exact") || !plan[1].Allowed || plan[1].Current != "" {
		t.Fatal("incorrect plan", err, plan)
	}
	for i, k := range blocked {
		if plan[i+2] != (comparison{}) {
			t.Fatal("leaked metadata", k)
		}
		upload(user, k, "", "blocked", 403)
	}
	old, current, next := dir+"/gear.asm.9", dir+"/gear.asm.307", dir+"/gear.asm.308"
	write(t, s.root.Name(), old, "first")
	write(t, s.root.Name(), current, "second")
	mixed, _ := json.Marshal([]string{key, old, current, next, dir + "/fresh/frame.drw.1"})
	var revisions []comparison
	if err := json.Unmarshal(user.syncRequest("plan", mixed, 200), &revisions); err != nil || len(revisions) != 5 || !revisions[0].Allowed || revisions[1] != (comparison{}) || revisions[2].Current != digest("second") || !revisions[3].Allowed || !revisions[4].Allowed {
		t.Fatal("revision plan", err, revisions)
	}
	upload(user, old, digest("first"), "rewrite", 403)
	upload(user, current, digest("second"), "revised", 200)
	upload(user, next, "", "latest", 200)
	upload(user, current, digest("revised"), "stale", 403)
	upload(user, dir+"/fresh/frame.drw.1", "", "new", 200)
	upload(user, key, "", "stale", 409)
	upload(user, key, digest("old"), "stale", 409)
	user.sendChunk(key, plan[0].Current, digest("wrong"), 3, 0, []byte("new"), 422)
	if body, err := s.root.ReadFile(key); err != nil || string(body) != "exact" {
		t.Fatal("lost original")
	}
	upload(user, key, plan[0].Current, "new", 200)
	upload(user, dir+"/new/sub.pdf", "", "", 200)
	user.do("/file?p="+url.QueryEscape(key), nil, 200)
	if body, err := s.root.ReadFile(dir + "/new/sub.pdf"); err != nil || len(body) != 0 {
		t.Fatal("missing empty file")
	}
	if body, err := os.ReadFile(filepath.Join(s.state, "deliveries.jsonl")); err != nil || !bytes.Contains(body, []byte("web-"+id)) || !bytes.Contains(body, []byte("Alice")) {
		t.Fatal("missing audit")
	}
}

func TestWebChunkGuard(t *testing.T) {
	s, admin := fixture(t)
	user, id := admin.customer("Alice")
	admin.admin(map[string]any{"Op": "pair", "Name": "Workshop", "Identity": "Publisher"})
	var dir string
	for k := range s.db.Sources {
		dir = k
	}
	key := dir + "/part.bin"
	write(t, s.root.Name(), key, "old")
	admin.grant(id, dir, writeLevel)
	data := bytes.Repeat([]byte{7}, syncBlock+1)
	_, sum, err := webHashes(bytes.NewReader(data), int64(len(data)))
	if err != nil {
		t.Fatal(err)
	}
	start := func() { t.Helper(); user.sendChunk(key, digest("old"), sum, len(data), 0, data[:syncBlock], 200) }
	finish := func(target string, want int) {
		t.Helper()
		user.sendChunk(target, digest("old"), sum, len(data), syncBlock, data[syncBlock:], want)
	}
	finish(key, 409)
	start()
	finish(dir+"/other.bin", 409)
	if body, err := s.root.ReadFile(key); err != nil || string(body) != "old" {
		t.Fatal("published incomplete file")
	}
	admin.grant(id, dir, 2)
	finish(key, 403)
	admin.grant(id, dir, writeLevel)
	write(t, s.root.Name(), key, "changed")
	finish(key, 409)
	if body, err := s.root.ReadFile(key); err != nil || string(body) != "changed" {
		t.Fatal("lost intervening change")
	}
	write(t, s.root.Name(), key, "old")
	start()
	finish(key, 200)
	if body, err := s.root.ReadFile(key); err != nil || !bytes.Equal(body, data) {
		t.Fatal("corrupt upload")
	}
	if _, err := os.Stat(filepath.Join(s.state, "web-incoming-"+digest(id))); !os.IsNotExist(err) {
		t.Fatal("left private partial file")
	}
}

func TestEditUsersAtomic(t *testing.T) {
	s, admin := fixture(t)
	user, id := admin.customer("Alice")
	admin.admin(map[string]any{"Op": "pair", "Name": "Workshop", "Identity": "Publisher"})
	var dir string
	for k := range s.db.Sources {
		dir = k
	}
	original := s.db.Users[id]
	name := "New login"
	rename := accountChange{ID: id, Name: &name, Version: original.grantVersion()}
	edit := func(code int, changes ...accountChange) {
		t.Helper()
		admin.do("/api/admin", map[string]any{"Op": "editUsers", "Changes": changes}, code)
	}
	grant := accountChange{ID: id, Folder: dir, Level: writeLevel, Version: original.grantVersion()}
	bad := grant
	bad.Folder += "/absent"
	edit(404, rename, grant, bad)
	name = "ADMIN"
	edit(409, grant, rename)
	user.do("/api/me", nil, 200)
	if s.db.Users[id].grantVersion() != original.grantVersion() {
		t.Fatal("partial update")
	}
	name = "New login"
	edit(200, rename, grant)
	user.do("/api/me", nil, 401)
	got := s.db.Users[id]
	if got.Name != name || got.Hash != original.Hash || got.Salt != original.Salt || got.level(dir) != writeLevel {
		t.Fatal("rename lost account data")
	}
	grant.Level = 0
	edit(412, grant)
	if s.db.Users[id].level(dir) != writeLevel {
		t.Fatal("stale edit applied")
	}
}
