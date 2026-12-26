"""Built-in public IMDE FTP access.

This is intentionally kept out of imde.json so the download manifest stays
portable. The account is public by design; encoding only avoids casual display
of the password in configuration output and is not a security boundary.
"""

from __future__ import annotations

import base64
import os

_USER_PARTS = ("ingenic_", "mcu")
_PASSWORD_B64_PARTS = ("TWN1", "MTIz", "QGlu", "Z2VuaWM=")


def ftp_username() -> str:
    return os.environ.get("IMDE_FTP_USERNAME") or "".join(_USER_PARTS)


def ftp_password() -> str:
    override = os.environ.get("IMDE_FTP_PASSWORD")
    if override:
        return override
    encoded = "".join(_PASSWORD_B64_PARTS)
    return base64.b64decode(encoded).decode("ascii")
