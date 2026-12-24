package main

import (
	"bytes"
	"compress/zlib"
	"encoding/binary"
	"hash/crc32"
	"image"
	"image/png"
	"os"
	"path/filepath"
	"testing"
)

func testPNG(t *testing.T, document []byte, compressed bool) []byte {
	t.Helper()
	var output, chunk bytes.Buffer
	if err := png.Encode(&output, image.NewRGBA(image.Rect(0, 0, 120, 72))); err != nil {
		t.Fatal(err)
	}
	if compressed {
		chunk.WriteString("zTXtZimaDocumentSHA256\x00\x00")
		z := zlib.NewWriter(&chunk)
		if _, err := z.Write([]byte(sha(document))); err != nil {
			t.Fatal(err)
		}
		if err := z.Close(); err != nil {
			t.Fatal(err)
		}
	} else {
		chunk.WriteString("tEXtZimaDocumentSHA256\x00" + sha(document))
	}
	// Place the Qt-style provenance chunk after the PNG header.
	b := output.Bytes()
	data := binary.BigEndian.AppendUint32(bytes.Clone(b[:33]), uint32(chunk.Len()-4))
	data = append(data, chunk.Bytes()...)
	data = binary.BigEndian.AppendUint32(data, crc32.ChecksumIEEE(chunk.Bytes()))
	return append(data, b[33:]...)
}

func TestSnapshotThumbnail(t *testing.T) {
	s, err := openStore(t.TempDir())
	if err != nil {
		t.Fatal(err)
	}
	w := worktree{home: t.TempDir()}
	run := func(user string, q Request, want string) Result {
		t.Helper()
		q.Project = "ZE0026"
		q.ID = token()[:32]
		x, e := w.call(user, q, s.execute)
		if e != nil {
			x = report(e)
		}
		if x.Error != want {
			t.Fatalf("%s expected %q got %q", q.Op, want, x.Error)
		}
		return x
	}
	const a = "02-CAD/ZE0026-0102-0301.prtz"
	doc := []byte("spacer")
	thumb := testPNG(t, doc, true)
	raw := testPNG(t, doc, false)
	if !previewMatches(thumb, sha(doc)) || !previewMatches(raw, sha(doc)) ||
		previewMatches(thumb[:len(thumb)-1], sha(doc)) || previewMatches(raw, sha(nil)) {
		t.Fatal("Invalid thumbnail provenance check")
	}
	run("eva", Request{Op: "setup", Setup: project()}, "")
	local := run("jan1", Request{Op: "state"}, "")
	pngPath := filepath.Join(local.Root, "02-CAD", "0000-index", "thumbnails", filepath.Base(a)+".png")
	if err := os.MkdirAll(filepath.Dir(pngPath), 0700); err != nil {
		t.Fatal(err)
	}
	source := filepath.Join(local.Root, a)
	if os.WriteFile(source, doc, 0600) != nil || os.WriteFile(pngPath, thumb, 0600) != nil {
		t.Fatal("Missing preview fixture")
	}
	run("jan1", Request{Op: "submit", Items: []Input{{Path: a}}, Message: "Spacer"}, "")
	read := Request{Op: "thumbnail", Refs: map[string]int{a: 1}}
	run("iva", read, "selection")
	run("jan2", read, "selection")
	b := run("eva", read, "").Data[a]
	if bytes.Contains(b, []byte("ZimaDocumentSHA256")) {
		t.Fatal("Leaked workstation metadata")
	}
	if _, err := png.Decode(bytes.NewReader(b)); err != nil {
		t.Fatal(err)
	}
	run("eva", Request{Op: "approve", Refs: read.Refs, Expected: map[string]int{a: 0}}, "")
	run("iva", read, "")
	run("jan1", Request{Op: "sync", Refs: read.Refs}, "")
	updated := []byte("thicker")
	if os.WriteFile(source, updated, 0600) != nil {
		t.Fatal("Missing edited fixture")
	}
	run("jan1", Request{Op: "submit", Items: []Input{{Path: a, Base: 1}}, Message: "Change"}, "")
	read.Refs = map[string]int{a: 2}
	run("eva", read, "selection")
	attach := Request{Op: "attach", Items: []Input{{Path: a, Base: 2, Thumbnail: thumb}}}
	run("jan1", attach, "denied")
	run("eva", attach, "invalid")
	attach.Items[0].Thumbnail = testPNG(t, updated, true)
	run("eva", attach, "")
	run("eva", read, "")
	run("iva", read, "selection")
	p := s.state.Projects["ZE0026"]
	if p.Main[a] != 1 || p.at(a, 2).Hash != sha(updated) || len(p.Files[a]) != 2 {
		t.Fatal("Preview changed revision history")
	}
}
