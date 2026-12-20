package main

import (
	"bytes"
	"io"
	"net/http"
	"net/url"
	"strings"
	"testing"
)

// A copied browser URL is a location, not a grant. Reuse the same URL and
// sessions throughout the permission changes, including PDF viewer requests.
func TestDirectAddressRequiresCurrentAccess(t *testing.T) {
	s, admin := fixture(t)
	admin.admin(map[string]any{"Op": "pair", "Name": "Workshop", "Identity": "Publisher"})
	var src string
	for key := range s.db.Sources {
		src = key
	}
	dir := src + "/Projects/Customer A"
	otherDir := src + "/Projects/Customer B"
	const name = "/Drawing 42.pdf"
	const contents = "%PDF-1.7\nprivate test drawing\n%%EOF"
	write(t, s.root.Name(), dir+name, contents)
	write(t, s.root.Name(), otherDir+name, "%PDF-1.7\nother drawing\n%%EOF")
	write(t, s.root.Name(), dir+"/0000-index/thumbnails/Drawing 42.pdf.png", "\x89PNG\r\n\x1a\n")
	reader, id := admin.customer("Reader")
	other, otherID := admin.customer("Other")
	admin.grant(id, dir, 2)
	admin.grant(otherID, otherDir, 2)
	other.do("/pdf?p="+url.QueryEscape(otherDir+name), nil, 200)
	anonymous := sessionFor(t, admin.url)
	file := dir + name
	check := func(b browser, denied int) {
		t.Helper()
		for _, path := range []string{"/file", "/pdf", "/thumb"} {
			for _, mode := range []string{"GET", "HEAD", "range"} {
				method := http.MethodGet
				if mode == "HEAD" {
					method = http.MethodHead
				}
				req, err := http.NewRequest(method, b.url+path+"?p="+url.QueryEscape(file), nil)
				if err != nil {
					t.Fatal(err)
				}
				if mode == "range" {
					req.Header.Set("Range", "bytes=0-4")
				}
				resp, err := b.Do(req)
				if err != nil {
					t.Fatal(err)
				}
				data, err := io.ReadAll(resp.Body)
				resp.Body.Close()
				if err != nil {
					t.Fatal(err)
				}
				status := denied
				if denied == 0 {
					status = http.StatusOK
					if mode == "range" {
						status = http.StatusPartialContent
					}
				}
				if resp.StatusCode != status || !strings.Contains(resp.Header.Get("Cache-Control"), "no-store") {
					t.Fatalf("%s %s: got %d, want %d with no-store", mode, path, resp.StatusCode, status)
				}
				if denied != 0 {
					for _, header := range []string{"Content-Range", "Content-Disposition", "Last-Modified", "ETag"} {
						if resp.Header.Get(header) != "" {
							t.Fatalf("denied %s %s returned %s", mode, path, header)
						}
					}
					if bytes.Contains(data, []byte("%PDF-")) || bytes.Contains(data, []byte("PNG")) || bytes.Contains(data, []byte(name[1:])) {
						t.Fatalf("denied %s %s returned private data", mode, path)
					}
				} else if path != "/thumb" && mode == "GET" && string(data) != contents {
					t.Fatal("wrong customer file")
				}
			}
		}
		status := denied
		if status == 0 {
			status = 200
		}
		b.do("/zip", url.Values{"p": {file}}, status)
	}
	check(anonymous, 401)
	check(other, 404)
	other.do("/api/list?p="+url.QueryEscape(dir), nil, 404)
	check(reader, 0)
	admin.fileGrant(id, file, 0)
	check(reader, 404)
	admin.fileGrant(id, file, -1)
	check(reader, 0)
	admin.grant(id, dir, 1)
	check(reader, 404)
	admin.grant(id, dir, 0)
	check(reader, 404)
	reader.do("/api/list?p="+url.QueryEscape(dir), nil, 404)
	admin.grant(id, dir, 2)
	check(reader, 0)
	reader.do("/api/logout", map[string]string{}, 200)
	check(reader, 401)
}
