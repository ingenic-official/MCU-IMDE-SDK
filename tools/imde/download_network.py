"""Manifest-driven download host settings and DNS fallback."""

from __future__ import annotations

import os
import socket
import urllib.parse
from typing import Any


DEFAULT_FTP_HOST = "ftp.ingenic.com.cn"
DEFAULT_FTP_ADDRESS = "60.173.195.78"


def download_setting(manifest: Any, key: str, default: str) -> str:
    settings = getattr(manifest, "download_settings", {})
    value = settings.get(key, default) if isinstance(settings, dict) else default
    return str(value).strip() or default


def ftp_host(manifest: Any) -> str:
    return os.environ.get("IMDE_FTP_HOST", "").strip() or download_setting(
        manifest, "ftpHost", DEFAULT_FTP_HOST
    )


def ftp_fallback_address(manifest: Any) -> str:
    return os.environ.get("IMDE_FTP_ADDRESS", "").strip() or download_setting(
        manifest, "ftpFallbackAddress", DEFAULT_FTP_ADDRESS
    )


def _replace_ftp_host(url: str, host: str) -> str:
    parsed = urllib.parse.urlsplit(url)
    netloc = host
    if parsed.port:
        netloc += f":{parsed.port}"
    if parsed.username:
        userinfo = parsed.username
        if parsed.password:
            userinfo += f":{parsed.password}"
        netloc = f"{userinfo}@{netloc}"
    return urllib.parse.urlunsplit(
        (parsed.scheme, netloc, parsed.path, parsed.query, parsed.fragment)
    )


def ftp_url_candidates(url: str, manifest: Any) -> list[str]:
    """Return the configured host URL and an address-based fallback."""
    parsed = urllib.parse.urlsplit(url)
    manifest_host = download_setting(manifest, "ftpHost", DEFAULT_FTP_HOST)
    host = ftp_host(manifest)
    address = ftp_fallback_address(manifest)
    if parsed.scheme.lower() != "ftp" or not parsed.hostname:
        return [url]

    source_hosts = {DEFAULT_FTP_HOST, manifest_host}
    if os.environ.get("IMDE_FTP_HOST", "").strip():
        source_hosts.add(host)
    if parsed.hostname not in source_hosts:
        return [url]

    primary = _replace_ftp_host(url, host) if host else url
    if not address or address == host:
        return [primary]
    return [primary, _replace_ftp_host(primary, address)]


def is_fallback_worthy(error: BaseException) -> bool:
    """Only switch addresses for failures that indicate host reachability."""
    if isinstance(error, socket.gaierror):
        return True
    message = str(error).lower()
    markers = (
        "name or service not known",
        "nodename nor servname",
        "temporary failure in name resolution",
        "no address associated with hostname",
        "getaddrinfo failed",
        "connection refused",
        "timed out",
        "network is unreachable",
    )
    return any(marker in message for marker in markers)


def ftp_fallback_hint(manifest: Any) -> str:
    host = ftp_host(manifest)
    address = ftp_fallback_address(manifest)
    return (
        f"If DNS resolution for {host} fails, map it in /etc/hosts "
        f"(e.g. `{address} {host}`), set IMDE_FTP_ADDRESS={address}, "
        "or rely on the automatic fallback used by IMDE downloads."
    )
