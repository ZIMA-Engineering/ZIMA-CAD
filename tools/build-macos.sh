#!/usr/bin/env bash
set -euo pipefail

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
build="${ZIMA_MACOS_BUILD_DIR:-$root/build/cpp-macos-release}"
sdk="$(brew --prefix zima-occt)"
if [[ ! -f "$sdk/share/opencascade/zima-sdk.json" ]]; then
    printf 'Install the macOS dependencies with tools/dependencies/install-macos.sh first.\n' >&2
    exit 1
fi

cmake -S "$root/cpp" -B "$build" -G Ninja \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_DEPLOYMENT_TARGET=26.0 \
    -DCMAKE_PREFIX_PATH="$(brew --prefix)" -DOpenCASCADE_DIR="$sdk/lib/cmake/opencascade" \
    -DOPENSSL_ROOT_DIR="$(brew --prefix openssl@3)" \
    "-DZIMA_BUILD_TESTS=${ZIMA_BUILD_TESTS:-OFF}" "$@"
cmake --build "$build" --parallel "${ZIMA_BUILD_JOBS:-4}" \
    --target zima-cad-cpp zima-cad-cli
