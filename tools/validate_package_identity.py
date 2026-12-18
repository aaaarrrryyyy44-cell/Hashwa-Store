#!/usr/bin/env python3
"""Ensure the executable, SFO, GP4 container, and output PKG share one identity."""
import re
import sys
from pathlib import Path

config_path = Path(sys.argv[1] if len(sys.argv) > 1 else "src/config.h")
workflow_path = Path(sys.argv[2] if len(sys.argv) > 2 else ".github/workflows/build_pkg.yml")
config = config_path.read_text(encoding="utf-8")
workflow = workflow_path.read_text(encoding="utf-8")

match = re.search(r'#define\s+APP_TITLE_ID\s+"([^"]+)"', config)
if not match:
    raise SystemExit("APP_TITLE_ID is missing from config.h")
title_id = match.group(1)
suffix = title_id.replace("HSHW", "")
expected_content_id = f"IV0000-{title_id}_00-HASHWASTORE{suffix}"

sfo_title = re.search(r'sfo_setentry\s+build/sce_sys/param\.sfo\s+TITLE_ID\s+--type\s+Utf8\s+--maxsize\s+12\s+--value\s+([A-Z0-9]+)', workflow)
sfo_content = re.search(r'sfo_setentry\s+build/sce_sys/param\.sfo\s+CONTENT_ID\s+--type\s+Utf8\s+--maxsize\s+48\s+--value\s+"([^"]+)"', workflow)
gp4_content = re.search(r'--content-id=(IV0000-[A-Z0-9]+_00-HASHWASTORE[0-9]+)', workflow)
pkg_name = re.search(r'mv\s+(IV0000-[A-Z0-9]+_00-HASHWASTORE[0-9]+)\.pkg\s+Hashwa-Store\.pkg', workflow)

if not all((sfo_title, sfo_content, gp4_content, pkg_name)):
    raise SystemExit("Package identity fields are incomplete in build_pkg.yml")
if sfo_title.group(1) != title_id:
    raise SystemExit(f"config TITLE_ID {title_id} differs from SFO {sfo_title.group(1)}")
for label, value in (("SFO CONTENT_ID", sfo_content.group(1)),
                     ("GP4 content ID", gp4_content.group(1)),
                     ("PKG output name", pkg_name.group(1))):
    if value != expected_content_id:
        raise SystemExit(f"{label} mismatch: expected {expected_content_id}, got {value}")

print(f"Package identity validation passed: {title_id} / {expected_content_id}")
