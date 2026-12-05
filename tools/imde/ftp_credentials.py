"""Read optional FTP credentials from the caller environment."""

import os


def ftp_username() -> str:
    return os.environ.get("IMDE_FTP_USERNAME", "").strip()


def ftp_password() -> str:
    return os.environ.get("IMDE_FTP_PASSWORD", "")
