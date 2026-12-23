#!/usr/bin/env python3
"""Render the six-state, 320x240 UI concept at 3x for review only.

The production UI is not changed by this script. It uses the same HarmonyOS Sans
SC fonts already present in the local xiaozhi project; the production firmware
will receive a small glyph-subset generated with LVGL's official lv_font_conv.
"""
from functools import lru_cache
from pathlib import Path
import sys

from PIL import Image, ImageDraw, ImageFont

try:
    import qrcode
except ImportError as exc:
    raise SystemExit("Install qrcode in the temporary PYTHONPATH to render the QR mockup") from exc

ROOT = Path(__file__).resolve().parent
FONT_DIR = Path("/Users/lian/Projects/xiaozhi-esp32/resources/fonts/d2")
FONT_REGULAR = FONT_DIR / "HarmonyOS_Sans_SC_Medium.ttf"
FONT_BOLD = FONT_DIR / "HarmonyOS_Sans_SC_Bold.ttf"
FONT_MONO = "/System/Library/Fonts/Menlo.ttc"

S = 3
W, H = 320, 240
BG = "#071321"
PANEL = "#0F2134"
PANEL2 = "#142A40"
BORDER = "#203D57"
LINE = "#173149"
TEXT = "#F3F8FF"
MUTED = "#94AEC6"
DIM = "#617D98"
TEAL = "#43D9C4"
GREEN = "#5AE5A5"
BLUE = "#66BEFF"
AMBER = "#FFC56B"
RED = "#FF8590"


def rgb(value):
    if isinstance(value, tuple):
        return value
    h = value.lstrip("#")
    return tuple(int(h[i:i + 2], 16) for i in (0, 2, 4))


def mix(a, b, amount):
    a, b = rgb(a), rgb(b)
    return tuple(round(a[i] * (1 - amount) + b[i] * amount) for i in range(3))


def brighten(color, amount):
    return mix(color, "#FFFFFF", amount)


@lru_cache(maxsize=256)
def font(kind, size):
    if kind == "bold":
        return ImageFont.truetype(str(FONT_BOLD), round(size * S))
    if kind == "mono":
        return ImageFont.truetype(FONT_MONO, round(size * S), index=0)
    if kind == "monob":
        return ImageFont.truetype(FONT_MONO, round(size * S), index=1)
    return ImageFont.truetype(str(FONT_REGULAR), round(size * S))


def rect(draw, x, y, w, h, r=0, fill=None, outline=None, width=1):
    box = [round(x * S), round(y * S), round((x + w) * S), round((y + h) * S)]
    draw.rounded_rectangle(box, radius=round(r * S), fill=fill, outline=outline,
                           width=max(1, round(width * S)) if outline else 0)


def line(draw, points, fill, width=1.5):
    draw.line([(round(x * S), round(y * S)) for x, y in points], fill=fill,
              width=max(1, round(width * S)), joint="curve")


def text(draw, x, y, value, size=13, kind="regular", fill=TEXT, anchor="la"):
    draw.text((round(x * S), round(y * S)), value, font=font(kind, size), fill=fill, anchor=anchor)


def text_width(draw, value, size=13, kind="regular"):
    return draw.textlength(value, font=font(kind, size)) / S


def circle(draw, cx, cy, r, fill=None, outline=None, width=1):
    box = [round((cx - r) * S), round((cy - r) * S), round((cx + r) * S), round((cy + r) * S)]
    draw.ellipse(box, fill=fill, outline=outline,
                 width=max(1, round(width * S)) if outline else 0)


def pill(draw, x, y, label, color, *, fill=None, dot=False, size=12, kind="bold",
         height=22, pad_x=9, border=None):
    width = text_width(draw, label, size, kind) + pad_x * 2 + (9 if dot else 0)
    rect(draw, x, y, width, height, height / 2, fill=fill or mix(BG, color, 0.16), outline=border)
    cursor = x + pad_x
    if dot:
        circle(draw, cursor + 2.5, y + height / 2, 2.5, fill=color)
        cursor += 9
    text(draw, cursor, y + (height - size) / 2 - 1, label, size, kind, color)
    return width


def header(draw, status="online"):
    # Brand: a simple 2x2 "bin grid" mark, not a bitmap asset.
    rect(draw, 10, 7, 20, 20, 5, fill=TEAL)
    for dx, dy in ((0, 0), (8, 0), (0, 8), (8, 8)):
        rect(draw, 14 + dx, 11 + dy, 5, 5, 1.2, fill=BG)
    text(draw, 38, 9, "智能元器件收纳盒", 14, "bold", TEXT)
    if status == "online":
        color, label = GREEN, "在线"
    elif status == "setup":
        color, label = AMBER, "配网中"
    else:
        color, label = RED, "离线"
    width = text_width(draw, label, 11, "bold") + 30
    x = W - 10 - width
    rect(draw, x, 7, width, 20, 10, fill=mix(BG, color, 0.15), outline=mix(BG, color, 0.42))
    circle(draw, x + 10, 17, 2.5, fill=color)
    text(draw, x + 17, 10, label, 11, "bold", color)
    draw.line([(0, 34 * S), (W * S, 34 * S)], fill=rgb(LINE), width=1 * S)


def make_canvas():
    img = Image.new("RGB", (W * S, H * S), rgb(BG))
    return img, ImageDraw.Draw(img)


def draw_wifi(draw, cx, cy, color, scale=1.0):
    # Wi-Fi fan with three arcs and a dot.
    for radius in (4, 8, 12):
        box = [round((cx - radius * scale) * S), round((cy - radius * scale) * S),
               round((cx + radius * scale) * S), round((cy + radius * scale) * S)]
        draw.arc(box, 225, 315, fill=color, width=max(1, round(1.7 * S)))
    circle(draw, cx, cy + 4.5 * scale, 1.6 * scale, fill=color)


def draw_phone(draw, x, y, color):
    rect(draw, x, y, 13, 21, 3, fill=None, outline=color, width=1.2)
    draw.line([(round((x + 4) * S), round((y + 17) * S)), (round((x + 9) * S), round((y + 17) * S))],
              fill=color, width=round(1.2 * S))


def draw_ring(draw, cx, cy, radius, color, start, end, width=2.0):
    box = [round((cx - radius) * S), round((cy - radius) * S), round((cx + radius) * S), round((cy + radius) * S)]
    draw.arc(box, start, end, fill=color, width=max(1, round(width * S)))


def screen_idle():
    img, draw = make_canvas()
    header(draw)
    pill(draw, 12, 45, "已就绪", GREEN, dot=True)
    text(draw, 12, 72, "等待找料", 30, "bold", TEXT)
    text(draw, 13, 113, "打开手机页面，输入想找的元器件", 13, "regular", MUTED)

    rect(draw, 12, 136, 296, 54, 12, fill=PANEL, outline=BORDER)
    draw_phone(draw, 28, 150, TEAL)
    text(draw, 53, 144, "手机端控制台", 11, "regular", MUTED)
    text(draw, 53, 158, "192.168.110.99", 18, "bold", TEAL)

    rect(draw, 12, 198, 142, 27, 9, fill=PANEL2, outline=LINE)
    text(draw, 24, 203, "库存", 11, "regular", MUTED)
    text(draw, 58, 200, "6 种", 15, "bold", TEXT)
    text(draw, 104, 203, "/ 42 件", 11, "regular", MUTED)
    rect(draw, 164, 198, 144, 27, 9, fill=PANEL2, outline=LINE)
    circle(draw, 179, 211.5, 2.5, fill=BLUE)
    text(draw, 188, 203, "AI 模型已配置", 11, "regular", MUTED)
    return img


def screen_searching():
    img, draw = make_canvas()
    header(draw)
    pill(draw, 12, 45, "正在找料", BLUE, dot=True)

    rect(draw, 12, 71, 296, 61, 12, fill=PANEL, outline=mix(BORDER, BLUE, 0.35))
    rect(draw, 24, 83, 3, 36, 1.5, fill=BLUE)
    text(draw, 35, 79, "你的问题", 10, "regular", MUTED)
    text(draw, 35, 96, "帮我找 STM32F103C8T6", 17, "bold", TEXT)

    # Friendly static loading mark; in firmware this becomes a tiny LVGL spinner.
    for i in range(8):
        ang = i * 45
        import math
        rx = 23 + 9 * math.cos(math.radians(ang))
        ry = 158 + 9 * math.sin(math.radians(ang))
        color = BLUE if i in (0, 1, 2, 3) else mix(BG, BLUE, 0.28)
        circle(draw, rx, ry, 2.1, fill=color)

    text(draw, 51, 143, "正在理解描述", 20, "bold", TEXT)
    text(draw, 51, 171, "模型匹配物料 id，设备核对本地库存", 12, "regular", MUTED)

    rect(draw, 12, 199, 296, 7, 3.5, fill=mix(BG, BLUE, 0.20))
    rect(draw, 12, 199, 184, 7, 3.5, fill=BLUE)
    circle(draw, 192, 202.5, 3.5, fill=brighten(BLUE, 0.55))
    text(draw, 160, 216, "通常需要 1–2 秒，请稍候", 12, "regular", MUTED, anchor="ma")
    return img


def screen_found():
    img, draw = make_canvas()
    header(draw)
    pill(draw, 12, 43, "已找到最佳匹配", GREEN, dot=True)
    text(draw, 308, 49, "1 个候选", 11, "regular", MUTED, anchor="ra")

    text(draw, 12, 72, "STM32F103C8T6", 24, "bold", TEXT)
    text(draw, 13, 103, "STM32F103C8T6 Blue Pill", 12, "regular", MUTED)

    # Big slot tile: the most important glance target.
    rect(draw, 12, 124, 99, 82, 14, fill=mix(PANEL, GREEN, 0.17), outline=mix(GREEN, BORDER, 0.46), width=1.2)
    text(draw, 25, 131, "格位", 12, "bold", mix(GREEN, TEXT, 0.25))
    text(draw, 24, 148, "A1", 42, "bold", "#FFFFFF")

    x = 124
    text(draw, x, 123, "封装", 10, "regular", MUTED)
    text(draw, x, 139, "LQFP-48", 18, "bold", TEXT)
    text(draw, 244, 123, "库存", 10, "regular", MUTED)
    text(draw, 244, 136, "5 件", 22, "bold", TEXT)
    text(draw, 246, 163, "最低 2", 10, "regular", MUTED)
    line(draw, [(124, 177), (309, 177)], LINE, 1)
    circle(draw, 128, 190.5, 2.5, fill=GREEN)
    text(draw, 136, 183, "灯带定位  #0", 12, "bold", GREEN)
    text(draw, 124, 198, "Cortex-M3 72MHz 64KB Flash", 10, "regular", DIM)

    # Footer: LAN console address + measured model time (both known at runtime).
    line(draw, [(12, 213), (308, 213)], LINE, 1)
    text(draw, 12, 217, "手机端  192.168.110.99", 10.5, "regular", TEAL)
    text(draw, 308, 217, "AI 1.2s", 10, "regular", MUTED, anchor="ra")
    return img


def screen_not_found():
    img, draw = make_canvas()
    header(draw)
    pill(draw, 12, 43, "没有匹配项", AMBER, dot=True)
    text(draw, 308, 49, "本地库存", 11, "regular", MUTED, anchor="ra")

    rect(draw, 128, 67, 64, 58, 15, fill=mix(PANEL, AMBER, 0.13), outline=mix(AMBER, BORDER, 0.50), width=1.2)
    circle(draw, 158, 92, 15, outline=AMBER, width=2.2)
    line(draw, [(169, 104), (181, 116)], AMBER, 3)
    text(draw, 158, 82, "?", 22, "bold", AMBER, anchor="ma")

    text(draw, 160, 138, "没有找到匹配物料", 24, "bold", TEXT, anchor="ma")
    text(draw, 160, 173, "“找 TPS61088 升压芯片”", 12, "regular", AMBER, anchor="ma")
    text(draw, 160, 196, "换个型号、封装或功能关键词再试试", 12, "regular", MUTED, anchor="ma")
    rect(draw, 52, 217, 216, 20, 10, fill=mix(BG, AMBER, 0.12), outline=mix(BG, AMBER, 0.33))
    text(draw, 160, 221, "可以到手机端补充库存", 10.5, "regular", AMBER, anchor="ma")
    return img


def screen_error():
    img, draw = make_canvas()
    header(draw, status="online")
    pill(draw, 12, 43, "AI 请求失败", RED, dot=True)
    text(draw, 308, 49, "找料未完成", 11, "regular", MUTED, anchor="ra")

    circle(draw, 160, 95, 30, fill=mix(PANEL, RED, 0.15), outline=mix(RED, BORDER, 0.48), width=1.5)
    circle(draw, 160, 80, 2.9, fill=RED)
    rect(draw, 157.6, 87, 4.8, 17, 2.4, fill=RED)
    circle(draw, 160, 107.5, 2.1, fill=RED)

    text(draw, 160, 139, "AI 找料暂时不可用", 24, "bold", TEXT, anchor="ma")
    text(draw, 160, 173, "请检查手机端的 API Key、模型名和网络", 12, "regular", MUTED, anchor="ma")
    text(draw, 160, 192, "修正后再次发起找料", 12, "regular", MUTED, anchor="ma")
    rect(draw, 60, 214, 200, 22, 11, fill=mix(PANEL, BLUE, 0.14), outline=mix(BORDER, BLUE, 0.36))
    text(draw, 160, 218, "手机端  192.168.110.99", 11, "regular", BLUE, anchor="ma")
    return img


def make_qr(url, logical_size):
    qr = qrcode.QRCode(error_correction=qrcode.constants.ERROR_CORRECT_M, border=2, box_size=1)
    qr.add_data(url)
    qr.make(fit=True)
    matrix = qr.get_matrix()
    n = len(matrix)
    small = Image.new("L", (n, n), 255)
    pixels = small.load()
    for y, row in enumerate(matrix):
        for x, on in enumerate(row):
            if on:
                pixels[x, y] = 0
    target = round(logical_size * S)
    return small.resize((target, target), Image.Resampling.NEAREST).convert("RGB")


def screen_setup():
    img, draw = make_canvas()
    header(draw, status="setup")
    pill(draw, 12, 43, "配网模式", TEAL, dot=True)

    text(draw, 12, 73, "设备热点", 11, "regular", MUTED)
    text(draw, 12, 89, "Box-2315", 25, "mono", TEAL)
    text(draw, 12, 123, "用手机连接此 Wi-Fi", 12, "regular", MUTED)
    line(draw, [(12, 142), (210, 142)], LINE, 1)
    text(draw, 12, 149, "然后在浏览器打开", 11, "regular", MUTED)
    text(draw, 12, 165, "192.168.4.1", 21, "monob", TEXT)

    # QR to the fixed setup URL; generated by the same LVGL QR widget in firmware.
    rect(draw, 221, 61, 87, 87, 10, fill="#FFFFFF", outline="#D9E8F3")
    qr_img = make_qr("http://192.168.4.1", 79)
    target = round(79 * S)
    img.paste(qr_img, (round(225 * S), round(65 * S)))

    rect(draw, 12, 207, 296, 22, 11, fill=mix(PANEL, TEAL, 0.11), outline=mix(BORDER, TEAL, 0.35))
    text(draw, 160, 211, "连接后自动打开配网页面", 10.5, "regular", TEAL, anchor="ma")
    return img


def compose_overview(named_images):
    panel_w, panel_h = 640, 480
    gap_x, gap_y = 30, 48
    margin = 32
    header_h = 104
    cols = 2
    rows = 3
    width = margin * 2 + cols * panel_w + (cols - 1) * gap_x
    height = header_h + margin + (rows - 1) * (panel_h + gap_y) + 41 + panel_h + margin
    sheet = Image.new("RGB", (width, height), rgb("#030811"))
    d = ImageDraw.Draw(sheet)
    # Header. Pillow fonts need the scale in our helper; use local high-res font instances.
    title_font = ImageFont.truetype(str(FONT_BOLD), 38)
    sub_font = ImageFont.truetype(str(FONT_REGULAR), 20)
    chip_font = ImageFont.truetype(str(FONT_BOLD), 17)
    label_font = ImageFont.truetype(str(FONT_BOLD), 24)
    d.text((margin, 24), "智能元器件收纳盒 / UI 概念 V2", font=title_font, fill=rgb(TEXT))
    d.text((margin, 72), "ESP32-S3  ·  320 × 240 横屏  ·  无触摸，手机网页输入，屏幕负责展示与定位结果", font=sub_font, fill=rgb(MUTED))
    # small tag at right
    badge = "CONCEPT  /  FOR REVIEW"
    bw = int(d.textlength(badge, font=chip_font))
    d.rounded_rectangle([width - margin - bw - 28, 28, width - margin, 62], radius=17, fill=mix("#030811", TEAL, 0.16), outline=mix("#030811", TEAL, 0.40), width=2)
    d.text((width - margin - bw - 14, 36), badge, font=chip_font, fill=rgb(TEAL))

    labels = [
        ("01", "待机", "品牌头 + 当前地址 + 库存概览"),
        ("02", "正在找料", "保留用户问题；模型检索时给出明确进度"),
        ("03", "找到 / 结果", "格位最大；型号、封装、数量与定位灯一屏可读"),
        ("04", "未找到", "未命中不当成错误；给出下一步建议"),
        ("05", "请求失败", "区分未找到与服务/网络失败；引导去手机端排查"),
        ("06", "配网模式", "热点名、入口地址与二维码，方便手机扫码直达"),
    ]
    for idx, ((name, image), (num, label, note)) in enumerate(zip(named_images, labels)):
        row, col = divmod(idx, cols)
        x = margin + col * (panel_w + gap_x)
        y = header_h + margin + row * (panel_h + gap_y)
        d.text((x, y + 2), num, font=label_font, fill=rgb(TEAL))
        d.text((x + 42, y + 2), label, font=label_font, fill=rgb(TEXT))
        # align right caption note at the same baseline
        nw = int(d.textlength(note, font=sub_font))
        d.text((x + panel_w - nw, y + 7), note, font=sub_font, fill=rgb(MUTED))
        scaled = image.resize((panel_w, panel_h), Image.Resampling.LANCZOS)
        # thin outline so the 320x240 screen bounds read clearly on the sheet
        d.rounded_rectangle([x - 1, y + 40, x + panel_w + 1, y + 40 + panel_h + 1], radius=11, fill=rgb(BORDER))
        sheet.paste(scaled, (x, y + 41))
    return sheet


def main():
    screens = [
        ("01_idle.png", screen_idle()),
        ("02_searching.png", screen_searching()),
        ("03_found.png", screen_found()),
        ("04_not_found.png", screen_not_found()),
        ("05_error.png", screen_error()),
        ("06_setup.png", screen_setup()),
    ]
    for name, image in screens:
        image.save(ROOT / name, optimize=True)
        print("wrote", ROOT / name, image.size)
    overview = compose_overview(screens)
    overview.save(ROOT / "00_overview.png", optimize=True)
    print("wrote", ROOT / "00_overview.png", overview.size)


if __name__ == "__main__":
    main()
