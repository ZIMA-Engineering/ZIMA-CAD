package main

import (
	"bytes"
	"compress/zlib"
	"encoding/binary"
	"hash/crc32"
	"image/png"
	"io"
	"os"
	"path/filepath"
)

const maxPreviewBytes = 384 << 10

// Qt writes either a tEXt or zTXt chunk when CAD saves a lab thumbnail. Read it
// only from a real PNG chunk and require the exact document digest.
func previewMatches(image []byte, digest string) bool {
	if len(digest) != 64 || len(image) > maxPreviewBytes || !bytes.HasPrefix(image, []byte("\x89PNG\r\n\x1a\n")) {
		return false
	}
	b := image[8:]
	found := false
	for len(b) >= 12 {
		n := binary.BigEndian.Uint32(b)
		if n > uint32(len(b)-12) {
			return false
		}
		kind := string(b[4:8])
		if kind == "IEND" {
			return found
		}
		const key = "ZimaDocumentSHA256\x00"
		if (kind == "tEXt" || kind == "zTXt") && bytes.HasPrefix(b[8:8+n], []byte(key)) {
			if found || crc32.ChecksumIEEE(b[4:8+n]) != binary.BigEndian.Uint32(b[8+n:]) {
				return false
			}
			text := b[8+len(key) : 8+n]
			if kind == "zTXt" {
				if len(text) < 2 || text[0] != 0 {
					return false
				}
				z, err := zlib.NewReader(bytes.NewReader(text[1:]))
				if err != nil {
					return false
				}
				text, err = io.ReadAll(io.LimitReader(z, 65))
				z.Close()
				if err != nil {
					return false
				}
			}
			if string(text) != digest {
				return false
			}
			found = true
		}
		b = b[12+n:]
	}
	return false
}

// Only the re-encoded image reaches another profile. Discard text metadata,
// ancillary chunks and any trailing data from the workstation.
func (s *Server) attachPreview(v *Version, image []byte) error {
	if !previewMatches(image, v.Hash) {
		return fail("invalid", v.Path)
	}
	config, err := png.DecodeConfig(bytes.NewReader(image))
	if err != nil || config.Width > 640 || config.Height > 480 {
		return fail("invalid", v.Path)
	}
	decoded, err := png.Decode(bytes.NewReader(image))
	if err != nil {
		return fail("invalid", v.Path)
	}
	var out bytes.Buffer
	if err = png.Encode(&out, decoded); err != nil || out.Len() > maxPreviewBytes {
		return fail("invalid", v.Path)
	}
	hash := sha(out.Bytes())
	if v.PreviewHash != "" && v.PreviewHash != hash {
		return fail("conflict", v.Path)
	}
	if err = atomic(filepath.Join(s.home, "objects", hash), out.Bytes()); err != nil {
		return err
	}
	v.PreviewHash = hash
	return nil
}

func (s *Server) readPreview(p *Project, user string, refs map[string]int) (Result, error) {
	if len(refs) != 1 {
		return Result{}, fail("selection")
	}
	for path, n := range refs {
		v := p.at(path, n)
		if !visible(user, v) || v.PreviewHash == "" {
			return Result{}, fail("selection")
		}
		b, err := os.ReadFile(filepath.Join(s.home, "objects", v.PreviewHash))
		if err != nil || sha(b) != v.PreviewHash {
			return Result{}, fail("storage")
		}
		return Result{Data: map[string][]byte{path: b}}, nil
	}
	return Result{}, fail("selection")
}
