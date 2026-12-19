package main

import (
	"bytes"
	"encoding/base64"
	"io"
	"io/fs"
	"net/http"
	"net/url"
	"path"
	"regexp"
	"strings"

	"golang.org/x/net/html"
)

// Keep the portal's English fallback and also handle Czech-only projects
// and the numbered start pages supported by File Manager.
var indexName = regexp.MustCompile(`^(index|01)(_(cs|de|en|fr|it|pl|ru))?\.html?$`)

func (s *server) indexPage(dir, lang string) *html.Node {
	// Check the index directory once instead of probing every missing translation.
	f, err := safeOpen(s.root, path.Join(dir, "0000-index"), true)
	if err != nil {
		return nil
	}
	names, err := f.Readdirnames(-1)
	f.Close()
	if err != nil {
		return nil
	}
	pages := map[string]bool{}
	for _, name := range names {
		if indexName.MatchString(name) {
			pages[name] = true
		}
	}
	for _, suffix := range []string{"_" + lang, "_en", "", "_cs"} {
		for _, prefix := range []string{"index", "01"} {
			for _, ext := range []string{".html", ".htm"} {
				name := prefix + suffix + ext
				if !pages[name] {
					continue
				}
				delete(pages, name)
				data := s.index(dir, name)
				if len(bytes.TrimSpace(data)) == 0 {
					continue
				}
				doc, err := html.Parse(bytes.NewReader(data))
				if err == nil {
					return doc
				}
			}
		}
	}
	return nil
}

func indexRaster(name string) bool {
	switch strings.ToLower(path.Ext(name)) {
	case ".png", ".jpg", ".jpeg", ".gif", ".webp":
		return true
	}
	return false
}

// Resolve only sibling raster files or a single thumbnail name. Never let
// an uploaded page name another directory, request a URL or read arbitrary files.
func imageNames(img *html.Node) []string {
	for _, key := range []string{"src", "data-name"} {
		for _, attr := range img.Attr {
			if attr.Key != key || attr.Val == "" {
				continue
			}
			u, err := url.Parse(attr.Val)
			if err != nil || u.IsAbs() || u.Host != "" {
				continue
			}
			name := strings.TrimPrefix(u.Path, "./")
			if !visiblePath(name) || strings.Contains(strings.TrimPrefix(name, "thumbnails/"), "/") {
				continue
			}
			if strings.EqualFold(path.Ext(name), ".svg") {
				return []string{name, strings.TrimSuffix(name, path.Ext(name)) + ".png"}
			}
			if indexRaster(name) {
				return []string{name}
			}
			if key == "src" {
				continue
			}
			return []string{name + ".jpg", name + ".jpeg", name + ".png", name + ".gif", name + ".webp"}
		}
	}
	return nil
}

func imageData(name string, raw []byte) string {
	// Render vector logos as image data only, never as inline markup or a browsable document.
	if strings.EqualFold(path.Ext(name), ".svg") && bytes.Contains(raw, []byte("<svg")) {
		return "data:image/svg+xml;base64," + base64.StdEncoding.EncodeToString(raw)
	}
	switch mime := http.DetectContentType(raw); mime {
	case "image/png", "image/jpeg", "image/webp", "image/gif":
		return "data:" + mime + ";base64," + base64.StdEncoding.EncodeToString(raw)
	}
	return ""
}

// Directory branding follows the File Manager. Only direct children of the
// private index can be used, with a bounded image budget for each listing.
func (s *server) treeLogo(dir string, metadata ini, budget *int64) (string, bool) {
	mode := strings.ToLower(metadata["directory/logomode"])
	if mode == "none" || *budget <= 0 {
		return "", false
	}
	load := func(name string) string {
		if !visiblePath(name) || strings.Contains(name, "/") ||
			(!indexRaster(name) && !strings.EqualFold(path.Ext(name), ".svg")) ||
			!publishable(path.Join(dir, "0000-index", name)) {
			return ""
		}
		f, err := safeOpen(s.root, path.Join(dir, "0000-index", name), false)
		if err != nil {
			return ""
		}
		defer f.Close()
		limit := min(*budget, int64(256<<10))
		info, err := f.Stat()
		if err != nil || info.Size() > limit {
			return ""
		}
		raw, err := io.ReadAll(io.LimitReader(f, limit+1))
		*budget -= int64(len(raw))
		if err != nil || int64(len(raw)) > limit {
			return ""
		}
		return imageData(name, raw)
	}
	if name := metadata["directory/logo"]; name != "" {
		if data := load(name); data != "" {
			return data, mode != "logo-text"
		}
	}
	for _, stem := range []string{"logo", "logo-text"} {
		if (mode == "logo" || mode == "logo-text") && mode != stem {
			continue
		}
		for _, suffix := range []string{".svg", ".png"} {
			if data := load(stem + suffix); data != "" {
				return data, stem == "logo"
			}
		}
	}
	return "", false
}

func (s *server) renderIndex(w http.ResponseWriter, dir, lang string, doc *html.Node, items []fs.DirEntry, user account) {
	// Uploaded HTML never shares the application's DOM or origin. Even on
	// direct navigation the response policy forbids scripts and network I/O.
	w.Header().Set("Content-Security-Policy", "sandbox; default-src 'none'; style-src 'unsafe-inline'; img-src data:; frame-ancestors 'self'; base-uri 'none'; form-action 'none'")
	w.Header().Set("Content-Type", "text/html; charset=utf-8")
	label := dirLabel(dir, lang, parse(s.index(dir, "metadata.ini")))
	var previews map[string]bool
	remaining := int64(8 << 20)
	imagesLeft := 128
	image := func(img *html.Node) string {
		if remaining <= 0 || imagesLeft == 0 {
			return ""
		}
		imagesLeft--
		for _, name := range imageNames(img) {
			if strings.HasPrefix(name, "thumbnails/") {
				if previews == nil {
					include := s.selection(dir, items)
					blocked := blockedPreviews(dir, items, include, user)
					previews = map[string]bool{}
					for _, file := range items {
						key := path.Join(dir, file.Name())
						if file.Type().IsRegular() && visiblePath(key) && user.canReadFile(key) && include(file.Name()) {
							for _, stem := range []string{file.Name(), strings.TrimSuffix(file.Name(), path.Ext(file.Name()))} {
								previews[stem] = !blocked[stem]
							}
						}
					}
				}
				if !previews[strings.TrimSuffix(path.Base(name), path.Ext(name))] {
					continue
				}
			}
			f, err := safeOpen(s.root, path.Join(dir, "0000-index", name), false)
			if err != nil {
				continue
			}
			info, err := f.Stat()
			if err != nil || info.Size() > remaining {
				f.Close()
				continue
			}
			raw, err := io.ReadAll(io.LimitReader(f, remaining+1))
			f.Close()
			remaining -= int64(len(raw))
			if err != nil || remaining < 0 {
				return ""
			}
			if data := imageData(name, raw); data != "" {
				return data
			}
		}
		return ""
	}

	// Rebuild static markup with an allowlist. Retain layout and typography,
	// drop active elements, event handlers, remote links, forms and redirects.
	var clean func(*html.Node)
	clean = func(parent *html.Node) {
		for n := parent.FirstChild; n != nil; {
			next := n.NextSibling
			if n.Type == html.ElementNode && n.Namespace == "" && staticElement(n.Data) {
				var attrs []html.Attribute
				heading := false
				for _, a := range n.Attr {
					switch a.Key {
					case "id", "class", "lang", "dir", "style", "title", "alt", "width", "height", "colspan", "rowspan", "scope", "open", "aria-label":
						attrs = append(attrs, a)
						if a.Key == "id" && a.Val == "nadpis" {
							heading = true
						}
					case "href":
						if n.Data == "a" && strings.HasPrefix(a.Val, "#") {
							attrs = append(attrs, a)
						}
					}
				}
				if n.Data == "img" {
					if src := image(n); src != "" {
						attrs = append(attrs, html.Attribute{Key: "src", Val: src})
					} else {
						parent.RemoveChild(n)
						n = next
						continue
					}
				}
				n.Attr = attrs
				clean(n)
				if heading && n.FirstChild == nil {
					// Only ordinary text containers escape inserted metadata.
					// Raw-text and void elements must never receive this child.
					switch n.Data {
					case "div", "span", "p", "h1", "h2", "h3", "h4", "h5", "h6":
						n.AppendChild(&html.Node{Type: html.TextNode, Data: label})
					}
				}
			} else if n.Type != html.TextNode {
				parent.RemoveChild(n)
			}
			n = next
		}
	}
	clean(doc)
	io.WriteString(w, "<!doctype html>")
	for n := range doc.Descendants() {
		if n.Type == html.ElementNode && n.Data == "head" {
			style := &html.Node{Type: html.ElementNode, Data: "style"}
			style.AppendChild(&html.Node{Type: html.TextNode, Data: `
body{font:16px/1.5 system-ui;color:#eaf1f7;background:#1e242a;overflow-wrap:anywhere;margin:1rem}
img{max-width:100%}a[href]{color:#24d3f7}
table{border-collapse:collapse}th,td{border:1px solid #536372;padding:.35rem .6rem}
th{background:#34404b}`})
			n.InsertBefore(style, n.FirstChild)
			break
		}
	}
	html.Render(w, doc)
}

func staticElement(name string) bool {
	switch name {
	case "html", "head", "body", "title", "style", "article", "aside", "header", "main", "footer", "section", "nav",
		"h1", "h2", "h3", "h4", "h5", "h6", "p", "div", "span", "br", "hr", "wbr", "pre", "code", "blockquote", "a", "img",
		"b", "strong", "em", "i", "u", "s", "sub", "sup", "small", "mark", "del", "ins", "time", "abbr", "kbd", "samp", "var",
		"figure", "figcaption", "details", "summary", "dl", "dt", "dd", "ol", "ul", "li", "table", "thead", "tbody", "tfoot",
		"col", "colgroup", "caption", "tr", "td", "th", "center", "address":
		return true
	}
	return false
}
