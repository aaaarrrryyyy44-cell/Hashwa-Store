#!/usr/bin/env python3
"""Validate catalogue integrity, safe URL schemes, and truthful download availability."""
import json
import sys
from pathlib import Path
from urllib.parse import urlparse

path = Path(sys.argv[1] if len(sys.argv) > 1 else "server/games.json")
data = json.loads(path.read_text(encoding="utf-8"))
items = data.get("games")
if not isinstance(items, list) or not items:
    raise SystemExit("catalogue must contain a non-empty games array")

target_firmware = str(data.get("target_firmware", "")).strip()
if not target_firmware:
    raise SystemExit("catalogue must declare target_firmware")

ids = [str(item.get("id", "")).strip() for item in items]
if any(not value for value in ids):
    raise SystemExit("catalogue contains an empty id")
if len(ids) != len(set(ids)):
    raise SystemExit("catalogue contains duplicate ids")

required = ("title_ar", "title_en", "description", "version", "size",
            "rating", "players", "age_rating", "category")
url_fields = ("cover_url", "bg_url", "base_pkg_url", "update_pkg_url")

def package_urls(item):
    urls = []
    for field in ("base_pkg_url", "update_pkg_url"):
        value = str(item.get(field, "")).strip()
        if value:
            urls.append(value)
    for field in ("base_pkg_urls", "update_pkg_urls"):
        values = item.get(field, [])
        if not isinstance(values, list):
            raise SystemExit(f"{item['id']} has invalid {field}: expected an array")
        for value in values:
            candidate = value.strip() if isinstance(value, str) else (
                str(value.get("url", value.get("download_url", ""))).strip()
                if isinstance(value, dict) else ""
            )
            if candidate:
                urls.append(candidate)
    dlcs = item.get("dlc_list", [])
    if not isinstance(dlcs, list):
        raise SystemExit(f"{item['id']} has invalid dlc_list: expected an array")
    for dlc in dlcs:
        if not isinstance(dlc, dict):
            raise SystemExit(f"{item['id']} contains an invalid DLC entry")
        candidate = str(dlc.get("url", "")).strip()
        if candidate:
            urls.append(candidate)
        values = dlc.get("urls", [])
        if not isinstance(values, list):
            raise SystemExit(f"{item['id']} has invalid DLC urls: expected an array")
        for value in values:
            candidate = value.strip() if isinstance(value, str) else (
                str(value.get("url", value.get("download_url", ""))).strip()
                if isinstance(value, dict) else ""
            )
            if candidate:
                urls.append(candidate)
    return urls

downloadable = 0
apps = 0
for item in items:
    item_id = item["id"]
    for field in required:
        if not str(item.get(field, "")).strip():
            raise SystemExit(f"{item_id} is missing {field}")

    for field in url_fields:
        value = str(item.get(field, "")).strip()
        if value and not value.lower().startswith("https://"):
            raise SystemExit(f"{item_id} has a non-HTTPS {field}")

    has_image = any(str(item.get(field, "")).strip() for field in ("cover_url", "bg_url"))
    urls = package_urls(item)
    if not has_image and not urls:
        raise SystemExit(f"{item_id} has neither an image nor a package URL")

    for value in urls:
        parsed = urlparse(value)
        if parsed.scheme.lower() != "https" or not parsed.netloc:
            raise SystemExit(f"{item_id} has an invalid package URL: {value[:100]}")

    expected_status = "source_unverified" if urls else "catalog_only"
    actual_status = str(item.get("download_status", "")).strip()
    if actual_status != expected_status:
        raise SystemExit(
            f"{item_id} download_status must be {expected_status}, got {actual_status or 'missing'}"
        )
    if urls:
        downloadable += 1

    if item.get("item_type") == "app":
        apps += 1
        supported = item.get("supported_firmware", [])
        if not isinstance(supported, list) or target_firmware not in supported:
            raise SystemExit(f"app {item_id} is not verified for target firmware {target_firmware}")
        for field in ("cover_url", "base_pkg_url"):
            if not str(item.get(field, "")).strip().startswith("https://"):
                raise SystemExit(f"app {item_id} has no trusted HTTPS {field}")
        version = str(item.get("version", "")).strip()
        if not version or version.lower() in ("—", "-", "unknown"):
            raise SystemExit(f"app {item_id} has no verified version")

print(
    f"Catalogue validation passed: {len(items)} entries, "
    f"{downloadable} with package URLs (sources unverified), "
    f"{len(items) - downloadable} catalog-only, {apps} verified apps"
)
