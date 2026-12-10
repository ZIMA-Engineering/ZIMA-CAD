# macOS build and release

The initial macOS target is Apple Silicon on macOS 26 or later. Build with
Homebrew and Xcode or its Command Line Tools. The deployment target covers the
floating-point `std::from_chars` used by the shared numeric parser.

The macOS port incorporates the product source from release tag
`ZIMA-CAD-2026121001`. Its native Part reader opens formats 59 and 60.
For future updates, start with the product release tag that matches the
documents you need to open. The default `main` branch can lag those tags.

## Local development

```bash
./tools/dependencies/install-macos.sh
./tools/build-macos.sh
./zima-cad
./build/cpp-macos-release/zima-cad-cli --build-info
```

The dependency script installs the Homebrew Qt modules, OpenSSL 3, zstd,
FreeType, HarfBuzz, nlohmann-json, CMake and Ninja. It installs
[`zima-occt`](../tools/dependencies/homebrew/Formula/zima-occt.rb) into a
local Homebrew tap. That formula builds the shared OCCT 8.0.1 source with the
same Gauss patch as Windows and Linux. CMake verifies the installed patch
digest against the checkout.

macOS requires Qt 6.11.2 or newer. An older Qt version can
crash Cocoa when a project dialog's move cursor appears. Refresh an older
Homebrew Qt installation with `brew upgrade qtbase qtsvg qtwebengine qtmultimedia`, then
rebuild the app. [QTBUG-147602](https://bugreports.qt.io/browse/QTBUG-147602)

Homebrew can produce a reusable bottle from the formula:

```bash
./tools/dependencies/install-macos.sh --build-bottle
brew bottle --no-rebuild zima-engineering/cad-local/zima-occt
```

Use the `--build-bottle` option on the first install or reinstall the formula
with it before bottling. To install the resulting bottle on a compatible
machine, pass its path to `install-macos.sh`. GitHub Actions builds and caches
the bottle by runner architecture and formula and patch hashes.
The workflow also uploads the bottle as the `zima-occt-macos-arm64` artifact.

The development app is in `build/cpp-macos-release/ZIMA-CAD.app`.
`ZIMA_BUILD_JOBS` controls build parallelism. `ZIMA_BUILD_TESTS=ON` configures
the contract tests, which can then be built and invoked with CMake and CTest.

## GitHub Actions

The [macOS workflow](../.github/workflows/macos.yml) builds from committed
source on a GitHub-hosted Apple Silicon runner. It exports the Git commit,
bundles the native dependencies and factory assets, checks the ZIP and its
dependency closure, then runs the relocated CLI and GUI. Each successful run
uploads the app ZIP, its complete ZIMA-CAD source archive and SHA-256 sums.
The same packager runs locally with:

```bash
python3 tools/distribution/package-macos.py --commit HEAD
```

Push a tag named `ZIMA-CAD-macos-YYYYMMDDNN` on a commit whose `VERSION`
contains that build ID. The workflow creates a draft prerelease with the
verified files. The app uses ad hoc signing. Public distribution through
Gatekeeper requires Developer ID signing and Apple notarization.

The distribution includes its Qt and OCCT runtimes and bundled factory
settings. User settings and browser data belong under
`~/Library/Application Support/ZIMA-CAD`. macOS builds are updated by
replacing the app bundle. The existing managed updater supports Windows and
Linux installations.

The 3Dconnexion USB HID transport currently supports Windows and Linux.
