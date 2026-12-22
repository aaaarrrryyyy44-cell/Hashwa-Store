#!/usr/bin/env python3
"""Verify that the catalogue's FreeSki test entry serves a real PS4 PKG."""
import json
import re
import sys
import urllib.request
import http.cookiejar

catalog = json.load(open(sys.argv[1], encoding="utf-8"))
items = catalog.get("games", [])
demo = next((item for item in items if item.get("id") == "HSG201"), None)
if not demo:
    raise SystemExit("Demo package validation: HSG201 (FreeSki) is missing")
if demo.get("item_type") != "game" or not demo.get("base_pkg_url"):
    raise SystemExit("Demo package validation: FreeSki must be a downloadable game")

url = demo["base_pkg_url"]
cookies = http.cookiejar.CookieJar()
opener = urllib.request.build_opener(urllib.request.HTTPCookieProcessor(cookies))
headers = {"User-Agent": "Mozilla/5.0 HashwaStore-PKG-Validator/1.0"}

def open_url(target):
    return opener.open(urllib.request.Request(target, headers=headers), timeout=90)

response = open_url(url)
prefix = response.read(4)
if prefix != b"\x7fCNT":
    body = prefix + response.read(2 * 1024 * 1024)
    html = body.decode("utf-8", errors="ignore")
    token = re.search(r"[?&]confirm=([0-9A-Za-z_-]+)", html)
    if not token:
        token = next((re.search(r"([0-9A-Za-z_-]+)", cookie.value)
                      for cookie in cookies if cookie.name.startswith("download_warning")
                      and re.search(r"([0-9A-Za-z_-]+)", cookie.value)), None)
    if token and "drive.google.com" in response.geturl():
        response.close()
        match = re.search(r"[?&]id=([^&]+)", url)
        if not match:
            raise SystemExit("Demo package validation: cannot recover Google Drive file ID")
        confirmed = "https://drive.usercontent.google.com/download?id=" + match.group(1) + "&export=download&confirm=" + token.group(1)
        response = open_url(confirmed)
        prefix = response.read(4)
    if prefix != b"\x7fCNT":
        status = getattr(response, "status", "unknown")
        content_type = response.headers.get("Content-Type")
        final_url = response.geturl()
        title_match = re.search(r"<title[^>]*>(.*?)</title>", html, re.I | re.S)
        page_title = re.sub(r"\\s+", " ", title_match.group(1)).strip() if title_match else "unknown"
        text_excerpt = re.sub(r"\\s+", " ", re.sub(r"<[^>]+>", " ", html))[:220]
        response.close()
        raise SystemExit(
            "Demo package validation: FreeSki URL did not return a PS4 PKG "
            f"(HTTP {status}, content-type={content_type}, title={page_title}, "
            f"final-url={final_url}, page={text_excerpt})"
        )

total = 4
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
