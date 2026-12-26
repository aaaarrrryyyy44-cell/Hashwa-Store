#!/usr/bin/env python3
"""Validate standalone PS4 package identity and version metadata."""
import json, re, sys
from pathlib import Path
config=Path(sys.argv[1]).read_text(encoding="utf-8")
workflow=Path(sys.argv[2]).read_text(encoding="utf-8")
server=json.loads(Path(sys.argv[3]).read_text(encoding="utf-8"))
def macro(name):
 m=re.search(r'#define\s+'+re.escape(name)+r'\s+"([^"]+)"',config)
 if not m: raise SystemExit(f"{name} missing from config.h")
 return m.group(1)
title_id=macro("APP_TITLE_ID")
app_version=macro("APP_VERSION")
m=re.search(r'#define\s+APP_VER_CODE\s+(\d+)',config)
if not m: raise SystemExit("APP_VER_CODE missing from config.h")
version_code=int(m.group(1))
if not re.fullmatch(r"HSHW\d{5}",title_id): raise SystemExit(f"Unexpected TITLE_ID: {title_id}")
suffix=title_id.replace("HSHW","")
content_id=f"IV0000-{title_id}_00-HASHWASTORE{suffix}"
def capture(pattern,label):
 m=re.search(pattern,workflow)
 if not m: raise SystemExit(f"{label} missing from build workflow")
 return m.group(1)
sfo_title=capture(r'sfo_setentry\s+build/sce_sys/param\.sfo\s+TITLE_ID\s+--type\s+Utf8\s+--maxsize\s+12\s+--value\s+([A-Z0-9]+)',"SFO TITLE_ID")
sfo_content=capture(r'sfo_setentry\s+build/sce_sys/param\.sfo\s+CONTENT_ID\s+--type\s+Utf8\s+--maxsize\s+48\s+--value\s+"([^"]+)"',"SFO CONTENT_ID")
gp4_content=capture(r'--content-id=(IV0000-[A-Z0-9]+_00-HASHWASTORE[0-9]+)',"GP4 CONTENT_ID")
pkg_content=capture(r'mv\s+(IV0000-[A-Z0-9]+_00-HASHWASTORE[0-9]+)\.pkg\s+Hashwa-Store\.pkg',"PKG CONTENT_ID")
app_ver=capture(r'sfo_setentry\s+build/sce_sys/param\.sfo\s+APP_VER\s+--type\s+Utf8\s+--maxsize\s+8\s+--value\s+"([^"]+)"',"SFO APP_VER")
sfo_version=capture(r'sfo_setentry\s+build/sce_sys/param\.sfo\s+VERSION\s+--type\s+Utf8\s+--maxsize\s+8\s+--value\s+"([^"]+)"',"SFO VERSION")
for label,value,expected in (("SFO TITLE_ID",sfo_title,title_id),("SFO CONTENT_ID",sfo_content,content_id),("GP4 CONTENT_ID",gp4_content,content_id),("PKG CONTENT_ID",pkg_content,content_id)):
 if value!=expected: raise SystemExit(f"{label} mismatch: expected {expected}, got {value}")
parts=app_version.split(".")
if len(parts)!=3 or not all(p.isdigit() for p in parts): raise SystemExit(f"Invalid APP_VERSION: {app_version}")
expected_sfo=f"{int(parts[0]):02d}.{int(parts[1]):02d}"
if app_ver!=expected_sfo or sfo_version!=expected_sfo: raise SystemExit(f"SFO version mismatch: expected {expected_sfo}, got {app_ver}/{sfo_version}")
if server.get("latest_version")!=app_version or server.get("version_code")!=version_code: raise SystemExit("server/version.json does not match config.h")
print(f"Standalone package identity/version passed: {title_id}, {content_id}, {app_version} ({version_code})")
