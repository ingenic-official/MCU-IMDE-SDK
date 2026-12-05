"""Shared output formatting helpers for IMDE commands."""

from __future__ import annotations

import sys
from typing import TextIO

# ANSI color codes — IMDE theme: navy blue #000080
_ACCENT = "\033[38;2;0;0;128m"
_RED = "\033[31m"
_YELLOW = "\033[33m"
_DIM = "\033[90m"
_RESET = "\033[0m"
_BOLD = "\033[1m"


class OutputFormatter:
    """Format command output with colour-coded sections and aligned layout."""

    def __init__(self, file: TextIO | None = None, *, key_width: int = 14) -> None:
        self.file = file if file is not None else sys.stdout
        self.key_width = key_width

    # ---- inline helpers ----

    @staticmethod
    def ok(text: str) -> str:
        return f"{_ACCENT}{text}{_RESET}"

    @staticmethod
    def fail(text: str) -> str:
        return f"{_RED}{text}{_RESET}"

    @staticmethod
    def warn(text: str) -> str:
        return f"{_YELLOW}{text}{_RESET}"

    @staticmethod
    def dim(text: str) -> str:
        return f"{_DIM}{text}{_RESET}"

    @staticmethod
    def bold(text: str) -> str:
        return f"{_ACCENT}{_BOLD}{text}{_RESET}"

    @staticmethod
    def check(condition: bool) -> str:
        return OutputFormatter.ok("✓") if condition else OutputFormatter.fail("✗")

    @staticmethod
    def bullet(level: str = "info") -> str:
        chars = {"info": "·", "warn": "⚠", "error": "✗", "success": "✓"}
        return chars.get(level, "·")

    # ---- layout helpers ----

    def label(self, key: str) -> str:
        return f"  {key:<{self.key_width}}"

    def header(self, title: str) -> None:
        print(f"\n  {self.bold(self.ok(title))}\n", file=self.file)

    def kv(self, key: str, value: object, *, bold_key: bool = True) -> None:
        text_value = str(value)
        display_key = self.bold(key) if bold_key else key
        if len(key) >= self.key_width:
            print(f"  {display_key} {text_value}", file=self.file)
        else:
            print(f"  {display_key:<{self.key_width + (len(display_key) - len(key))}}{text_value}", file=self.file)

    def row(self, ok_flag: bool, label_text: str, detail: str = "", *, detail_dim: bool = True) -> None:
        icon = self.check(ok_flag)
        d = self.dim(detail) if detail_dim and detail else detail
        if d:
            print(f"  {icon} {label_text:<{self.key_width + 9}}{d}", file=self.file)
        else:
            print(f"  {icon} {label_text}", file=self.file)

    def item(self, msg: str, level: str = "info") -> None:
        b = self.bullet(level)
        color_fn = {"info": str, "warn": self.warn, "error": self.fail, "success": self.ok}.get(
            level, str
        )
        print(f"    {color_fn(b)} {msg}", file=self.file)

    def section(self, title: str) -> None:
        print(f"  {self.bold(title)}", file=self.file)

    def blank(self) -> None:
        print(file=self.file)

    # ---- convenience helpers ----

    def info(self, msg: str) -> None:
        print(f"  {msg}", file=self.file)

    def success(self, msg: str) -> None:
        print(f"  {self.ok(msg)}", file=self.file)

    def error(self, msg: str) -> None:
        print(f"  {self.fail(msg)}", file=self.file)

    def warn_line(self, msg: str) -> None:
        print(f"  {self.warn(msg)}", file=self.file)
