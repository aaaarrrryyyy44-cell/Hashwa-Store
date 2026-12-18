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
if len(games) != 200:
    raise SystemExit(f"expected 200 games, found {len(games)}")
if len(apps) != 10:
    raise SystemExit(f"expected 10 apps, found {len(apps)}")

required = ("title_ar", "title_en", "description", "version", "size",
            "rating", "players", "age_rating", "category")
for item in items:
    for field in required:
        if not str(item.get(field, "")).strip():
            raise SystemExit(f"{item['id']} is missing {field}")

for app in apps:
    for field in ("cover_url", "base_pkg_url"):
        value = str(app.get(field, "")).strip()
        if not value.startswith(("https://", "http://")):
            raise SystemExit(f"app {app['id']} has no valid {field}")

print(f"Catalogue validation passed: {len(games)} games, {len(apps)} apps, {len(ids)} unique IDs")
