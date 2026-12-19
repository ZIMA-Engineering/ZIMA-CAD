package main

import (
	"bytes"
	"image"
	_ "image/jpeg"
	"image/png"
	"net/http"
)

// Only decoded pixels may become public. Drop metadata, trailing bytes and
// the original filename. The empty string is reserved for the built-in logo.
func headerPNG(data []byte) ([]byte, bool) {
	const maxBytes = 1 << 20
	if len(data) > maxBytes {
		return nil, false
	}
	cfg, kind, err := image.DecodeConfig(bytes.NewReader(data))
	if err != nil || (kind != "png" && kind != "jpeg") || cfg.Width > 2048 || cfg.Height > 1024 {
		return nil, false
	}
	img, _, err := image.Decode(bytes.NewReader(data))
	if err != nil {
		return nil, false
	}
	var out bytes.Buffer
	if png.Encode(&out, img) != nil || out.Len() > maxBytes {
		return nil, false
	}
	return out.Bytes(), true
}

func (s *server) setTheme(w http.ResponseWriter, r *http.Request) {
	var q struct{ Theme string }
	if !read(w, r, &q) {
		return
	}
	if q.Theme != "system" && q.Theme != "light" && q.Theme != "dark" {
		reject(w, 400)
		return
	}
	s.Lock()
	defer s.Unlock()
	u, ok := s.userLocked(r)
	if !ok {
		reject(w, 401)
		return
	}
	if u.Theme != q.Theme {
		d := s.clone()
		u.Theme = q.Theme
		d.Users[u.ID] = u
		if s.save(d) != nil {
			reject(w, 500)
			return
		}
	}
	reply(w, true)
}
