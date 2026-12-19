#!/usr/bin/env python3
"""Fail the build if the agreed Hashwa catalogue contract is broken."""
import json
import sys
from pathlib import Path

path = Path(sys.argv[1] if len(sys.argv) > 1 else "server/games.json")
data = json.loads(path.read_text(encoding="utf-8"))
items = data.get("games")
if not isinstance(items, list):
    raise SystemExit("catalogue must contain a games array")

ids = [str(item.get("id", "")).strip() for item in items]
if any(not value for value in ids):
    raise SystemExit("catalogue contains an empty id")
if len(ids) != len(set(ids)):
    raise SystemExit("catalogue contains duplicate ids")

apps = [item for item in items if item.get("item_type") == "app"]
games = [item for item in items if item.get("item_type") != "app"]
target_firmware = str(data.get("target_firmware", "")).strip()
if not target_firmware:
    raise SystemExit("catalogue must declare target_firmware")
# Apps are optional. Reject an app unless firmware, package, cover and version
# are all explicitly verified; an empty apps section is valid.
for app in apps:
    supported = app.get("supported_firmware", [])
    if not isinstance(supported, list) or target_firmware not in supported:
        raise SystemExit(f"app {app['id']} is not verified for target firmware {target_firmware}")
    for field in ("cover_url", "base_pkg_url"):
        value = str(app.get(field, "")).strip()
        if not value.startswith("https://"):
            raise SystemExit(f"app {app['id']} has no trusted HTTPS {field}")
    version = str(app.get("version", "")).strip()
    if not version or version in ("—", "-", "unknown", "Unknown"):
        raise SystemExit(f"app {app['id']} has no verified version")

required = ("title_ar", "title_en", "description", "version", "size",
            "rating", "players", "age_rating", "category")
for item in games:
    has_image = any(str(item.get(field, "")).strip() for field in ("cover_url", "bg_url"))
    has_link = any(str(item.get(field, "")).strip() for field in ("base_pkg_url", "update_pkg_url"))
    if not (has_image or has_link):
        raise SystemExit(f"game {item['id']} has neither an image nor a download link")

for item in items:
    for field in required:
        if not str(item.get(field, "")).strip():
            raise SystemExit(f"{item['id']} is missing {field}")

print(f"Catalogue validation passed: {len(games)} games, {len(apps)} verified apps, {len(ids)} unique IDs")
