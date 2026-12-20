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

// Progress goes only to the requesting local GUI. Keep it separate from
// plan fingerprints, network traffic and the final machine-readable result.
type progressEvent struct {
	Phase, Path  string
	Index, Total int
	Offset, Size int64
}

type request struct {
	Progress                                             bool
	report                                               func(progressEvent)
	Root, Folder, Source, Identity, Code, Fingerprint    string
	LinkOnly, WholeSource, Details, Download, DeviceOnly bool
	Exclude                                              []string
}
type pairing struct{ Source, Identity, Name, Token string }
type transfer struct {
	manifest
	Modified int64
	status
}
type skippedItem struct {
	Path, Reason string
	Directory    bool
}
type preview struct {
	Device                                      string `json:",omitempty"`
	Link                                        string `json:",omitempty"`
	Source, Identity, Name, Folder, Fingerprint string
	New, Changed, Same, Skipped, Folders        int
	Bytes                                       int64
	SkippedItems                                []skippedItem `json:",omitempty"`
	ResumedBytes                                int64         `json:",omitempty"`
}

// Only report the entry that stopped traversal. Never inspect a skipped subtree
// or send its name to STORAGE. The optional list is local to the preview.
func (p *preview) skip(name string, d fs.DirEntry, nested, details bool) error {
	p.Skipped++
	if details {
		reason := "protected"
		switch {
		case nested:
			reason = "source"
		case !d.IsDir() && !d.Type().IsRegular():
			reason = "special"
		case len(name) > 2048 || strings.ContainsAny(name, "\\:\x00\r\n"):
			reason = "path"
		case strings.HasSuffix(name, " ") || strings.HasSuffix(name, "."):
			reason = "trailing"
		case strings.HasPrefix(d.Name(), "."):
			reason = "hidden"
		case strings.HasSuffix(name, ".tmp") || strings.HasSuffix(name, ".part"):
			reason = "temporary"
		case strings.Contains("/"+name+"/", "/0000-index/"):
			reason = "index"
		}
		p.SkippedItems = append(p.SkippedItems, skippedItem{name, reason, d.IsDir()})
	}
	if d.IsDir() {
		return fs.SkipDir
	}
	return nil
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
	if q.Progress && !q.LinkOnly && !q.DeviceOnly {
		q.report = func(e progressEvent) {
			line, _ := json.Marshal(e)
			fmt.Fprintf(os.Stderr, "progress %s\n", line)
		}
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
	if (q.Download && q.Code != "") || (q.DeviceOnly && q.LinkOnly) ||
		((q.DeviceOnly || q.LinkOnly) && (q.Download || q.Code != "" || q.Fingerprint != "")) {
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
	if q.DeviceOnly {
		err = post(base+"/api/download/device", auth.Token, nil, 0, &p.Device)
		return p, err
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
	if q.Download {
		return q.download(root, base, auth, p, key)
	}
	var todo []transfer
	var dirs []string
	checked := 0

	details := q.Details && q.Fingerprint == ""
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
				return p.skip(name, d, true, details)
			}
		}
		if d.IsDir() {
			if !validPath(name, true) {
				return p.skip(name, d, false, details)
			}
			if _, e := safeStat(root, name); e != nil {
				return errors.New("read")
			}
			if q.report != nil {
				checked++
				q.report(progressEvent{Phase: "check", Path: name, Index: checked})
			}
			var exists bool
			query := "?directory=1&p=" + url.QueryEscape(name)
			if e := q.retry(func(bool) error {
				return post(base+"/api/plan"+query, auth.Token, nil, 0, &exists)
			}); e != nil {
				return e
			}
			enc.Encode(name)
			enc.Encode(exists)
			if !exists {
				dirs = append(dirs, name)
				p.Folders++
			}
			return nil
		}
		if !d.Type().IsRegular() || !publishable(name) {
			return p.skip(name, d, false, details)
		}
		if q.report != nil {
			checked++
			q.report(progressEvent{Phase: "check", Path: name, Index: checked})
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
		item := transfer{manifest: manifest{name, sum, info.Size()}, Modified: info.ModTime().UnixNano()}
		if e = q.retry(func(bool) error { return item.plan(base, auth.Token) }); e != nil {
			return e
		}
		enc.Encode(item.manifest)
		if item.Current != sum {
			enc.Encode(item.Modified)
		}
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
		if details {
			p.ResumedBytes += item.Offset
		}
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
	for i, name := range dirs {
		if q.report != nil {
			q.report(progressEvent{Phase: "folder", Path: name, Index: i + 1, Total: len(dirs)})
		}
		query := "?directory=1&p=" + url.QueryEscape(name)
		var ok bool
		if e := q.retry(func(repeating bool) error {
			if repeating {
				if err := post(base+"/api/plan"+query, auth.Token, nil, 0, &ok); err != nil || ok {
					return err
				}
			}
			return post(base+"/api/upload"+query, auth.Token, nil, 0, &ok)
		}); e != nil {
			return p, e
		}
		if !ok {
			return p, errors.New("folder")
		}
	}
	for i, item := range todo {
		if err = q.retry(func(repeating bool) error {
			if repeating {
				// A lost reply can mean the server accepted part or all of the file.
				previous := item.Current
				if e := item.plan(base, auth.Token); e != nil {
					return e
				}
				if item.Current == item.Sum {
					return nil
				}
				if item.Current != previous {
					return errors.New("changed")
				}
			}
			return item.send(root, base, auth.Token, i+1, len(todo), q.report)
		}); err != nil {
			return p, err
		}
	}
	return p, nil
}

// Pairing codes and link requests are one-shot operations and never use this path.
func (q *request) retry(work func(bool) error) error {
	for attempt := 0; ; attempt++ {
		err := work(attempt > 0)
		if err == nil {
			if attempt > 0 && q.Details {
				fmt.Fprintln(os.Stderr, "resumed")
			}
			return nil
		}
		switch err.Error() {
		case "network", "response", "http 408", "http 429", "http 502", "http 503", "http 504":
			if attempt == 5 {
				return err
			}
			if q.Details {
				fmt.Fprintln(os.Stderr, "retry")
			}
			time.Sleep(time.Second << attempt)
		default:
			return err
		}
	}
}

func (item *transfer) plan(base, token string) error {
	var state status
	if err := post(base+"/api/plan?"+item.query().Encode(), token, nil, 0, &state); err != nil {
		return err
	}
	if state.Offset < 0 || state.Offset > item.Size {
		return errors.New("offset")
	}
	item.status = state
	return nil
}
func (item transfer) query() url.Values {
	return url.Values{"p": {item.Path}, "sum": {item.Sum}, "size": {strconv.FormatInt(item.Size, 10)}}
}
func (item transfer) send(root *os.Root, base, token string, index, total int, report func(progressEvent)) error {
	f, err := safeOpen(root, item.Path, false)
	if err != nil {
		return errors.New("read")
	}
	defer f.Close()
	params := item.query()
	params.Set("previous", item.Current)
	if item.Modified > 0 {
		params.Set("modified", strconv.FormatInt(item.Modified, 10))
	}
	for off := item.Offset; off <= item.Size; {
		if report != nil {
			report(progressEvent{Phase: "upload", Path: item.Path, Index: index, Total: total, Offset: off, Size: item.Size})
		}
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
