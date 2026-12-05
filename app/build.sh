#!/usr/bin/env bash
# Keep this launcher compatible with macOS Bash 3.2; all logic lives in Python.
set -eu
APP_BUILD_DIR="$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)"
APP_SDK_DIR="$(CDPATH= cd -- "$APP_BUILD_DIR/.." && pwd)"
case "$(uname -s)" in
    Darwin)
        APP_HOST=macos
        if [ "$(uname -m)" = arm64 ]; then APP_HOST=macos-arm64; fi
        ;;
    Linux) APP_HOST=linux ;;
    MINGW*|MSYS*|CYGWIN*) APP_HOST=windows ;;
    *) APP_HOST=unknown ;;
esac
if [ "$APP_HOST" = windows ]; then
    APP_BUNDLED_PYTHON="$APP_SDK_DIR/tools/python/windows/python.exe"
else
    APP_BUNDLED_PYTHON="$APP_SDK_DIR/tools/python/$APP_HOST/bin/python3"
fi
for APP_PYTHON in "$APP_BUNDLED_PYTHON" python3 python; do
    if "$APP_PYTHON" -c 'import sys; sys.exit(0 if sys.version_info >= (3, 10) else 1)' >/dev/null 2>&1; then
        exec "$APP_PYTHON" -X utf8 -B "$APP_BUILD_DIR/build.py" "$@"
    fi
done
echo 'error: Python 3.10+ is required. Install Python or provide tools/python/<platform>.' >&2
exit 1
