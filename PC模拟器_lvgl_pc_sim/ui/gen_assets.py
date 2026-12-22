#!/usr/bin/env python3
"""生成 LVGL 界面资源：精简中文字库 + 背景图 RGB565 数组。

不依赖 lv_font_conv，仅用本地 PIL。生成的 C 文件可直接用于模拟器和 F103。
用法：python ui/gen_assets.py（在工程根目录执行）
"""

import os
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)

# 界面用到的中文（去重后约 60 字）+ 度符号；ASCII 全量
CN_TEXT = (
    "周星期一二三四五六日月出落高低返回最未来"
    "晴多云阴小雨中雨大雨雷阵雪雾霾"
    "温度湿度光照风扇灯光开关"
    "联网在线离线天气时钟数据来源"
    "当前空气质量优良好设定阈值报警环境静音已本地"
    "°"  # 度数符号
)
CN_CHARS = sorted(set(c for c in CN_TEXT if ord(c) > 127) - {" "})
ALL_CHARS = [chr(c) for c in range(0x20, 0x7F)] + CN_CHARS
ALL_CHARS = sorted(set(ALL_CHARS))

FONT_PATH = "C:/Windows/Fonts/simhei.ttf"
FONT_SIZE = 20
BPP = 4

# 背景原图放在仓库内 assets/ 下；文件名可自行替换
PNG_PATH = os.path.join(ROOT, "assets", "bg_cycling.png")


def gen_font():
    font = ImageFont.truetype(FONT_PATH, FONT_SIZE)
    ascent, descent = font.getmetrics()
    line_height = ascent + descent
    base_line = descent

    bitmap = bytearray()
    glyphs = [(0, 0, 0, 0, 0, 0)]  # gid 0 保留：LVGL 用 0 表示找不到字形

    for ch in ALL_CHARS:
        x0, y0, x1, y1 = font.getbbox(ch, anchor="ls")
        w, h = x1 - x0, y1 - y0
        adv = int(font.getlength(ch) * 16 + 0.5)

        if w <= 0 or h <= 0:  # 空格等无位图字形
            glyphs.append((len(bitmap), adv, 0, 0, 0, 0))
            continue

        img = Image.new("L", (w, h), 0)
        ImageDraw.Draw(img).text((-x0, -y0), ch, font=font, fill=255, anchor="ls")

        idx = len(bitmap)
        row_bytes = (w + 1) // 2
        for y in range(h):
            row = bytearray()
            for x in range(0, w, 2):
                p0 = img.getpixel((x, y)) >> 4
                p1 = img.getpixel((x + 1, y)) >> 4 if x + 1 < w else 0
                row.append((p0 << 4) | p1)
            bitmap.extend(row)
            assert len(bitmap) - idx == (y + 1) * row_bytes

        ofs_x = x0
        # LVGL 的 ofs_y 是字形底边相对基线的偏移取负（画在基线以上为负、压在基线上为 0），
        # 用 -(y0+h) 即 -y1，保证字形顶部落到 ascent+y0，不会顶出行高被裁掉
        ofs_y = -y1
        glyphs.append((idx, adv, w, h, ofs_x, ofs_y))

    lo = ord(ALL_CHARS[0])
    hi = ord(ALL_CHARS[-1])
    unicode_list = [ord(c) - lo for c in ALL_CHARS]

    out = []
    out.append("/* 自动生成：精简中文字库 4bpp，请勿手改。重新生成见 ui/gen_assets.py */")
    out.append('#include "lvgl.h"')
    out.append("")
    out.append("static const uint8_t glyph_bitmap[] = {")
    for i in range(0, len(bitmap), 16):
        out.append("    " + ", ".join("0x%02x" % b for b in bitmap[i:i + 16]) + ",")
    out.append("};")
    out.append("")
    out.append("static const lv_font_fmt_txt_glyph_dsc_t glyph_dsc[] = {")
    for g in glyphs:
        out.append("    {%d, %d, %d, %d, %d, %d}," % g)
    out.append("};")
    out.append("")
    out.append("static const uint16_t unicode_list[] = {")
    for i in range(0, len(unicode_list), 12):
        out.append("    " + ", ".join(str(v) for v in unicode_list[i:i + 12]) + ",")
    out.append("};")
    out.append("")
    out.append("static const lv_font_fmt_txt_cmap_t cmaps[] = {")
    out.append("    {%d, %d, 1, unicode_list, NULL, %d, LV_FONT_FMT_TXT_CMAP_SPARSE_TINY},"
               % (lo, hi - lo, len(unicode_list)))
    out.append("};")
    out.append("")
    out.append("static lv_font_fmt_txt_glyph_cache_t cache;")
    out.append("static const lv_font_fmt_txt_dsc_t font_dsc = {")
    out.append("    glyph_bitmap, glyph_dsc, cmaps, NULL, 0, 1, %d, 0, 0, &cache" % BPP)
    out.append("};")
    out.append("")
    out.append("const lv_font_t lv_font_cn_%d = {" % FONT_SIZE)
    out.append("    lv_font_get_glyph_dsc_fmt_txt, lv_font_get_bitmap_fmt_txt,")
    out.append("    %d, %d, LV_FONT_SUBPX_NONE, -2, 1, &font_dsc" % (line_height, base_line))
    out.append("};")
    out.append("")

    path = os.path.join(HERE, "lv_font_cn_%d.c" % FONT_SIZE)
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print("字体 %s：%d 字形，%d 字节位图，行高 %d" %
          (os.path.basename(path), len(glyphs), len(bitmap), line_height))


def gen_bg():
    im = Image.open(PNG_PATH).convert("RGB")
    # 居中裁剪到 4:3，再缩放到 320x240
    target_ratio = 320 / 240
    if im.width / im.height > target_ratio:
        nw = int(im.height * target_ratio)
        left = (im.width - nw) // 2
        im = im.crop((left, 0, left + nw, im.height))
    else:
        nh = int(im.width / target_ratio)
        top = (im.height - nh) // 2
        im = im.crop((0, top, im.width, top + nh))
    im = im.resize((320, 240), Image.LANCZOS)

    data = bytearray()
    for y in range(240):
        for x in range(320):
            r, g, b = im.getpixel((x, y))
            v = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
            data.append(v & 0xFF)
            data.append(v >> 8)

    out = []
    out.append("/* 自动生成：背景图 320x240 RGB565，请勿手改。重新生成见 ui/gen_assets.py */")
    out.append('#include "lvgl.h"')
    out.append("")
    out.append("static const uint8_t bg_map[] = {")
    for i in range(0, len(data), 16):
        out.append("    " + ", ".join("0x%02x" % b for b in data[i:i + 16]) + ",")
    out.append("};")
    out.append("")
    out.append("const lv_img_dsc_t ui_bg_cycling = {")
    out.append("    {LV_IMG_CF_TRUE_COLOR, 0, 0, 320, 240},")
    out.append("    sizeof(bg_map), bg_map")
    out.append("};")
    out.append("")

    path = os.path.join(HERE, "ui_bg.c")
    with open(path, "w", encoding="utf-8") as f:
        f.write("\n".join(out))
    print("背景 %s：%d 字节" % (os.path.basename(path), len(data)))


if __name__ == "__main__":
    gen_font()
    gen_bg()
