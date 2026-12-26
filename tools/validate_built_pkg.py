#!/usr/bin/env python3
"""Validate the generated PS4 PKG binary header, identity, declared size and digest."""
import hashlib
import re
import sys
from pathlib import Path

if len(sys.argv) != 3:
    raise SystemExit("Usage: validate_built_pkg.py <package.pkg> <src/config.h>")

pkg_path = Path(sys.argv[1])
config_path = Path(sys.argv[2])
if not pkg_path.is_file():
    raise SystemExit(f"PKG validation failed: file not found: {pkg_path}")

size = pkg_path.stat().st_size
if size < 0x438:
    raise SystemExit(f"PKG validation failed: file is too small ({size} bytes)")

with pkg_path.open("rb") as package:
    header = package.read(0x438)

if len(header) != 0x438 or header[:4] != b"\\x7fCNT":
    raise SystemExit("PKG validation failed: invalid PS4 PKG magic/header")

match = re.search(r'#define\\s+APP_TITLE_ID\\s+"([^"]+)"',
                  config_path.read_text(encoding="utf-8"))
if not match:
    raise SystemExit("PKG validation failed: APP_TITLE_ID is missing")
title_id = match.group(1)
suffix = title_id.removeprefix("HSHW")
if not suffix or not re.fullmatch(r"HSHW\\d{5}", title_id):
    raise SystemExit(f"PKG validation failed: unexpected TITLE_ID {title_id!r}")
expected_content_id = f"IV0000-{title_id}_00-HASHWASTORE{suffix}"

try:
    actual_content_id = header[0x40:0x64].decode("ascii").rstrip("\\x00 ")
except UnicodeDecodeError as exc:
    raise SystemExit(f"PKG validation failed: non-ASCII content ID: {exc}")

if actual_content_id != expected_content_id:
    raise SystemExit(
        f"PKG validation failed: content ID mismatch; "
        f"expected {expected_content_id}, got {actual_content_id}"
    )

declared_size = int.from_bytes(header[0x430:0x438], "big")
if declared_size != size:
    raise SystemExit(
        f"PKG validation failed: header size {declared_size} != actual size {size}"
    )

digest = hashlib.sha256()
with pkg_path.open("rb") as package:
    for chunk in iter(lambda: package.read(1024 * 1024), b""):
        digest.update(chunk)

print(
    f"PKG binary validation passed: {pkg_path.name}; "
    f"TITLE_ID={title_id}; CONTENT_ID={actual_content_id}; "
    f"size={size} bytes; sha256={digest.hexdigest()}"
)
