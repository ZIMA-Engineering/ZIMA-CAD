package main

import (
	"archive/zip"
	"bytes"
	"encoding/json"
	"net/url"
	"strings"
	"testing"
)

type desktopListing struct {
	Items                   []entry
	Columns                 []string
	HideFolders, Descending bool
	Settings                *overviewSettings
}

func folderView(t *testing.T, b browser, p, lang string) desktopListing {
	t.Helper()
	var view desktopListing
	if err := json.Unmarshal(b.do("/api/list?p="+p+"&lang="+lang, nil, 200), &view); err != nil {
		t.Fatal(err)
	}
	return view
}
func TestDesktopMetadata(t *testing.T) {
	s, admin := fixture(t)
	admin.admin(map[string]any{"Op": "pair", "Name": "Workshop", "Identity": "Publisher"})
	var src string
	for id := range s.db.Sources {
		src = id
	}
	b, id := admin.customer("Viewer")
	dir := src + "/assembly"
	put := func(name, content string) { write(t, s.root.Name(), dir+"/"+name, content) }
	put("0000-index/metadata.ini", "[Directory]\nVersion=2\nKind=project\nSubdirectoriesAsParts=false\nSortOrder=descending\nOverviewContent=both\nParameters=name, qty, note, name\n[Project]\nTitle\\cs=Soukolí\nNumber=42\nCustomer=XYZ\n[Parameters]\nname\\Label\\cs=Název\nname\\Label\\en=Name\n[Parts]\ngear\\name\\cs=Kolo\ngear\\name\\en=Gear\ngear%5Cqty=3\ngear\\note=@String(ABC\\0\\xf)\n")
	put("0000-index/filters.ini", "[Filters]\nHide=*.CrC, *.log, scratch*\nShowVersions=false\n[SortKeys]\nsub=A\n[External]\nExcluded=images, nx\nCadGroups=true")
	const png = "\x89PNG\r\n\x1a\n"
	put("0000-index/thumbnails/gear.png", png)
	put("0000-index/01_cs.png", png)
	for _, name := range []string{"gear.asm.9", "gear.asm.307", "gear.drw.55", "gear.crc", "gear.log", "gear.prt", "x.jpg", "a.prtz.3", "sub/data.log", "Scratch01/hidden.pdf"} {
		put(name, "content")
	}
	admin.grant(id, dir, 2)
	listing := folderView(t, b, dir, "cs")
	if !listing.HideFolders || !listing.Descending || strings.Join(listing.Columns, ",") != "Název,qty,note" || len(listing.Items) != 3 || listing.Items[2].SortKey != "A" {
		t.Fatal(listing)
	}
	if p := listing.Settings; p == nil || p.Content != "both" || p.Title != "Soukolí" || p.Number != "42" || p.Customer != "XYZ" || p.Preview == "" {
		t.Fatal(p)
	}
	for _, item := range listing.Items[:2] {
		if (item.Type != "asm" && item.Type != "drw") || item.Thumb != item.Path || strings.Join(item.Values, ",") != "Kolo,3,ABC" {
			t.Fatal(item)
		}
		b.do("/thumb?p="+item.Path, nil, 200)
	}
	en := folderView(t, b, dir, "en")
	if en.Columns[0] != "Name" || en.Items[0].Values[0] != "Gear" {
		t.Fatal(en)
	}
	for _, name := range []string{"gear.asm.9", "gear.crc", "gear.prt", "a.prtz.3", "x.jpg"} {
		b.do("/file?p="+dir+"/"+name, nil, 404)
		b.do("/thumb?p="+dir+"/"+name, nil, 404)
		b.do("/zip", url.Values{"p": {dir + "/" + name}}, 404)
	}
	raw := b.do("/zip", url.Values{"p": {dir}}, 200)
	z, err := zip.NewReader(bytes.NewReader(raw), int64(len(raw)))
	if err != nil || len(z.File) != 3 {
		t.Fatal("filtered archive", err)
	}
	for _, item := range z.File {
		if strings.Contains(item.Name, "Scratch01/") {
			t.Fatal("hidden directory exported", item.Name)
		}
	}
	admin.fileGrant(id, dir+"/gear.drw.55", 0)
	restricted := folderView(t, b, dir, "cs")
	if len(restricted.Columns) > 0 || restricted.Settings != nil || restricted.Items[0].Thumb != "" {
		t.Fatal(restricted)
	}
	b.do("/thumb?p="+dir+"/gear.asm.307", nil, 404)
	admin.fileGrant(id, dir+"/gear.drw.55", -1)
	put("0000-index/files.ini", "[Files]\nInclude=*.asm.*\n")
	b.do("/thumb?p="+dir+"/gear.asm.307", nil, 404)
	if row := folderView(t, b, dir, "en").Items[0]; row.Thumb != "" || len(row.Values) != 0 {
		t.Fatal("publication exclusion leaked", row)
	}
}
func TestDesktopIncludes(t *testing.T) {
	s, admin := fixture(t)
	admin.admin(map[string]any{"Op": "pair", "Name": "Workshop", "Identity": "Publisher"})
	var src string
	for id := range s.db.Sources {
		src = id
	}
	b, id := admin.customer("Viewer")
	dir := src + "/library"
	put := func(name, content string) { write(t, s.root.Name(), dir+"/"+name, content) }
	base := "[Directory]\nVersion=3\nParameters=material,qty\n[Parts]\nwheel\\material=Steel\nwheel\\qty=5\n[Files]\nwheel\\Thumbnail=0000-index/thumbnails/custom.png\n"
	put("0000-index/metadata.ini", base)
	put("0000-index/thumbnails/custom.png", "\x89PNG\r\n\x1a\n")
	put("child/wheel.prtz", "file")
	child := dir + "/child"
	set := func(from string) {
		put("child/0000-index/metadata.ini", "[Directory]\nParameters=qty\nIncludeParameters="+from+"\nIncludeThumbnails="+from+"\nAutoIndex=false\n[Parts]\nwheel\\qty=8\n")
	}
	set("../")
	admin.grant(id, child, 2)
	noParent := func() {
		t.Helper()
		listing := folderView(t, b, child, "cs")
		if strings.Join(listing.Columns, ",") != "qty" || listing.Items[0].Thumb != "" || listing.Settings.Content != "none" {
			t.Fatal(listing)
		}
		b.do("/thumb?p="+child+"/wheel.prtz", nil, 404)
	}
	noParent()
	admin.grant(id, dir, 2)
	listing := folderView(t, b, child, "cs")
	if strings.Join(listing.Columns, ",") != "qty,material" || strings.Join(listing.Items[0].Values, ",") != "8,Steel" || listing.Items[0].Thumb == "" {
		t.Fatal(listing)
	}
	b.do("/thumb?p="+child+"/wheel.prtz", nil, 200)
	put("0000-index/metadata.ini", base+"\n[Directory]\nIncludeParameters=child\nIncludeThumbnails=child")
	noParent()
	for _, bad := range []string{"../../..", "/outside", "../0000-index", "C:/data", "."} {
		set(bad)
		noParent()
	}
}

func TestDesktopGroups(t *testing.T) {
	for _, tc := range []struct {
		policy, name string
		want         bool
	}{
		{"Enabled=false", "report.pdf", true}, {"Enabled=false", "folder.csv", false},
		{"Excluded=cad", "part.ipt", false}, {"Excluded=cad\nCadGroups=true", "part.ipt", true},
		{"Excluded=creo", "main.asm.12", false}, {"Excluded=nx", "main.prt.9", true},
		{"Excluded=neu", "part.neu.7", false}, {"Excluded=images", "test.PNG", false},
	} {
		if desktopFilter(parse([]byte("[External]\n"+tc.policy)), nil)(tc.name) != tc.want {
			t.Fatal(tc)
		}
	}
}
