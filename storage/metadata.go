package main

import (
	"bytes"
	"io/fs"
	"net/url"
	"path"
	"regexp"
	"strconv"
	"strings"
)

// Use the same logical names as File Manager. The revision is part of the
// download path, never part of a shared Creo model/drawing parameter key.
var cadRevision = regexp.MustCompile("(?i)^(.+)\\.(prt|asm|drw|frm|neu)\\.([0-9]+)$")
var nativeVersion = regexp.MustCompile("(?i)\\.(toolz|prtz|asmz|drwz|frmz|tblz|symz)\\.[0-9]+$")

func fileType(name string) string {
	if match := cadRevision.FindStringSubmatch(name); match != nil {
		return strings.ToLower(match[2])
	}
	lower := strings.ToLower(name)
	if strings.HasSuffix(lower, ".asm_.prt") || strings.HasSuffix(lower, "_asm.prt") {
		return "prt (ASM)"
	}
	if strings.HasSuffix(lower, "._drw.prt") || strings.HasSuffix(lower, "_drw.prt") || strings.HasSuffix(lower, "_dwg.prt") {
		return "prt (DRW)"
	}
	return strings.TrimPrefix(path.Ext(lower), ".")
}

func logicalID(name string) string {
	if m := cadRevision.FindStringSubmatch(name); m != nil {
		return m[1]
	}
	switch strings.ToLower(path.Ext(name)) {
	case ".toolz", ".prtz", ".asmz", ".drwz", ".frmz", ".tblz", ".symz", ".matz":
		return strings.TrimSuffix(name, path.Ext(name))
	}
	return name
}

func previewKeys(name string) []string {
	keys := []string{name}
	if id := logicalID(name); id != name {
		keys = append(keys, id)
	}
	if base := strings.TrimSuffix(name, path.Ext(name)); base != name && base != keys[len(keys)-1] {
		keys = append(keys, base)
	}
	return keys
}

// QSettings uses backslashes as separators. Older files also contain
// percent-escaped separators and UTF-16 code units in INI keys.
var qtUnit = regexp.MustCompile("%U[[:xdigit:]]{4}")

func qtKey(s string) string {
	if strings.Contains(s, "%") {
		s = qtUnit.ReplaceAllStringFunc(s, func(v string) string { n, _ := strconv.ParseUint(v[2:], 16, 16); return string(rune(n)) })
		if decoded, err := url.PathUnescape(s); err == nil {
			s = decoded
		}
	}
	return strings.ToLower(strings.ReplaceAll(s, "\\", "/"))
}

func qtValue(s string) string {
	// Legacy exports sometimes append a NUL and stale bytes to a Qt string.
	// Keep the visible value without exposing the unused buffer.
	plain := strings.Trim(s, "\"")
	if strings.HasPrefix(plain, "@@") {
		return plain[1:]
	}
	if strings.HasPrefix(plain, "@String(") && strings.HasSuffix(plain, ")") {
		value := plain[8 : len(plain)-1]
		var text strings.Builder
		for len(value) > 0 {
			before, rest, ok := strings.Cut(value, "\\")
			text.WriteString(before)
			if !ok || len(rest) == 0 || rest[0] == '0' {
				break
			}
			value = rest[1:]
			switch rest[0] {
			case 'x':
				count := 0
				for count < len(value) && count < 4 && strings.ContainsRune("0123456789ABCDEFabcdef", rune(value[count])) {
					count++
				}
				code, err := strconv.ParseUint(value[:count], 16, 16)
				if err != nil || code == 0 {
					return text.String()
				}
				text.WriteRune(rune(code))
				value = value[count:]
			case 'n':
				text.WriteByte('\n')
			case 't':
				text.WriteByte('\t')
			default:
				text.WriteByte(rest[0])
			}
		}
		return text.String()
	}
	if strings.HasPrefix(s, "\"") {
		if v, err := strconv.Unquote(s); err == nil {
			return v
		}
	}
	return strings.Trim(s, "\"")
}

func localized(m ini, key, lang string, label bool) (string, bool) {
	if v, ok := m[key+"/"+lang]; ok && (!label || v != "") {
		return v, true
	}
	if v, ok := m[key]; ok && !label {
		return v, true
	}
	for _, l := range []string{"cs", "en", "de", "fr", "ru", "pl", "it"} {
		if v := m[key+"/"+l]; v != "" {
			return v, true
		}
	}
	v, ok := m[key]
	return v, ok
}
func disabled(v string) bool {
	return v == "0" || strings.EqualFold(v, "false") || strings.EqualFold(v, "no")
}

type sheetSource struct {
	dir      string
	data     ini
	blocked  map[string]bool
	pictures map[string]bool
}

// Resolve relative includes on demand. A bad or cyclic chain falls back to
// this directory alone. Never resolve a workstation path or cross a paired root.
func (s *server) sheetSources(local *sheetSource, key string, u account, cache map[string]*sheetSource) []*sheetSource {
	out := []*sheetSource{local}
	seen := map[string]bool{local.dir: true}
	active := map[string]bool{}
	root := strings.SplitN(local.dir, "/", 2)[0]
	var visit func(*sheetSource) bool
	visit = func(cur *sheetSource) bool {
		active[cur.dir] = true
		defer delete(active, cur.dir)
		for _, link := range strings.Split(cur.data["directory/"+key], ",") {
			link = strings.ReplaceAll(strings.Trim(strings.TrimSpace(link), "\""), "\\", "/")
			if link == "" {
				continue
			}
			dest := path.Join(cur.dir, link)
			if path.IsAbs(link) || strings.Contains(link, ":") || !visiblePath(dest) ||
				(dest != root && !strings.HasPrefix(dest, root+"/")) || active[dest] || !u.canReadIndex(dest) {
				return false
			}
			if seen[dest] {
				continue
			}
			if len(cache) >= 64 && cache[dest] == nil {
				return false
			}
			seen[dest] = true
			next := cache[dest]
			if next == nil {
				dir, err := safeOpen(s.root, dest, true)
				if err != nil {
					return false
				}
				items, err := dir.ReadDir(-1)
				dir.Close()
				if err != nil {
					return false
				}
				next = &sheetSource{dir: dest, data: parse(s.index(dest, "metadata.ini")), blocked: blockedPreviews(dest, items, s.publication(dest, items), u)}
				cache[dest] = next
			}
			out = append(out, next)
			if !visit(next) {
				return false
			}
		}
		return true
	}
	if !visit(local) {
		return out[:1]
	}
	return out
}

type folderSheet struct {
	params, thumbs []*sheetSource
	ids, labels    []string
	hideFolders    bool
}

func (s *server) folderSheet(dir, lang string, u account, blocked map[string]bool) folderSheet {
	var sheet folderSheet
	if !u.canReadIndex(dir) {
		return sheet
	}
	raw := s.index(dir, "metadata.ini")
	// Thumbnail requests need neither parameter columns nor the Parts table.
	if lang == "" && !bytes.Contains(bytes.ToLower(raw), []byte("thumbnail")) {
		return sheet
	}
	m := parse(raw)
	local := &sheetSource{dir: dir, data: m, blocked: blocked}
	cache := map[string]*sheetSource{dir: local}
	sheet.hideFolders = disabled(m["directory/subdirectoriesasparts"])
	sheet.thumbs = s.sheetSources(local, "includethumbnails", u, cache)
	if lang == "" {
		return sheet
	}
	sheet.params = s.sheetSources(local, "includeparameters", u, cache)
	seen := map[string]bool{}
	for _, src := range sheet.params {
		for _, v := range strings.Split(src.data["directory/parameters"], ",") {
			v = strings.Trim(strings.TrimSpace(v), "\"")
			k := strings.ToLower(v)
			if v == "" || len(k) > 128 || strings.ContainsAny(k, "/\\") || seen[k] || len(sheet.ids) >= 128 {
				continue
			}
			seen[k] = true
			label := v
			for _, from := range sheet.params {
				if t, _ := localized(from.data, "parameters/"+k+"/label", lang, true); t != "" {
					label = t
					break
				}
			}
			sheet.ids = append(sheet.ids, k)
			sheet.labels = append(sheet.labels, label)
		}
	}
	return sheet
}
func (s folderSheet) values(name, lang string) []string {
	if len(s.ids) == 0 {
		return nil
	}
	id := strings.ToLower(logicalID(name))
	if s.params[0].blocked[id] {
		return nil
	}
	values := make([]string, len(s.ids))
	for i, k := range s.ids {
		for n, src := range s.params {
			if src.blocked[id] {
				continue
			}
			v, ok := localized(src.data, "parts/"+id+"/"+k, lang, false)
			if !ok && n > 0 {
				base := strings.ToLower(strings.TrimSuffix(name, path.Ext(name)))
				if !src.blocked[base] {
					v, ok = localized(src.data, "parts/"+base+"/"+k, lang, false)
				}
			}
			if ok {
				values[i] = v
				break
			}
		}
	}
	return values
}

func (s folderSheet) thumbnails(dir string, blocked map[string]bool) []*sheetSource {
	if len(s.thumbs) > 0 {
		return s.thumbs
	}
	return []*sheetSource{{dir: dir, blocked: blocked}}
}

// Build one directory index per listing. Direct requests revalidate the
// chosen file through safeOpen so a stale listing cannot authorize reads.
func (s *server) thumbnailPath(name string, allowStem bool, sources []*sheetSource, listing bool) string {
	local := sources[0]
	for _, src := range sources {
		dir := path.Join(src.dir, "0000-index", "thumbnails")
		if listing && src.pictures == nil {
			src.pictures = map[string]bool{}
			if f, err := safeOpen(s.root, dir, true); err == nil {
				items, err := f.ReadDir(-1)
				f.Close()
				if err == nil {
					for _, it := range items {
						if it.Type().IsRegular() && indexRaster(it.Name()) {
							src.pictures[it.Name()] = true
						}
					}
				}
			}
		}
		candidate := func(file string) string {
			stem := strings.ToLower(strings.TrimSuffix(file, path.Ext(file)))
			if local.blocked[stem] || src.blocked[stem] || !visiblePath(file) || strings.Contains(file, "/") || !indexRaster(file) {
				return ""
			}
			if listing {
				if !src.pictures[file] {
					return ""
				}
			} else if info, err := safeStat(s.root, path.Join(dir, file)); err != nil || !info.Mode().IsRegular() {
				return ""
			}
			return path.Join(dir, file)
		}
		keys := []string{name}
		if allowStem {
			keys = previewKeys(name)
		}
		id := strings.ToLower(logicalID(name))
		if src != local && (local.blocked[id] || src.blocked[id]) {
			continue
		}
		configuredKeys := []string{strings.ToLower(name), id}
		if strings.EqualFold(path.Ext(name), ".drwz") && !local.blocked[id] && !src.blocked[id] {
			configuredKeys = append([]string{id + ".prtz"}, configuredKeys...)
		}
		for _, key := range configuredKeys {
			if local.blocked[key] || src.blocked[key] {
				continue
			}
			configured := strings.ReplaceAll(src.data["files/"+key+"/thumbnail"], "\\", "/")
			if base, ok := strings.CutPrefix(configured, "0000-index/thumbnails/"); ok {
				if p := candidate(base); p != "" {
					return p
				}
			}
		}
		for _, key := range keys {
			for _, ext := range []string{".png", ".jpg", ".jpeg", ".webp", ".gif"} {
				if p := candidate(key + ext); p != "" {
					return p
				}
			}
		}
		if src == local && indexRaster(name) && !local.blocked[strings.ToLower(name)] {
			return path.Join(src.dir, name)
		}
	}
	return ""
}

// Group IDs match external_cad_files.hpp and FileManagerTab::apply_file_filters.
// Empty groups have their own desktop toggle, independent of External/Enabled.
var extensionGroups = func() map[string]string {
	out := map[string]string{}
	for group, list := range map[string]string{
		"":     "toolz prtz asmz drwz dxf pdf matz frmz tblz symz",
		"creo": "drw frm neu", "nx": "prt", "sw": "sldprt sldasm slddrw", "inventor": "ipt iam idw ipn",
		"dwg": "dwg dwf dwfx dwt dws", "catia": "catpart catproduct catdrawing cgr", "edge": "par psm asm dft pwd",
		"freecad": "fcstd", "parasolid": "x_t x_b xmt_txt xmt_bin", "mitcad": "mitcad", "gltf": "glb blend",
		"solidcraft": "sc scprt scasm scdwg scdwgt solidcraft", "cad": "dgn sat sab jt brep obj 3mf ply 3dm f3d f3z ifc",
		"step": "step stp", "iges": "iges igs", "stl": "stl", "images": "png jpg jpeg bmp gif webp tif tiff svg ico avif heic",
		"documents": "txt csv tsv rtf md doc docx docm xls xlsx xlsm ppt pptx odt ods odp html htm xml ps",
		"archives":  "zip 7z rar tar gz bz2 xz tgz zst",
	} {
		for _, ext := range strings.Fields(list) {
			out[ext] = group
		}
	}
	return out
}()

// filters.ini is the desktop policy. Existing files.ini publication limits
// are independent and cannot be widened by editing the display options.
func desktopFilter(m ini, items []fs.DirEntry) func(string) bool {
	hide := m["filters/hide"]
	excluded := map[string]bool{}
	for _, v := range strings.Split(m["external/excluded"], ",") {
		excluded[strings.ToLower(strings.TrimSpace(v))] = true
	}
	if excluded["cad"] && !strings.EqualFold(m["external/cadgroups"], "true") {
		for _, g := range strings.Fields("creo nx sw inventor dwg catia edge freecad parasolid mitcad gltf solidcraft") {
			excluded[g] = true
		}
	}
	latest := map[string]string{}
	winner := map[string]string{}
	for _, item := range items {
		if !item.Type().IsRegular() {
			continue
		}
		if match := cadRevision.FindStringSubmatch(item.Name()); match != nil {
			key := strings.ToLower(match[1] + "." + match[2])
			digits := strings.TrimLeft(match[3], "0")
			prev := latest[key]
			if winner[key] == "" || len(digits) > len(prev) || len(digits) == len(prev) && (digits > prev || digits == prev && item.Name() < winner[key]) {
				latest[key] = digits
				winner[key] = item.Name()
			}
		}
	}
	return func(name string) bool {
		if hide != "" && fileMatch(name, hide) {
			return false
		}
		ext := strings.TrimPrefix(strings.ToLower(path.Ext(name)), ".")
		group, known := extensionGroups[ext]
		if !known {
			group = "other"
		}
		if match := cadRevision.FindStringSubmatch(name); match != nil {
			group = "creo"
			if strings.EqualFold(match[2], "neu") {
				group = "neu"
			}
			key := strings.ToLower(match[1] + "." + match[2])
			if winner[key] != "" && winner[key] != name {
				// A newer upload can be proposed before it appears in the listing.
				digits := strings.TrimLeft(match[3], "0")
				prev := latest[key]
				if len(digits) < len(prev) || len(digits) == len(prev) && digits <= prev {
					return false
				}
			}
		}
		if group != "" && (disabled(m["external/enabled"]) || excluded[group]) {
			return false
		}
		if len(m) > 0 && nativeVersion.MatchString(name) {
			return false
		}
		return true
	}
}
