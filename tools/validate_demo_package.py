#!/usr/bin/env python3
"""Verify that the catalogue's FreeSki test entry serves a real PS4 PKG."""
import http.cookiejar
import html
import json
import re
import sys
import urllib.parse
import urllib.request
def html_attribute(tag, attribute):
    lower = tag.lower()
    pos = 0
    while True:
        pos = lower.find(attribute, pos)
        if pos < 0:
            return ""
        cursor = pos + len(attribute)
        while cursor < len(tag) and tag[cursor].isspace():
            cursor += 1
        if cursor >= len(tag) or tag[cursor] != "=":
            pos = cursor
            continue
        cursor += 1
        while cursor < len(tag) and tag[cursor].isspace():
            cursor += 1
        if cursor >= len(tag) or tag[cursor] not in ('"', "'"):
            return ""
        quote = tag[cursor]
        cursor += 1
        finish = tag.find(quote, cursor)
        return "" if finish < 0 else tag[cursor:finish]

def html_input_value(document, name):
    pos = 0
    while True:
        pos = document.find("<input", pos)
        if pos < 0:
            return ""
        finish = document.find(">", pos)
        if finish < 0:
            return ""
        tag = document[pos:finish + 1]
        if html_attribute(tag, "name").lower() == name.lower():
            return html_attribute(tag, "value")
        pos = finish + 1

catalog = json.load(open(sys.argv[1], encoding="utf-8"))
demo = next((item for item in catalog.get("games", []) if item.get("id") == "HSG201"), None)
if not demo or demo.get("item_type") != "game" or not demo.get("base_pkg_url"):
    raise SystemExit("Demo package validation: HSG201 (FreeSki) is missing or has no PKG URL")

url = demo["base_pkg_url"]
match = re.search(r"[?&]id=([^&]+)", url)
file_id = match.group(1) if match else ""
cookies = http.cookiejar.CookieJar()
opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(cookies))
plain_opener = urllib.request.build_opener()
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
        confirm = html_input_value(decoded, "confirm")
        uuid = html_input_value(decoded, "uuid")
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
            request = urllib.request.Request(confirmed, headers=headers)
            candidate = plain_opener.open(request, timeout=90)
            if candidate.read(4) == b"\x7fCNT":
                candidate.close()
                response = plain_opener.open(urllib.request.Request(confirmed, headers=headers), timeout=90)
                print("Google Drive confirmation works without cookies")
                break
            candidate.close()
            candidate = opener.open(urllib.request.Request(confirmed, headers=headers), timeout=90)
            if candidate.read(4) == b"\x7fCNT":
                candidate.close()
                response = opener.open(urllib.request.Request(confirmed, headers=headers), timeout=90)
                print("Google Drive confirmation requires cookies")
                break
            candidate.close()
    except Exception as exc:
        last_diagnostic = str(exc)

if response is None:
    raise SystemExit("Demo package validation: FreeSki URL did not return a PS4 PKG: " + last_diagnostic)

header = response.read(0x438)
if len(header) != 0x438 or header[:4] != b"\x7fCNT":
    response.close()
    raise SystemExit("Demo package validation: invalid or truncated PS4 PKG header")
content_id = header[0x40:0x64].decode("ascii", errors="strict").rstrip("\x00")
expected_content_id = "IV0000-FSKI00001_00-FREESKI000000001"
if content_id != expected_content_id:
    response.close()
    raise SystemExit(f"Demo package validation: wrong package content ID ({content_id})")
pkg_size = int.from_bytes(header[0x430:0x438], "big")
total = len(header)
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
if total != pkg_size:
    raise SystemExit(f"Demo package validation: PKG header size mismatch ({total}/{pkg_size} bytes)")
if length and int(length) != total:
    raise SystemExit(f"Demo package validation: truncated response ({total}/{length} bytes)")
print(f"Demo package validation passed: FreeSki PKG {content_id} ({total} bytes)")
