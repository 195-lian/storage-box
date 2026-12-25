#!/usr/bin/env python3
"""Render the proposed 56-cell (8 x 7, two 4-cell strips per row) placement map."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

OUT = Path(__file__).with_name("56-box-layout-20261225.png")
FONT_REG = "/Users/lian/Projects/xiaozhi-esp32/resources/fonts/d2/HarmonyOS_Sans_SC_Medium.ttf"
FONT_BOLD = "/Users/lian/Projects/xiaozhi-esp32/resources/fonts/d2/HarmonyOS_Sans_SC_Bold.ttf"

# Each item is (text, category, is_priority)
rows = [
    ("A", "电阻", [
        ("10kΩ", "R", True), ("100kΩ", "R", True), ("1kΩ", "R", True), ("4.7kΩ", "R", True),
        ("100Ω", "R", True), ("47kΩ", "R", False), ("470kΩ", "R", False), ("27Ω", "R", False)]),
    ("B", "电阻", [
        ("3.3kΩ", "R", False), ("22kΩ", "R", False), ("1.02MΩ", "R", False), ("150kΩ", "R", False),
        ("732kΩ", "R", False), ("28.7kΩ", "R", False), ("47Ω", "R", False), ("1.3kΩ", "R", False)]),
    ("C", "阻容混合", [
        ("2.49kΩ", "R", False), ("69.8kΩ", "R", False), ("5.6Ω", "R", False), ("1nF 0603", "C", False),
        ("100nF 0603", "C", True), ("1uF 0603", "C", True), ("10uF 0805", "C", True), ("22uF 0805", "C", True)]),
    ("D", "分立器件", [
        ("AO3400A", "S", True), ("CJ3401", "S", True), ("BSS138", "S", True), ("SI2333CDS", "S", False),
        ("STL6P3LLH6", "S", False), ("LED 0805 红", "S", True), ("USBLC6-2SC6", "S", True), ("74AHCT1G125GW", "S", True)]),
    ("E", "电源与逻辑", [
        ("SN74LVC1G00", "E", True), ("TPS3808G01", "E", False), ("TPS22919DCKR", "E", False), ("TPS2553DBVR-1", "E", False),
        ("TPS22975DSGR", "E", False), ("TPS61023DRLR", "E", False), ("TPS63070RNMR", "E", False), ("BQ24074RGTR", "E", False)]),
    ("F", "触摸音频", [
        ("FT6336U", "F", False), ("1.5uH 电感 L2", "F", False), ("1uH 电感 L3", "F", False), ("1uF 0402", "F", False),
        ("PCA9557", "F", False), ("ES8388", "F", False), ("ES8311", "F", False), ("ES7210", "F", False)]),
    ("G", "传感与预留", [
        ("TP4056", "F", False), ("ME6211", "F", False), ("MPU9250\nMPU6500", "F", False), ("VL53L1X", "F", False),
        ("BMP388", "F", False), ("预留", "X", False), ("预留", "X", False), ("预留", "X", False)]),
]

W, H = 1900, 1280
bg = "#071321"
colors = {
    "R": "#17344E", "C": "#103F3C", "S": "#3A3021",
    "E": "#2C2945", "F": "#173C35", "X": "#111B28",
}
text_colors = {"X": "#617D98"}
font_title = ImageFont.truetype(FONT_BOLD, 38)
font_sub = ImageFont.truetype(FONT_REG, 18)
font_row = ImageFont.truetype(FONT_BOLD, 21)
font_col = ImageFont.truetype(FONT_BOLD, 20)
font_slot = ImageFont.truetype(FONT_REG, 15)
font_value = ImageFont.truetype(FONT_BOLD, 20)
font_small = ImageFont.truetype(FONT_BOLD, 16)
img = Image.new("RGB", (W, H), bg)
d = ImageDraw.Draw(img)
d.text((32, 24), "56 格元件盒 · 放哪里一目了然", font=font_title, fill="#F3F8FF")
d.text((34, 78), "V1.1 电路板 BOM + 本地其他项目复用件   /   8 列 × 7 行   /   每行两段 4 格", font=font_sub, fill="#94AEC6")

left = 200
top = 186
cell_w, cell_h = 192, 112
gap = 10
split_gap = 24
x_positions = [left + i * cell_w + (split_gap - gap if i >= 4 else 0) for i in range(8)]
# Column headers
for i, x in enumerate(x_positions):
    d.text((x + cell_w / 2, top - 30), str(i + 1), font=font_col, fill="#9FB9D0", anchor="ma")
# group divider and labels
xmid = (x_positions[3] + cell_w + x_positions[4]) / 2
d.text((x_positions[1] + cell_w / 2, top - 54), "← 4 格一组 →", font=font_small, fill="#43D9C4", anchor="ma")
d.text((x_positions[5] + cell_w / 2, top - 54), "← 4 格一组 →", font=font_small, fill="#43D9C4", anchor="ma")

for r, (row_letter, row_label, cells) in enumerate(rows):
    y = top + r * (cell_h + gap)
    d.text((34, y + 8), row_letter, font=font_title, fill="#43D9C4")
    d.text((34, y + 61), row_label, font=font_row, fill="#94AEC6")
    for c, (value, cat, priority) in enumerate(cells):
        x = x_positions[c]
        outline = "#C79B4A" if priority else ("#294259" if cat != "X" else "#1C2B3A")
        d.rounded_rectangle([x, y, x + cell_w, y + cell_h], radius=13, fill=colors[cat], outline=outline,
                            width=3 if priority else 2)
        slot = f"{row_letter}{c + 1:02d}"
        d.text((x + 11, y + 8), slot, font=font_slot, fill="#8FA9C2")
        lines = value.split("\n")
        chosen = font_value
        if len(lines) == 1:
            for size in (20, 18, 17, 16, 15, 14, 13):
                candidate = ImageFont.truetype(FONT_BOLD, size)
                if d.textlength(value, font=candidate) <= cell_w - 20:
                    chosen = candidate
                    break
        fill_value = text_colors.get(cat, "#F3F8FF")
        if len(lines) == 1:
            d.text((x + cell_w / 2, y + 60), lines[0], font=chosen, fill=fill_value, anchor="mm")
        else:
            d.text((x + cell_w / 2, y + 48), lines[0], font=chosen, fill=fill_value, anchor="mm")
            d.text((x + cell_w / 2, y + 75), lines[1], font=chosen, fill=fill_value, anchor="mm")
        if cat == "X":
            d.text((x + cell_w / 2, y + 60), "—", font=font_value, fill="#617D98", anchor="mm")
        if priority:
            d.ellipse([x + cell_w - 25, y + 10, x + cell_w - 13, y + 22], fill="#FFC56B")

# Legend and notes
ly = top + 7 * (cell_h + gap) + 28
d.rounded_rectangle([32, ly, W - 32, ly + 84], radius=15, fill="#0F2134", outline="#203D57", width=2)
# colored swatches / legend
legend = [("电阻", "#17344E"), ("电容", "#103F3C"), ("分立器件", "#3A3021"), ("本板 IC", "#2C2945"), ("跨项目", "#173C35")]
lx = 52
for label, col in legend:
    d.rounded_rectangle([lx, ly + 26, lx + 24, ly + 50], radius=5, fill=col, outline="#41627F", width=1)
    d.text((lx + 32, ly + 45), label, font=font_small, fill="#C8D7E7", anchor="lm")
    lx += 228
# P0 dot
d.ellipse([lx, ly + 28, lx + 18, ly + 46], fill="#FFC56B")
d.text((lx + 27, ly + 45), "橙色点 = P0 优先常备的 16 种", font=font_small, fill="#FFD28A", anchor="lm")
d.text((52, ly + 67), "未标橙点的格子仍是板上/其他项目可备件；预留格先空着。", font=font_sub, fill="#94AEC6")
d.text((32, H - 38), "大件不进 56 格：ESP32-S3 模组、ST7789 屏、USB-C/JST/排针、按键、SW4 开关 → 放 29 格或原防静电包装", font=font_sub, fill="#8098AF")
img.save(OUT, optimize=True)
print(OUT, img.size)
