# OpenSWX and pugixml

The Windows build compiles a separate `swx2step.exe` for Part and
Assembly import. The GUI and CLI use the application directory. No
converter is fetched at build time or when opening a model.

- [OpenSWX](https://github.com/schwitters/openswx/tree/ed61bfbbbc2a3451d0a305e2ea9d914aa0d3f66a)
  at `ed61bfbbbc2a3451d0a305e2ea9d914aa0d3f66a`. The unmodified source
  subset includes the CMake files, headers and sources of libopenswx,
  libopenparasolid and libopenswstep, the latter's swx2step tool and
  the MIT licenses. All three upstream license files are identical.
- [pugixml 1.15](https://github.com/zeux/pugixml/tree/v1.15).
  The three files in `pugixml/src` and `pugixml/LICENSE.md` come from
  the v1.15 tag. SHA-256 of the GitHub tag tarball is
  `b39647064d9e28297a34278bfb897092bf33b7c487906ddfc094c9e8868bddcb`.
- ZIMA-CAD supplies the top-level CMake file and the private pugixml
  package configuration. The build reuses the SDK zlib target. The
  Windows package retains both MIT notices in its licenses directory.
  The package dependency scan includes the converter and checks it
  with the runtime search path after extraction.

Keep these inputs together. When updating them, check the CLI status
and report format, conversion of both document kinds, rejection of
an incomplete assembly and the license files.
