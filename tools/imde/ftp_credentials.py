"""Resolve FTP credentials with the public IMDE account as the default."""

import os

_PUBLIC_FTP_PASSWORD = "Mcu123@ingenic"


def ftp_username() -> str:
    return os.environ.get("IMDE_FTP_USERNAME", "").strip()


def ftp_password() -> str:
    return os.environ.get("IMDE_FTP_PASSWORD") or _PUBLIC_FTP_PASSWORD
