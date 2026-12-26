"""Manifest-driven download host settings and DNS fallback."""

from __future__ import annotations

import errno
import os
import socket
import urllib.parse
from typing import Any


DEFAULT_FTP_HOST = "ftp.ingenic.com.cn"
DEFAULT_FTP_ADDRESS = "60.173.195.78"

_REACHABILITY_ERRNOS = frozenset(
    code
    for code in (
        getattr(errno, name, None)
        for name in (
            "ECONNREFUSED",
            "ETIMEDOUT",
            "ENETUNREACH",
            "EHOSTUNREACH",
            "ENETDOWN",
            "EHOSTDOWN",
        )
    )
    if code is not None
)
_WINDOWS_REACHABILITY_CODES = frozenset(
    {
        10050,  # WSAENETDOWN
        10051,  # WSAENETUNREACH
        10060,  # WSAETIMEDOUT
        10061,  # WSAECONNREFUSED
        10064,  # WSAEHOSTDOWN
        10065,  # WSAEHOSTUNREACH
        11001,  # WSAHOST_NOT_FOUND
        11002,  # WSATRY_AGAIN
        11003,  # WSANO_RECOVERY
        11004,  # WSANO_DATA
    }
)
_REACHABILITY_CODES = _REACHABILITY_ERRNOS | _WINDOWS_REACHABILITY_CODES
_REACHABILITY_MARKERS = (
    "name or service not known",
    "nodename nor servname",
    "temporary failure in name resolution",
    "no address associated with hostname",
    "getaddrinfo failed",
    "no such host",
    "host not found",
    "could not resolve",
    "unable to resolve",
    "connection refused",
    "no connection could be made",
    "actively refused",
    "connection reset",
    "connection aborted",
    "connection closed",
    "broken pipe",
    "sendall",
    "forcibly closed",
    "software caused connection abort",
    "timed out",
    "connection attempt failed",
    "failed to respond",
    "network is unreachable",
    "network is down",
    "host is unreachable",
    "unreachable host",
    "no route to host",
)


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


def _iter_error_chain(error: BaseException) -> list[BaseException]:
    """Return the exception and wrapped socket/urllib causes without cycles."""
    pending = [error]
    seen: set[int] = set()
    result: list[BaseException] = []
    while pending:
        current = pending.pop()
        if not isinstance(current, BaseException) or id(current) in seen:
            continue
        seen.add(id(current))
        result.append(current)
        for attribute in ("reason", "__cause__", "__context__"):
            nested = getattr(current, attribute, None)
            if isinstance(nested, BaseException):
                pending.append(nested)
    return result


def is_fallback_worthy(error: BaseException) -> bool:
    """Only switch addresses for failures that indicate host reachability."""
    for current in _iter_error_chain(error):
        if isinstance(current, socket.gaierror):
            return True
        if getattr(current, "winerror", None) in _REACHABILITY_CODES:
            return True
        if getattr(current, "errno", None) in _REACHABILITY_CODES:
            return True
        message = str(current).lower()
        if any(marker in message for marker in _REACHABILITY_MARKERS):
            return True
    return False


def ftp_fallback_hint(manifest: Any) -> str:
    host = ftp_host(manifest)
    address = ftp_fallback_address(manifest)
    return (
        f"If DNS resolution for {host} fails, map it in /etc/hosts "
        f"(e.g. `{address} {host}`), set IMDE_FTP_ADDRESS={address}, "
        "or rely on the automatic fallback used by IMDE downloads."
    )
