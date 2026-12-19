package main

import (
	"bytes"
	"encoding/json"
	"image"
	"image/jpeg"
	"image/png"
	"path/filepath"
	"testing"
)

func TestPortalAppearance(t *testing.T) {
	s, admin := fixture(t)
	user, uid := admin.customer("Viewer")
	anon := sessionFor(t, admin.url)
	theme := map[string]string{"Theme": "light"}
	anon.do("/api/theme", theme, 401)
	user.do("/api/theme", theme, 200)
	user.do("/api/theme", map[string]string{"Theme": "unknown"}, 400)
	admin.do("/api/theme", map[string]string{"Theme": "dark"}, 200)
	for client, expected := range map[browser]string{admin: "dark", user: "light"} {
		var me struct{ Theme string }
		if json.Unmarshal(client.do("/api/me", nil, 200), &me) != nil || me.Theme != expected {
			t.Fatal("theme does not match signed-in user")
		}
	}
	var buf bytes.Buffer
	if err := jpeg.Encode(&buf, image.NewGray(image.Rect(0, 0, 32, 12)), nil); err != nil {
		t.Fatal(err)
	}
	buf.WriteString("discard this trailer")
	action := map[string]any{"Op": "editUsers", "Logo": buf.Bytes(), "LogoVersion": digest("")}
	anon.do("/api/admin", action, 401)
	user.do("/api/admin", action, 403)
	action["Changes"] = []map[string]string{{"ID": "missing"}}
	admin.do("/api/admin", action, 400)
	if !bytes.Equal(anon.do("/logo.png", nil, 200), anon.do("/logo.svg", nil, 200)) {
		t.Fatal("failed account edit published logo")
	}
	delete(action, "Changes")
	admin.do("/api/admin", action, 200)
	logo := anon.do("/logo.png", nil, 200)
	cfg, err := png.DecodeConfig(bytes.NewReader(logo))
	if err != nil || cfg.Width != 32 || cfg.Height != 12 || bytes.Contains(logo, []byte("discard this trailer")) {
		t.Fatal("custom logo must only contain decoded image pixels")
	}
	if !bytes.Contains(anon.do("/", nil, 200), []byte(`src="/logo.png"`)) {
		t.Fatal("custom logo missing from sign-in page")
	}
	anon.do("/api/list", nil, 401)
	reopened, err := start(filepath.Dir(s.state), "", true)
	if err != nil {
		t.Fatal(err)
	}
	defer reopened.root.Close()
	if !bytes.Equal(reopened.db.HeaderLogo, logo) || reopened.db.Users[uid].Theme != "light" {
		t.Fatal("lost logo or user theme on restart")
	}
	action["Logo"] = ""
	admin.do("/api/admin", action, 412)
	if !bytes.Equal(anon.do("/logo.png", nil, 200), logo) {
		t.Fatal("stale draft overwrote logo")
	}
	action["LogoVersion"] = digest(string(logo))
	admin.do("/api/admin", action, 200)
	if !bytes.Contains(anon.do("/", nil, 200), []byte(`src="/logo.svg"`)) {
		t.Fatal("default logo not restored")
	}
	for _, invalid := range [][]byte{[]byte("<svg/>"), make([]byte, (1<<20)+1)} {
		admin.do("/api/admin", map[string]any{"Op": "editUsers", "Logo": invalid, "LogoVersion": digest("")}, 422)
	}
	for _, rect := range []image.Rectangle{image.Rect(0, 0, 2049, 1), image.Rect(0, 0, 1, 1025)} {
		buf.Reset()
		if err := png.Encode(&buf, image.NewGray(rect)); err != nil {
			t.Fatal(err)
		}
		if _, ok := headerPNG(buf.Bytes()); ok {
			t.Fatal("accepted oversized logo")
		}
	}
}
