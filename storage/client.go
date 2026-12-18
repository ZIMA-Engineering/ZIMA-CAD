package main

import (
	"bytes"
	"crypto/sha256"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"io/fs"
	"net"
	"net/http"
	"net/url"
	"os"
	"path/filepath"
	"strconv"
	"strings"
	"time"

	"github.com/zalando/go-keyring"
)

const service = "ZIMA-CAD STORAGE"

type request struct {
	Root, Folder, Source, Identity, Code, Fingerprint string
	LinkOnly, WholeSource                             bool
	Exclude                                           []string
}
type pairing struct{ Source, Identity, Name, Token string }
type transfer struct {
	manifest
	status
}
type preview struct {
	Link                                        string `json:",omitempty"`
	Source, Identity, Name, Folder, Fingerprint string
	New, Changed, Same, Skipped, Folders        int
	Bytes                                       int64
}

var transport = &http.Client{Timeout: 10 * time.Minute, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}

func post(endpoint, token string, body io.Reader, n int64, v any) error {
	req, err := http.NewRequest("POST", endpoint, body)
	if err != nil {
		return errors.New("request")
	}
	req.ContentLength = n
	if n == 0 {
		req.Body = http.NoBody
	}
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
	}
	resp, err := transport.Do(req)
	if err != nil {
		return errors.New("network")
	}
	defer resp.Body.Close()
	if resp.StatusCode == 403 {
		return errors.New("pair")
	}
	if resp.StatusCode != 200 {
		return fmt.Errorf("http %d", resp.StatusCode)
	}
	if json.NewDecoder(io.LimitReader(resp.Body, 65536)).Decode(v) != nil {
		return errors.New("response")
	}
	return nil
}
func client(args []string) error {
	var q request
	if len(args) != 0 || json.NewDecoder(io.LimitReader(os.Stdin, 65536)).Decode(&q) != nil {
		return errors.New("input")
	}
	result, err := run(q)
	if err != nil {
		return err
	}
	return json.NewEncoder(os.Stdout).Encode(result)
}
func run(q request) (preview, error) {
	var p preview
	base := strings.TrimRight(os.Getenv("ZIMA_STORAGE_URL"), "/")
	if base == "" {
		base = "https://storage.zima-engineering.cz"
	}
	u, err := url.Parse(base)
	if err != nil || u.Host == "" || u.User != nil || u.RawQuery != "" || u.Fragment != "" || u.Path != "" ||
		(u.Scheme != "https" && !(u.Scheme == "http" && net.ParseIP(u.Hostname()).IsLoopback())) {
		return p, errors.New("url")
	}
	if q.Source == "" || q.Identity == "" || !filepath.IsAbs(q.Root) || !filepath.IsAbs(q.Folder) {
		return p, errors.New("input")
	}
	rel, err := filepath.Rel(q.Root, q.Folder)
	folder := filepath.ToSlash(rel)
	// A folder request must never silently expand to the entire source.
	if err != nil || (q.WholeSource && folder != ".") || (!q.WholeSource && !visiblePath(folder)) {
		return p, errors.New("folder")
	}
	root, err := os.OpenRoot(q.Root)
	if err != nil {
		return p, errors.New("folder")
	}
	defer root.Close()
	fi, e := safeStat(root, folder)
	if e != nil || (!fi.IsDir() && !q.LinkOnly) {
		return p, errors.New("folder")
	}
	for _, skip := range q.Exclude {
		if strings.EqualFold(folder, skip) || strings.HasPrefix(strings.ToLower(folder), strings.ToLower(skip)+"/") {
			return p, errors.New("folder")
		}
	}
	key := digest(base + "\n" + q.Source + "\n" + q.Identity)
	var auth pairing
	if q.LinkOnly && (q.Code != "" || q.Fingerprint != "") {
		return p, errors.New("input")
	}
	if q.Code != "" {
		host, _ := os.Hostname()
		data, _ := json.Marshal(map[string]string{"Code": q.Code, "Label": host})
		if err = post(base+"/api/pair", "", bytes.NewReader(data), int64(len(data)), &auth); err != nil {
			return p, err
		}
		if auth.Source == "" || auth.Token == "" {
			return p, errors.New("pair")
		}
		encoded, _ := json.Marshal(auth)
		if keyring.Set(service, key, string(encoded)) != nil {
			return p, errors.New("credentials")
		}
	} else {
		data, e := keyring.Get(service, key)
		if errors.Is(e, keyring.ErrNotFound) {
			return p, errors.New("pair")
		}
		if e != nil || json.Unmarshal([]byte(data), &auth) != nil || auth.Token == "" {
			return p, errors.New("credentials")
		}
	}
	if q.LinkOnly {
		data, _ := json.Marshal(linkTarget{Path: folder, Dir: fi.IsDir()})
		var token string
		if err = post(base+"/api/link", auth.Token, bytes.NewReader(data), int64(len(data)), &token); err != nil {
			return p, err
		}
		if token == "" || strings.ContainsAny(token, " /?#&\r\n") {
			return p, errors.New("response")
		}
		return preview{Link: base + "/#item=" + token}, nil
	}
	p = preview{Name: auth.Name, Source: auth.Source, Identity: auth.Identity, Folder: folder}
	var todo []transfer
	var dirs []string
	fingerprint := sha256.New()
	enc := json.NewEncoder(fingerprint)
	enc.Encode(p)
	enc.Encode(key)
	err = fs.WalkDir(root.FS(), folder, func(name string, d fs.DirEntry, walkErr error) error {
		if walkErr != nil {
			return errors.New("read")
		}
		if name == "." {
			// Pairing has already created the destination. Walk its children
			// without publishing a redundant source directory.
			return nil
		}
		for _, skip := range q.Exclude {
			if strings.EqualFold(name, skip) || strings.HasPrefix(strings.ToLower(name), strings.ToLower(skip)+"/") {
				p.Skipped++
				if d.IsDir() {
					return fs.SkipDir
				}
				return nil
			}
		}
		if d.IsDir() {
			if !visiblePath(name) && !strings.HasSuffix("/"+name, "/0000-index") && !strings.HasSuffix("/"+name, "/0000-index/thumbnails") {
				p.Skipped++
				return fs.SkipDir
			}
			if _, e := safeStat(root, name); e != nil {
				return errors.New("read")
			}
			if visiblePath(name) {
				var exists bool
				query := "?directory=1&p=" + url.QueryEscape(name)
				if e := post(base+"/api/plan"+query, auth.Token, nil, 0, &exists); e != nil {
					return e
				}
				enc.Encode(name)
				enc.Encode(exists)
				if !exists {
					dirs = append(dirs, query)
					p.Folders++
				}
			}
			return nil
		}
		if !d.Type().IsRegular() || !publishable(name) {
			p.Skipped++
			return nil
		}
		f, e := safeOpen(root, name, false)
		if e != nil {
			return errors.New("read")
		}
		info, e := f.Stat()
		if e != nil {
			f.Close()
			return errors.New("read")
		}
		sum, e := checksum(f)
		f.Close()
		if e != nil {
			return errors.New("read")
		}
		item := transfer{manifest: manifest{name, sum, info.Size()}}
		if e = post(base+"/api/plan?"+item.query().Encode(), auth.Token, nil, 0, &item.status); e != nil {
			return e
		}
		enc.Encode(item.manifest)
		enc.Encode(item.Current)
		if item.Current == sum {
			p.Same++
			return nil
		}
		if item.Current == "" {
			p.New++
		} else {
			p.Changed++
		}
		p.Bytes += item.Size
		todo = append(todo, item)
		return nil
	})
	if err != nil {
		return p, err
	}
	p.Fingerprint = hex.EncodeToString(fingerprint.Sum(nil))
	if q.Fingerprint == "" {
		return p, nil
	}
	if q.Fingerprint != p.Fingerprint {
		return p, errors.New("changed")
	}
	for _, query := range dirs {
		var ok bool
		if e := post(base+"/api/upload"+query, auth.Token, nil, 0, &ok); e != nil {
			return p, e
		}
		if !ok {
			return p, errors.New("folder")
		}
	}
	for _, item := range todo {
		if err = item.send(root, base, auth.Token); err != nil {
			return p, err
		}
	}
	return p, nil
}
func (item transfer) query() url.Values {
	return url.Values{"p": {item.Path}, "sum": {item.Sum}, "size": {strconv.FormatInt(item.Size, 10)}}
}
func (item transfer) send(root *os.Root, base, token string) error {
	f, err := safeOpen(root, item.Path, false)
	if err != nil {
		return errors.New("read")
	}
	defer f.Close()
	params := item.query()
	params.Set("previous", item.Current)
	for off := item.Offset; off <= item.Size; {
		n := min(int64(8<<20), item.Size-off)
		params.Set("offset", strconv.FormatInt(off, 10))
		var ok bool
		if err = post(base+"/api/upload?"+params.Encode(), token, io.NewSectionReader(f, off, n), n, &ok); err != nil {
			return err
		}
		if !ok {
			return errors.New("upload")
		}
		off += n
		if off == item.Size {
			return nil
		}
	}
	return errors.New("offset")
}
