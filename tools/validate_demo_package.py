#!/usr/bin/env python3
"""Verify that the catalogue's FreeSki test entry serves a real PS4 PKG."""
import http.cookiejar
import html
import json
import re
import sys
import urllib.parse
import urllib.request
from html.parser import HTMLParser

class HiddenFields(HTMLParser):
    def __init__(self):
        super().__init__()
        self.fields = {}
    def handle_starttag(self, tag, attrs):
        if tag.lower() == "input":
            values = dict(attrs)
            name = values.get("name", "")
            if name:
                self.fields[name] = values.get("value", "")

catalog = json.load(open(sys.argv[1], encoding="utf-8"))
demo = next((item for item in catalog.get("games", []) if item.get("id") == "HSG201"), None)
if not demo or demo.get("item_type") != "game" or not demo.get("base_pkg_url"):
    raise SystemExit("Demo package validation: HSG201 (FreeSki) is missing or has no PKG URL")

url = demo["base_pkg_url"]
match = re.search(r"[?&]id=([^&]+)", url)
file_id = match.group(1) if match else ""
cookies = http.cookiejar.CookieJar()
opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(cookies))
headers = {"User-Agent": "Mozilla/5.0 HashwaStore-PKG-Validator/1.0"}
attempts = [url]
if file_id:
    attempts += [
        "https://drive.usercontent.google.com/download?id=" + file_id + "&export=download",
        "https://drive.google.com/uc?export=download&confirm=t&id=" + file_id,
    ]

last_diagnostic = "no response"
response = None
for attempt in attempts:
    try:
        candidate = opener.open(urllib.request.Request(attempt, headers=headers), timeout=90)
        prefix = candidate.read(4)
        if prefix == b"\x7fCNT":
            candidate.close()
            response = opener.open(urllib.request.Request(attempt, headers=headers), timeout=90)
            break

        body = prefix + candidate.read(2 * 1024 * 1024)
        page = body.decode("utf-8", errors="ignore")
        decoded = html.unescape(page)
        fields = HiddenFields()
        fields.feed(decoded)
        confirm = fields.fields.get("confirm", "")
        uuid = fields.fields.get("uuid", "")
        if not confirm:
            token = re.search(r"confirm=([A-Za-z0-9_-]+)", decoded)
            confirm = token.group(1) if token else ""
        if not confirm:
            for cookie in cookies:
                if cookie.name.startswith("download_warning"):
                    confirm = cookie.value
                    break

        title_match = re.search(r"<title[^>]*>(.*?)</title>", page, re.I | re.S)
        page_title = re.sub(r"\s+", " ", title_match.group(1)).strip() if title_match else "unknown"
        excerpt = re.sub(r"\s+", " ", re.sub(r"<[^>]+>", " ", page))[:180]
        last_diagnostic = (
            f"{candidate.geturl()} | {candidate.headers.get('Content-Type')} | "
            f"{page_title} | {excerpt}"
        )
        candidate.close()

        if confirm and file_id:
            query = {"id": file_id, "export": "download", "confirm": confirm}
            if uuid:
                query["uuid"] = uuid
            confirmed = "https://drive.usercontent.google.com/download?" + urllib.parse.urlencode(query)
            candidate = opener.open(urllib.request.Request(confirmed, headers=headers), timeout=90)
            if candidate.read(4) == b"\x7fCNT":
                candidate.close()
                response = opener.open(urllib.request.Request(confirmed, headers=headers), timeout=90)
                break
            candidate.close()
    except Exception as exc:
        last_diagnostic = str(exc)

if response is None:
    raise SystemExit("Demo package validation: FreeSki URL did not return a PS4 PKG: " + last_diagnostic)

total = 0
while True:
    chunk = response.read(1024 * 1024)
    if not chunk:
        break
    total += len(chunk)
    if total > 2 * 1024 * 1024 * 1024:
        response.close()
        raise SystemExit("Demo package validation: unreasonable package size")
length = response.headers.get("Content-Length")
response.close()
if total < 4096:
    raise SystemExit(f"Demo package validation: package is too small ({total} bytes)")
if length and int(length) != total:
    raise SystemExit(f"Demo package validation: truncated response ({total}/{length} bytes)")
print(f"Demo package validation passed: FreeSki is a PS4 PKG ({total} bytes)")
