#!/usr/bin/env python3
"""Validate generated Arabic UI assets and representative shaping cases."""
import json
import sys
import unicodedata
from pathlib import Path

from PIL import Image
from arabic_reshaper import ArabicReshaper
from bidi.algorithm import get_display

catalog_path = Path(sys.argv[1])
assets_dir = Path(sys.argv[2])
catalog = json.loads(catalog_path.read_text(encoding="utf-8"))
items = catalog.get("games", [])
if not items:
    raise SystemExit("Arabic asset validation: catalogue is empty")

expected = {}
for item in items:
    item_id = str(item.get("id", "")).strip()
    if not item_id:
        raise SystemExit("Arabic asset validation: item with empty id")
    expected.update({
        f"AR_{item_id}_title.bmp": (900, 72),
        f"AR_{item_id}_cardtitle.bmp": (300, 90),
        f"AR_{item_id}_cardinfo.bmp": (300, 220),
        f"AR_{item_id}_info.bmp": (900, 150),
        f"AR_{item_id}_description.bmp": (900, 150),
        f"BG_{item_id}.bmp": (320, 180),
        f"{item_id}.bmp": (256, 360),
    })

ui_assets = list(assets_dir.glob("AR_ui_*.bmp"))
if len(ui_assets) < 20:
    raise SystemExit(f"Arabic asset validation: only {len(ui_assets)} UI assets were generated")

required_ui_assets = {
    "AR_ui_search_hint.bmp",
    "AR_ui_search_query_active.bmp",
    "AR_ui_no_verified_apps.bmp",
    "AR_ui_apps_firmware_note.bmp",
    "AR_ui_no_titles_found.bmp",
    "AR_ui_search_or_connection_note.bmp",
    "AR_ui_page_label.bmp",
    "AR_ui_footer_select.bmp",
    "AR_ui_footer_back.bmp",
    "AR_ui_footer_search.bmp",
    "AR_ui_footer_filter.bmp",
    "AR_ui_footer_tabs.bmp",
}
missing_ui = sorted(name for name in required_ui_assets if not (assets_dir / name).is_file())
if missing_ui:
    raise SystemExit("Arabic asset validation: missing required UI assets: " + ", ".join(missing_ui))

for filename, dimensions in expected.items():
    path = assets_dir / filename
    if not path.is_file() or path.stat().st_size < 1000:
        raise SystemExit(f"Arabic asset validation: missing or undersized {filename}")
    with Image.open(path) as image:
        if image.format != "BMP" or image.mode != "RGB" or image.size != dimensions:
            raise SystemExit(
                f"Arabic asset validation: invalid {filename}: "
                f"format={image.format}, mode={image.mode}, size={image.size}"
            )
        if image.getbbox() is None:
            raise SystemExit(f"Arabic asset validation: blank image {filename}")

for path in ui_assets:
    if path.stat().st_size < 1000:
        raise SystemExit(f"Arabic asset validation: undersized UI image {path.name}")
    with Image.open(path) as image:
        if image.format != "BMP" or image.mode != "RGB" or image.width <= 0 or image.height <= 0:
            raise SystemExit(f"Arabic asset validation: invalid UI image {path.name}")
        if image.getbbox() is None:
            raise SystemExit(f"Arabic asset validation: blank UI image {path.name}")

reshaper = ArabicReshaper(configuration={
    "delete_harakat": False,
    "shift_harakat_position": True,
    "support_ligatures": True,
})
sample = "مُكتبة حَشوة — Hashwa Store / GTA V (1.50)"
displayed = get_display(reshaper.reshape(sample))
required_marks = [ch for ch in sample if unicodedata.category(ch) == "Mn"]
if not required_marks or any(mark not in displayed for mark in required_marks):
    raise SystemExit("Arabic asset validation: Arabic diacritics were lost during shaping")
for token in ("Hashwa Store", "GTA V", "1.50"):
    if token not in displayed:
        raise SystemExit(f"Arabic asset validation: mixed-direction token lost: {token}")

print(
    f"Arabic asset validation passed: {len(items)} catalogue entries, "
    f"{len(expected)} required per-entry images, {len(ui_assets)} UI images; "
    "BMP dimensions/modes, non-empty pixels, diacritics and mixed text verified"
)
