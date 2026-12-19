#!/usr/bin/env python3
"""Build compact, pre-shaped Arabic text bitmaps for the native SDL2 PS4 UI."""
import glob, json, os, sys, hashlib
import arabic_reshaper
from bidi.algorithm import get_display
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageEnhance

if len(sys.argv) != 3:
    raise SystemExit("usage: generate_arabic_assets.py games.json output_dir")
source_path, output_dir = sys.argv[1], sys.argv[2]
os.makedirs(output_dir, exist_ok=True)
with open(source_path, encoding="utf-8") as stream:
    catalogue = json.load(stream)
font_candidates = (
    glob.glob("/usr/share/fonts/**/*NotoSansArabic-Bold.ttf", recursive=True)
    + glob.glob("/usr/share/fonts/**/*NotoSansArabic-SemiBold.ttf", recursive=True)
    + glob.glob("/usr/share/fonts/**/*NotoSansArabic-Regular.ttf", recursive=True)
    + glob.glob("/usr/share/fonts/**/*NotoNaskhArabic-Regular.ttf", recursive=True)
    + glob.glob("/usr/share/fonts/**/*DejaVuSans.ttf", recursive=True)
)
if not font_candidates:
    raise SystemExit("No Arabic-capable font found; install fonts-noto-core")
font_path = font_candidates[0]

def shaped(text):
    text = str(text or "").strip()
    return get_display(arabic_reshaper.reshape(text)) if text else ""

def wrapped(text, font, max_width, max_lines):
    words = str(text or "").split()
    lines, current = [], ""
    for word in words:
        candidate = (current + " " + word).strip()
        if current and font.getlength(shaped(candidate)) > max_width:
            lines.append(current)
            current = word
            if len(lines) >= max_lines:
                break
        else:
            current = candidate
    if current and len(lines) < max_lines:
        lines.append(current)
    return lines

def save_text(name, text, width, height, size, max_lines=1):
    image = Image.new("RGB", (width, height), (0, 0, 0))
    draw = ImageDraw.Draw(image)
    font = ImageFont.truetype(font_path, size)
    lines = wrapped(text, font, width - 28, max_lines)
    line_height = size + 9
    y = max(4, (height - len(lines) * line_height) // 2)
    for line in lines:
        draw.text((width - 14, y), shaped(line), font=font, fill=(255, 255, 255), anchor="ra")
        y += line_height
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
    title_font = ImageFont.truetype(font_path, 20)
    small_font = ImageFont.truetype(font_path, 12)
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
    "cat_all":"الكل", "cat_action":"أكشن", "cat_adventure":"مغامرات", "cat_rpg":"تقمص أدوار",
    "cat_shooter":"تصويب", "cat_horror":"رعب", "cat_sports":"رياضة", "cat_racing":"سباقات",
    "cat_strategy":"استراتيجية", "cat_survival":"بقاء", "cat_platformer":"منصات", "cat_other":"أخرى",
    "r3_next":"التالي", "no_apps":"لا توجد تطبيقات متوافقة مع إصدار النظام", "no_titles":"لا توجد ألعاب مطابقة",
    "check_connection":"تحقق من البحث أو اتصال الإنترنت", "catalogue_only":"مدخل في الفهرس فقط",
    "source_unverified":"رابط الحزمة غير متحقق", "page":"صفحة", "of":"من",
    "server_online":"الخادم متصل", "offline_cache":"غير متصل / نسخة مخزنة",
    "download_manager":"مدير التنزيلات", "transfer_status":"حالة نقل الحزمة / فحص الملف",
    "downloaded_packages":"الحزم التي اكتمل تنزيلها", "no_completed_packages":"لا توجد ملفات حزم مكتملة",
    "settings_label_cover":"حجم غلاف اللعبة", "settings_label_theme":"لون الواجهة",
    "settings_label_confirm":"زر التأكيد", "settings_label_sound":"صوت الواجهة", "settings_label_language":"لغة الواجهة",
    "settings_cover_value_small":"صغير", "settings_cover_value_medium":"متوسط", "settings_cover_value_large":"كبير",
    "settings_confirm_circle":"دائرة للتأكيد", "settings_confirm_cross":"إكس للتأكيد",
    "settings_sound_on":"الصوت يعمل", "settings_sound_off":"الصوت متوقف",
    "settings_language_ar":"العربية / من اليمين لليسار", "settings_language_en":"الإنجليزية / من اليسار لليمين",
    "tab_games":"الألعاب", "tab_apps":"التطبيقات", "tab_downloads":"التنزيلات",
    "tab_settings":"الإعدادات", "search_title":"ابحث باسم اللعبة أو التطبيق أو الرمز", "search_hint":"اضغط OPTIONS لفتح البحث", "search_note":"× اختيار   ○ حذف   OPTIONS إنهاء البحث", "settings_title":"إعدادات المكتبة",
    "settings_language":"لغة الواجهة: العربية", "settings_theme":"تغيير لون الواجهة",
    "settings_cover":"حجم أغلفة الألعاب",
    "settings_controls":"يمين ويسار: تغيير الحجم   مثلث: اللغة   مربع: اللون",
    "downloads_title":"ملفات الحزم التي تم تنزيلها", "downloads_empty":"لا توجد حزم تم تنزيلها بعد",
    "downloads_path":"مسار الحفظ: /data/HashwaStore/downloads",
    "downloads_note":"يبدأ التثبيت عبر مثبت النظام وتظهر حالته في إشعارات البلايستيشن",
    "action_app":"تنزيل وتثبيت التطبيق", "action_base":"تنزيل وتثبيت اللعبة الأساسية",
    "action_update":"تنزيل وتثبيت تحديث اللعبة", "action_dlc":"تنزيل وتثبيت الإضافات",
    "available":"الرابط متوفر", "not_listed":"لا يوجد رابط",
    "footer_select":"× تحديد", "footer_back":"○ رجوع", "footer_tabs":"L1 / R1 الأقسام", "status_ready":"جاهز", "status_downloading":"جارٍ التنزيل", "status_downloaded":"اكتمل التنزيل", "status_failed":"تعذر إكمال العملية", "status_installing":"بدأ التثبيت عبر النظام", "status_unavailable":"لا يوجد رابط تنزيل", "status_busy":"يوجد تنزيل جارٍ بالفعل",
}
for key, value in labels.items():
    if key.startswith("tab_"):
        save_text("AR_ui_" + key, value, 300, 72, 32, 1)
    elif key.startswith("footer_") or key in ("available", "not_listed"):
        save_text("AR_ui_" + key, value, 400, 72, 30, 1)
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
    save_text("AR_" + item_id + "_title", title, 900, 72, 36, 1)
    save_text("AR_" + item_id + "_cardtitle", title, 300, 90, 32, 2)
    save_text("AR_" + item_id + "_info", info, 900, 150, 25, 3)
    save_text("AR_" + item_id + "_description", description, 900, 150, 25, 3)
print("Arabic bitmap assets generated for", len(items), "catalogue entries")
