#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
formula=zima-engineering/cad-local/zima-occt
tap="$(brew --repository zima-engineering/cad-local)"

# Homebrew requires third-party formulae to live in a tap. This tap is
# populated from the checkout so local and hosted builds use the same recipe.
mkdir -p "$tap/Formula"
cp "$root/homebrew/Formula/zima-occt.rb" "$tap/Formula/zima-occt.rb"
if brew command trust >/dev/null 2>&1; then
    brew trust --formula "$formula"
fi

brew install cmake ninja qtbase qtsvg qtwebengine qtmultimedia openssl@3 nlohmann-json freetype harfbuzz zstd
if [[ $# -eq 1 && -f "$1" ]]; then
    brew install "$1"
elif [[ $# -eq 0 || ( $# -eq 1 && "$1" == "--build-bottle" ) ]]; then
    brew install "$@" "$formula"
else
    printf 'Usage: %s [--build-bottle | path-to-bottle]\n' "$0" >&2
    exit 2
fi

expected=$(shasum -a 256 "$root/occt-gauss-large-spans.patch" | cut -d ' ' -f 1)
receipt="$(brew --prefix zima-occt)/share/opencascade/zima-sdk.json"
if ! grep -Fq "\"gauss_large_spans_patch_sha256\":\"$expected\"" "$receipt"; then
    printf 'The installed zima-occt bottle does not match this checkout. Reinstall the updated formula.\n' >&2
    exit 1
fi
