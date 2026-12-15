#!/bin/sh
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec "${ZIMA_WEB_PYTHON:-python3}" -I -X utf8 "$here/../../publish.py" "$@"
