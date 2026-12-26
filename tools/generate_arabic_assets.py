#!/usr/bin/env python3
"""Build compact, pre-shaped Arabic text bitmaps for the native SDL2 PS4 UI."""
import glob, json, os, sys, hashlib
from arabic_reshaper import ArabicReshaper
from bidi.algorithm import get_display
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageEnhance

if len(sys.argv) != 3:
    raise SystemExit("usage: generate_arabic_assets.py games.json output_dir")
source_path, output_dir = sys.argv[1], sys.argv[2]
os.makedirs(output_dir, exist_ok=True)
with open(source_path, encoding="utf-8") as stream:
    catalogue = json.load(stream)
# Prefer the Noto Sans Arabic regular/medium family for UI copy.  Bold is
# reserved for headings so the interface does not mix arbitrary font weights.
font_files = glob.glob("/usr/share/fonts/**/*NotoSansArabic-*.ttf", recursive=True)
font_files += glob.glob("/usr/share/fonts/**/*NotoNaskhArabic-*.ttf", recursive=True)
font_files += glob.glob("/usr/share/fonts/**/*DejaVuSans.ttf", recursive=True)

def find_font(*names):
    for name in names:
        for path in font_files:
            if os.path.basename(path).lower() == name.lower():
                return path
    return None

regular_font = find_font("NotoSansArabic-Regular.ttf", "NotoNaskhArabic-Regular.ttf", "DejaVuSans.ttf")
if not regular_font:
    raise SystemExit("No Arabic-capable font found; install fonts-noto-core")
medium_font = find_font("NotoSansArabic-Medium.ttf", "NotoSansArabic-SemiBold.ttf") or regular_font
semibold_font = find_font("NotoSansArabic-SemiBold.ttf", "NotoSansArabic-Bold.ttf") or medium_font
bold_font = find_font("NotoSansArabic-Bold.ttf") or semibold_font

# Keep tashkeel and correctly position marks when the text is reshaped.
reshaper = ArabicReshaper(configuration={
    "delete_harakat": False,
    "shift_harakat_position": True,
    "support_ligatures": True,
})

def font_for(size, weight="regular"):
    paths = {"regular": regular_font, "medium": medium_font,
             "semibold": semibold_font, "bold": bold_font}
    return ImageFont.truetype(paths.get(weight, regular_font), size)

def shaped(text):
    text = str(text or "").strip()
    return get_display(reshaper.reshape(text)) if text else ""

def text_width(text, font):
    return font.getlength(shaped(text))

def fit_ellipsis(text, font, max_width):
    text = str(text or "")
    suffix = "…"
    while text and text_width(text + suffix, font) > max_width:
        text = text[:-1]
    return (text + suffix) if text else suffix

def wrapped(text, font, max_width, max_lines):
    # Preserve intentional paragraphs while wrapping on word boundaries.
    words = str(text or "").replace("\\r", "").split()
    lines, current, overflow = [], "", False
    for word in words:
        candidate = (current + " " + word).strip()
        if current and text_width(candidate, font) > max_width:
            lines.append(current)
            current = word
            if len(lines) >= max_lines:
                overflow = True
                break
        else:
            current = candidate
    if current and len(lines) < max_lines:
        lines.append(current)
    elif current:
        overflow = True
    if overflow and lines:
        lines[-1] = fit_ellipsis(lines[-1], font, max_width)
    # A single unbroken title must never be allowed to paint outside its box.
    return [fit_ellipsis(line, font, max_width) if text_width(line, font) > max_width else line
            for line in lines[:max_lines]]

def save_text(name, text, width, height, size, max_lines=1, weight="regular"):
    image = Image.new("RGB", (width, height), (0, 0, 0))
    draw = ImageDraw.Draw(image)
    font = font_for(size, weight)
    lines = wrapped(text, font, width - 28, max_lines)
    line_height = max(size + 8, int(size * 1.32))
    total_height = len(lines) * line_height
    center_y = (height - total_height) / 2 + line_height / 2
    for line in lines:
        rendered = shaped(line)
        bounds = font.getbbox(rendered, anchor="ra")
        anchor_y = center_y - (bounds[1] + bounds[3]) / 2
        draw.text((width - 14, anchor_y), rendered, font=font,
                  fill=(255, 255, 255), anchor="ra", stroke_width=0)
        center_y += line_height
    image.save(os.path.join(output_dir, name + ".bmp"), format="BMP")


def make_fallback_poster(item, item_id):
    category = str(item.get("category", "PlayStation")).strip()
    digest = hashlib.sha256((item_id + category).encode("utf-8")).digest()
    c1 = (8 + digest[0] // 5, 12 + digest[1] // 5, 28 + digest[2] // 5)
    c2 = (20 + digest[3] // 3, 25 + digest[4] // 3, 55 + digest[5] // 3)
    image = Image.new("RGB", (256, 360))
    draw = ImageDraw.Draw(image)
    for y in range(360):
        t = y / 359.0
        color = tuple(int(c1[i] * (1 - t) + c2[i] * t) for i in range(3))
        draw.line((0, y, 255, y), fill=color)
    overlay = Image.new("RGBA", image.size, (0, 0, 0, 0))
    od = ImageDraw.Draw(overlay)
    accent = (60 + digest[6] // 2, 70 + digest[7] // 2, 160 + digest[8] // 3, 110)
    od.ellipse((95, 35, 310, 250), outline=accent, width=7)
    od.ellipse((-100, 120, 150, 370), outline=(accent[0], accent[1], accent[2], 75), width=10)
    od.polygon([(0, 0), (256, 0), (256, 100), (0, 245)], fill=(accent[0], accent[1], accent[2], 28))
    od.line((0, 275, 256, 145), fill=(accent[0], accent[1], accent[2], 180), width=3)
    image = Image.alpha_composite(image.convert("RGBA"), overlay).convert("RGB")
    draw = ImageDraw.Draw(image)
    title_font = font_for(20, "semibold")
    small_font = font_for(12, "regular")
    title_ar = item.get("title_ar") or item.get("title_en") or item_id
    title_lines = wrapped(title_ar, title_font, 226, 4)
    y = 220 if len(title_lines) <= 2 else 190
    draw.rounded_rectangle((12, y - 12, 244, 344), radius=10, fill=(3, 7, 18))
    for line in title_lines:
        draw.text((232, y), shaped(line), font=title_font, fill=(245, 248, 255), anchor="ra")
        y += 27
    draw.text((20, 18), "HASHWA  •  PLAYSTATION", font=small_font, fill=(150, 210, 245))
    draw.text((20, 334), category[:26], font=small_font, fill=(135, 175, 215))
    image.save(os.path.join(output_dir, item_id + ".bmp"), format="BMP")

labels = {
    "tab_games":"الألعاب", "tab_apps":"التطبيقات", "tab_downloads":"التنزيلات",
    "tab_settings":"الإعدادات", "search_title":"ابحث باسم اللعبة أو التطبيق أو الرمز", "search_hint":"△ افتح البحث", "search_query_active":"تم تطبيق البحث العربي", "search_note":"× اختيار   ○ حذف   OPTIONS إنهاء البحث", "settings_title":"إعدادات المكتبة", "no_verified_apps":"لا توجد تطبيقات موثقة متاحة", "apps_firmware_note":"تُعرض التطبيقات المتوافقة مع النظام فقط", "no_titles_found":"لم يتم العثور على ألعاب", "search_or_connection_note":"تحقق من البحث أو اتصال الإنترنت", "page_label":"الصفحة",
    "settings_language":"لغة الواجهة", "settings_theme":"لون الواجهة",
    "settings_cover":"حجم أغلفة الألعاب",
    "settings_controls":"يمين ويسار: اختيار الإعداد   أعلى وأسفل: تغيير القيمة",
    "downloads_title":"ملفات الحزم التي تم تنزيلها", "downloads_empty":"لا توجد حزم تم تنزيلها بعد",
    "downloads_path":"مسار الحفظ: /data/HashwaStore/downloads",
    "downloads_note":"يبدأ التثبيت عبر مثبت النظام وتظهر حالته في إشعارات البلايستيشن",
    "action_app":"تنزيل وتثبيت التطبيق", "action_base":"تنزيل وتثبيت اللعبة الأساسية",
    "action_update":"تنزيل وتثبيت تحديث اللعبة", "action_dlc":"تنزيل وتثبيت الإضافات",
    "available":"الرابط متوفر", "not_listed":"لا يوجد رابط", "card_details":"× عرض التفاصيل",
    "footer_select":"× تحديد", "footer_back":"○ رجوع", "footer_tabs":"L1 / R1 الأقسام", "footer_search":"△ بحث", "footer_filter":"□ الألعاب القابلة للتنزيل", "status_ready":"جاهز", "status_downloading":"جارٍ التنزيل", "status_downloaded":"اكتمل التنزيل", "status_failed":"تعذر إكمال العملية", "status_installing":"بدأ التثبيت عبر النظام", "status_unavailable":"لا يوجد رابط تنزيل", "status_busy":"يوجد تنزيل جارٍ بالفعل",
}
# Compact, consistently weighted values used by the three horizontal settings cards.
setting_values = {
    "value_cover_small": "صغير", "value_cover_medium": "متوسط", "value_cover_large": "كبير",
    "value_language_ar": "العربية", "value_language_en": "English",
    "value_theme_0": "أزرق بلايستيشن", "value_theme_1": "أحمر ناري",
    "value_theme_2": "بنفسجي ملكي", "value_theme_3": "أخضر زمردي",
    "value_theme_4": "ذهبي فاخر",
}
for key, value in setting_values.items():
    save_text("AR_ui_" + key, value, 420, 72, 30, 1, "semibold")

for key, value in labels.items():
    if key.startswith("tab_"):
        save_text("AR_ui_" + key, value, 300, 72, 32, 1)
    elif key.startswith("footer_") or key in ("available", "not_listed"):
        save_text("AR_ui_" + key, value, 400, 72, 30, 1)
    elif key == "page_label":
        save_text("AR_ui_" + key, value, 400, 72, 38, 1, "semibold")
    else:
        save_text("AR_ui_" + key, value, 900, 72, 34, 1)

items = catalogue.get("games", [])
for item in items:
    item_id = str(item.get("id", "")).strip()
    if not item_id:
        continue
    title = item.get("title_ar") or item.get("title_en") or item_id
    description = item.get("description") or ""
    if os.path.exists("/tmp/" + item_id + ".cover_fallback"):
        make_fallback_poster(item, item_id)
    cover_path = os.path.join(output_dir, item_id + ".bmp")
    with Image.open(cover_path) as cover:
        source = cover.convert("RGB")
        scale = max(320.0 / source.width, 180.0 / source.height)
        resized = source.resize((int(source.width * scale), int(source.height * scale)), Image.Resampling.LANCZOS)
        left = (resized.width - 320) // 2
        top = (resized.height - 180) // 2
        backdrop = resized.crop((left, top, left + 320, top + 180))
        backdrop = ImageEnhance.Brightness(backdrop).enhance(0.42).filter(ImageFilter.GaussianBlur(12))
        backdrop.save(os.path.join(output_dir, "BG_" + item_id + ".bmp"), format="BMP")
    info = "   •   ".join([
        "الإصدار " + str(item.get("version", "—")),
        "الحجم " + str(item.get("size", "—")),
        "التقييم " + str(item.get("rating", "—")),
        "اللاعبون " + str(item.get("players", "—")),
        "التصنيف " + str(item.get("category", "—")),
        "العمر " + str(item.get("age_rating", "—")),
    ])
    save_text("AR_" + item_id + "_title", title, 900, 72, 36, 1, "bold")
    save_text("AR_" + item_id + "_cardtitle", title, 300, 90, 32, 2, "semibold")
    card_info = "   •   ".join([
        "الإصدار " + str(item.get("version", "—")),
        "الحجم " + str(item.get("size", "—")),
        "التصنيف " + str(item.get("category", "—")),
    ])
    save_text("AR_" + item_id + "_cardinfo", card_info, 300, 220, 22, 4, "regular")
    save_text("AR_" + item_id + "_info", info, 900, 150, 25, 3, "regular")
    save_text("AR_" + item_id + "_description", description, 900, 150, 25, 3, "regular")
print("Arabic bitmap assets generated for", len(items), "catalogue entries")

# English UI glyph atlas, shared by the native renderer. Black is transparent.
latin = Image.new("RGB", (16 * 32, 6 * 48), (0, 0, 0))
latin_draw = ImageDraw.Draw(latin)
latin_font = ImageFont.truetype(regular_font, 30)
for code in range(32, 128):
    ch = chr(code)
    idx = code - 32
    x, y = (idx % 16) * 32, (idx // 16) * 48
    latin_draw.text((x + 16, y + 24), ch, font=latin_font,
                    fill=(255, 255, 255), anchor="mm")
latin.save(os.path.join(output_dir, "UI_latin.bmp"), format="BMP")
