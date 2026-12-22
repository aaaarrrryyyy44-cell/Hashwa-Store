#!/usr/bin/env python3
"""Validate stable PS4 package identity and monotonic app version metadata."""
import json
import re
import sys
from pathlib import Path

config_path = Path(sys.argv[1] if len(sys.argv) > 1 else "src/config.h")
workflow_path = Path(sys.argv[2] if len(sys.argv) > 2 else ".github/workflows/build_pkg.yml")
version_path = Path(sys.argv[3] if len(sys.argv) > 3 else "server/version.json")
config = config_path.read_text(encoding="utf-8")
workflow = workflow_path.read_text(encoding="utf-8")
server_version = json.loads(version_path.read_text(encoding="utf-8"))

def macro(name):
    match = re.search(r'#define\s+' + re.escape(name) + r'\s+"([^"]+)"', config)
    if not match:
        raise SystemExit(f"{name} is missing from config.h")
    return match.group(1)

title_id = macro("APP_TITLE_ID")
app_version = macro("APP_VERSION")
version_code_match = re.search(r'#define\s+APP_VER_CODE\s+(\d+)', config)
if not version_code_match:
    raise SystemExit("APP_VER_CODE is missing from config.h")
version_code = int(version_code_match.group(1))
suffix = title_id.replace("HSHW", "")
expected_content_id = f"IV0000-{title_id}_00-HASHWASTORE{suffix}"

def capture(pattern, label):
    match = re.search(pattern, workflow)
    if not match:
        raise SystemExit(f"{label} is missing from build_pkg.yml")
    return match.group(1)

sfo_title = capture(r'sfo_setentry\s+build/sce_sys/param\.sfo\s+TITLE_ID\s+--type\s+Utf8\s+--maxsize\s+12\s+--value\s+([A-Z0-9]+)', "SFO TITLE_ID")
sfo_content = capture(r'sfo_setentry\s+build/sce_sys/param\.sfo\s+CONTENT_ID\s+--type\s+Utf8\s+--maxsize\s+48\s+--value\s+"([^"]+)"', "SFO CONTENT_ID")
gp4_content = capture(r'--content-id=(IV0000-[A-Z0-9]+_00-HASHWASTORE[0-9]+)', "GP4 content ID")
pkg_name = capture(r'mv\s+(IV0000-[A-Z0-9]+_00-HASHWASTORE[0-9]+)\.pkg\s+Hashwa-Store\.pkg', "PKG output name")
app_ver = capture(r'sfo_setentry\s+build/sce_sys/param\.sfo\s+APP_VER\s+--type\s+Utf8\s+--maxsize\s+8\s+--value\s+"([^"]+)"', "SFO APP_VER")
sfo_version = capture(r'sfo_setentry\s+build/sce_sys/param\.sfo\s+VERSION\s+--type\s+Utf8\s+--maxsize\s+8\s+--value\s+"([^"]+)"', "SFO VERSION")

if sfo_title != title_id:
    raise SystemExit("config TITLE_ID differs from SFO TITLE_ID")
for label, value in (("SFO CONTENT_ID", sfo_content), ("GP4 content ID", gp4_content), ("PKG output name", pkg_name)):
    if value != expected_content_id:
        raise SystemExit(f"{label} mismatch: expected {expected_content_id}, got {value}")

version_parts = app_version.split(".")
if len(version_parts) != 3 or not all(part.isdigit() for part in version_parts):
    raise SystemExit(f"APP_VERSION must be semantic x.y.z: {app_version}")
expected_sfo_version = f"{int(version_parts[0]):02d}.{int(version_parts[1]):02d}"
if app_ver != expected_sfo_version or sfo_version != expected_sfo_version:
    raise SystemExit(f"SFO version mismatch: expected {expected_sfo_version}, APP_VER={app_ver}, VERSION={sfo_version}")
if server_version.get("latest_version") != app_version:
    raise SystemExit("server/version.json latest_version differs from APP_VERSION")
if server_version.get("version_code") != version_code:
    raise SystemExit("server/version.json version_code differs from APP_VER_CODE")

print(f"Package update identity/version passed: {title_id} / {expected_content_id} / {app_version} (code {version_code})")
