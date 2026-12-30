# Windows runtime and release packaging

The product-level portable distribution layout and settings contract are
defined in [`PORTABLE_RELEASE.md`](PORTABLE_RELEASE.md). The preferred release
is a self-contained archive carrying the launchers, available platform runtimes
and shared portable data. Platforms may publish independently; published archives
remain immutable.

The active application is now the C++ `zima-cad-cpp` target. A supported C++
Windows candidate pipeline is implemented in `tools/distribution/`; see
[NATIVE_DISTRIBUTION.md](NATIVE_DISTRIBUTION.md) for commands, configuration
ownership and the distinction between a candidate and a signed official release.

Do not publish a Windows build by adapting or bypassing the former Python
packaging scripts. The repository-owned build and validation pipeline must verify at least:

- the exact committed Git source used for the build;
- the C++ executable and all Qt/OCCT runtime DLL dependencies;
- archive path safety, collisions, CRC and SHA-256;
- extraction and GUI startup from a normal Windows user directory;
- a deterministic Part calculation smoke test.

Committed-source export streams `git archive` directly through the existing safe
TAR-member extraction checks instead of storing another complete temporary TAR.
This avoids an extra full-source disk copy. Export still reads Git objects only,
preserves file contents/modes and recorded submodules, rejects unsupported entries
and terminates the producer if extraction fails. It does not relax archive or
source acceptance gates.

Reusing a release build verifies the existing staged source against its recorded
commit, then releases that temporary verification tree before exporting the new
commit. Only one complete temporary source export occupies disk at a time.
The staged source is not changed if the incoming export fails; unknown or
modified staged files still block reuse. This avoids the simultaneous old/new
copies that exhausted the Windows disk during 2026113006 preparation.

The Windows and Linux builders discard each temporary package tree after
compression, each test installation after its checks and the staging ZIP after
copying it to the output directory. This also runs when a check raises an
exception. Only directories created for that operation are removed. Staged
source, compilation caches, logs, output archives and reports remain available.
A forced process termination can leave scratch files behind.

Use the [publisher procedure](UPDATES.md#publisher-procedure) with the candidate
ZIP. For extra GUI checks or a downloaded release, authenticate the archive
first and run the checks inside the same managed scope. Import `package` from
`tools/distribution`, wait for all test processes to exit inside the block and
write evidence outside the temporary installation.

```python
with package.temporary_package(archive, stage) as (root, digest):
    if digest != expected_sha256:
        raise ValueError("Unexpected release archive")
    package.smoke(root, version)
```

The Python application and its Python-only packaging scripts were removed on
2026-09-15. Their source is available in Git history. Conda and Python are not
C++ runtime requirements. The current Windows vcpkg manifest selects Qt,
OpenCASCADE, FreeType, HarfBuzz, OpenSSL and nlohmann_json. Package the actual native
runtime dependencies and dynamically loaded Qt plugins; a header-only library
does not require a runtime DLL. The CLI also needs its offscreen Qt platform.

The old runtime was removed at the user's request after a fresh Windows GUI/CLI
build and console contract passed with it detached. Linux development presets
still need a new native dependency setup on Linux; they cannot use the removed
Conda path. Version layout and release gates are in [DISTRIBUTION_CLEANUP_PLAN.md](DISTRIBUTION_CLEANUP_PLAN.md).

## Matching Qt SDK for WebEngine

The browser requires Qt WebEngine Widgets and WebChannel. The native PDF tab
also requires Qt Pdf, PdfWidgets and PrintSupport from the same kit. Use one complete
Qt 6.11.0 MSVC kit for all Qt modules, plugins, helper processes, resources and
locales. Do not combine official Qt binaries with Qt modules from another kit.
OCCT 8.0.2 and the other native dependencies use the pinned vcpkg recipes.
The kernel upgrade remains subject to the
[8.0.2 verification gates](verification/20261230-occt-802-upgrade.md).

`tools/dependencies/provision-qt-windows.py --help` describes the repository-owned
provisioner. It downloads the official modules, verifies published SHA-1 values,
records SHA-256 values in `zima-sdk.json`, and validates extraction paths and
module collisions. Use a short dedicated directory such as `C:/zcb/qt611`.
Set `ZIMA_QT_SDK_ROOT` to this directory and select the
`windows-official-qt-release` CMake preset. The preset uses the existing local
build directory, preserving `zima-cad.bat`. The normal vcpkg presets remain
available for builds with a complete vcpkg Qt kit.

The provisioner includes the official QtPdf extension matching Qt 6.11.0.
Existing SDK directories are extended only after the same archive identity,
path and collision checks; do not copy PDF DLLs from another Qt release.
The pinned vcpkg `qtwebengine[webengine]` feature already depends on `pdf`,
so Windows and Linux use the same PDF modules and shared viewer/printing code.

Pass `-QtSdk C:/zcb/qt611` to `tools/distribution/build-windows.ps1` when packaging
this kit. The packager rejects Qt dependencies outside the selected SDK and
includes its provenance and SPDX notices. Both the main executable and
`QtWebEngineProcess.exe` participate in native dependency closure validation.

## Bundled SolidWorks reader

Both Windows application targets build `swx2step.exe` from the
[pinned source subset](../cpp/third_party/openswx/README.zima.md). The reader
uses its own UTF-8 process manifest so that assembly paths can include
characters outside the Windows system code page. The host retains its own
settings. Keep the executable beside the applications. Include it in DLL
discovery and carry OpenSWX and pugixml notices under `licenses`.
The extracted package check runs the converter with a clean search path.

For the import check, remove `ZIMA_OPENSWX` from the test process and
use a saved SLDPRT and a complete SLDASM in a Unicode folder. Import each,
undo, redo, save and reopen the native documents. Confirm that a missing
component cannot publish a partial assembly. The reader converts saved
geometry. Check the result against the source before use.

## Optional DWG reader

Use `-LibreDwg <directory>` with the Windows builder. Populate that directory
using the filenames and URLs in [the pinned inputs](../tools/dependencies/libredwg-windows.json).
The packager verifies each SHA-256 digest before copying the unmodified GNU
LibreDWG 0.15 console converter, its library and GNU libiconv 1.18 into
`tools/libredwg` beside the application. The executable imports libredwg-0,
which imports libiconv-2. The remaining imports are KERNEL32 and msvcrt.
The other programs and PCRE2 libraries from the upstream ZIP are unused.

The package carries the corresponding GNU sources and license texts, the
LibreDWG build workflow, and the MSYS2 libiconv recipe, patches and notice
in `licenses/libredwg`. No project drawing is a build input. For verification,
set `ZIMA_VERIFY_DWG_FILE` to a nonempty supported drawing and run the DXF editor
UI contract. It checks Unicode paths, reuse of the tab, an existing sibling
DXF, explicit save, reopening and source integrity. Unset the variable to
run the ordinary editor regression.

## Console-free desktop start

### Release identity and cached compiler dependencies

Before signing or publishing, directly check the packaged CLI `--build-info`
and updater `--version`, together with the GUI build identity and manifests.
All must match the tagged `VERSION`; a correct CLI identity alone does not
prove that every helper or shared GUI library was recompiled.

The Windows distribution builder requests English MSVC diagnostics and a UTF-8
console. Because English resources may be absent, it also probes the compiler's
actual `/showIncludes` bytes and supplies the verified prefix to CMake/Ninja.
This avoids CMake AUTO decoding a redirected UTF-8 stream as the OEM code page.
The generated Ninja rules must record the same prefix that the compiler emits.

For reused MSVC builds, the recorded `CMAKE_CXX_CL_SHOWINCLUDES_PREFIX` must
match the compiler's actual localized `/showIncludes` output. A prefix with
incorrect character encoding can prevent Ninja from recording header changes,
including generated version headers. If dependency tracking is uncertain,
discard the cached objects and rebuild the complete committed product before
acceptance. Do not bypass source/version checks or copy local modified binaries
into a release. During 1106 preparation, an additional direct helper-version
check rejected a cached updater still reporting 1105; the replacement candidate
was built completely from the same immutable 1106 source tag.

The `zima-cad-cpp` target uses the Windows GUI subsystem. Qt supplies its
Windows entry point through `Qt6::Core`. CLI verification still accepts
`--verify-startup` with redirected output.

After a local build, `tools/create-windows-shortcut.ps1` creates or refreshes
`zima-cad.lnk` on the Desktop. It points directly to the selected executable,
sets the repository working directory and passes `--working-directory`.
There is no console or script-host process in the ordinary desktop launch.
Use Settings > Desktop integration or `tools/register-windows-file-types.ps1`
after building to offer the current document/template handlers for this user.
Both use the same native service. Installed runtimes register the stable
installation-root launcher; local development registers the current EXE.
Existing default applications are preserved; select defaults through Windows
Default applications. See [Desktop integration](DESKTOP_INTEGRATION.md).
External launches create separate processes; [instance numbering and project
isolation](MULTIPLE_INSTANCES.md) apply to every external launch. The Window menu
only switches documents within the current instance.
The user's normal development entry point is `zima-cad.bat` in the repository
root, confirmed on 2026-09-15. Its name and location remain stable. It starts
the current local C++ executable asynchronously with the repository as its
process working directory; no build-directory navigation is required after each
rebuild. It leaves the application's project directory to the configured
`Paths/WorkingDirectory`, unless the caller explicitly passes
`--working-directory`. The repository process directory must not become an
implicit command-line override of that saved project setting.
Keep it working when build paths change. Portable releases retain their own
installation-root launcher and do not replace this development entry point.


## Local JPEG export dependency

Local CMake builds deploy `Qt6::QJpegPlugin` into `imageformats` next to the
application, drawing harness and command-line executable. `tools/deploy-qt-image-plugin.cmake` resolves
and copies its non-system DLL dependencies, including the JPEG codec, from
the configured Qt runtime. The installed Windows/MSVC runtime remains the
same prerequisite as for the existing local C++ executable. The drawing UI
contract writes and decodes a JPG without an external Qt plugin search path.
The CLI process test also exports PNG/JPEG through its offscreen graphics
runtime; the native image command tests decode both formats and verify DPI.
This is local development deployment, not a portable-release pipeline.


## FEM video runtime

The FEM player exports MP4 through the shared Qt Multimedia implementation and
its FFmpeg media plugin. Use the same Qt kit as the rest of the application.
Native Windows deployment includes `multimedia/ffmpegmediaplugin.dll`; portable
packages put it in `plugins/multimedia/` and resolve its complete DLL dependency
closure, including the matching FFmpeg libraries. The SDK provisioner already
includes Qt Multimedia. Do not rely on an unrelated `ffmpeg.exe` from PATH.

Before publishing a candidate, export and decode an MP4 with the packaged
runtime, verify the expected duration and changing frames, and check that failed
exports preserve an existing destination. The export is an independent file,
never an embedded native document dependency.

## Local command-line executable

`tools/build-windows.ps1` builds both `zima-cad-cpp.exe` and `zima-cad-cli.exe`.
The CLI uses the console subsystem, a Unicode Windows entry point, UTF-8
command input/output and the common command host. Shared PDF export uses
Qt Gui/Svg and a QGuiApplication with the offscreen platform; it creates no
QWidget or main window. CMake deploys Qt6::QOffscreenIntegrationPlugin into
`platforms` beside the CLI executable. Qt, OCCT and the C++ runtime remain
required. The CLI target is
included in the CMake install target; this does not establish a portable
release pipeline. See [CAD_COMMAND_LINE.md](CAD_COMMAND_LINE.md).
