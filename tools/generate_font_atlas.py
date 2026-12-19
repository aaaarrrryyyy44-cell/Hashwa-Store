#!/usr/bin/env python3
"""Generate an anti-aliased glyph atlas for ASCII and Arabic Unicode glyphs."""
import glob, os, sys
from PIL import Image, ImageDraw, ImageFont
if len(sys.argv)!=2: raise SystemExit("usage: generate_font_atlas.py output_dir")
out=sys.argv[1]; os.makedirs(out,exist_ok=True)
candidates=(glob.glob("/usr/share/fonts/**/*NotoSansArabic-Bold.ttf",recursive=True)+glob.glob("/usr/share/fonts/**/*NotoSansArabic-Regular.ttf",recursive=True)+glob.glob("/usr/share/fonts/**/*NotoSans-Bold.ttf",recursive=True)+glob.glob("/usr/share/fonts/**/*NotoSans-Regular.ttf",recursive=True)+glob.glob("/usr/share/fonts/**/*DejaVuSans.ttf",recursive=True))
if not candidates: raise SystemExit("No Arabic-capable font found; install fonts-noto-core")
font=ImageFont.truetype(candidates[0],23)
codepoints=list(range(32,127))+list(range(0x0621,0x064B))+list(range(0x064B,0x0660))+list(range(0xFE70,0xFF00))
cw,ch,cols=24,32,16; rows=(len(codepoints)+cols-1)//cols
atlas=Image.new("RGB",(cols*cw,rows*ch),(0,0,0)); draw=ImageDraw.Draw(atlas)
for index,cp in enumerate(codepoints):
    box=draw.textbbox((0,0),chr(cp),font=font); w,h=box[2]-box[0],box[3]-box[1]
    x=(index%cols)*cw+(cw-w)//2-box[0]; y=(index//cols)*ch+(ch-h)//2-box[1]
    draw.text((x,y),chr(cp),font=font,fill=(255,255,255))
atlas.save(os.path.join(out,"font_atlas.bmp"),format="BMP")
print("Generated glyph atlas:",atlas.size,"glyphs:",len(codepoints),"font:",candidates[0])
