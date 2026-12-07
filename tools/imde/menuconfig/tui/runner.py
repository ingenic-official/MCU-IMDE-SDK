#!/usr/bin/env python3
"""Run the Python menuconfig frontend with bundled local dependencies."""

from __future__ import annotations

import sys
from pathlib import Path

MENUCONFIG_DIR = Path(__file__).resolve().parent
IMDE_DIR = MENUCONFIG_DIR.parent.parent
for path in (str(MENUCONFIG_DIR), str(IMDE_DIR)):
    if path not in sys.path:
        sys.path.insert(0, path)

from deps import menuconfig_python_paths


def _prepend_menuconfig_paths() -> None:
    for path in reversed(menuconfig_python_paths(prepare_windows_curses=True)):
        text = str(path)
        if text not in sys.path:
            sys.path.insert(0, text)


def main() -> int:
    _prepend_menuconfig_paths()
    try:
        import curses  # noqa: F401

        import frontend
    except ImportError as exc:
        print(
            "error: Python menuconfig requires curses. On Windows, bundle a "
"matching windows-curses wheel under tools/imde/wheels/.",
            file=sys.stderr,
        )
        print(f"detail: {exc}", file=sys.stderr)
        return 2

    if "--check" in sys.argv[1:]:
        return 0

    frontend._main()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
