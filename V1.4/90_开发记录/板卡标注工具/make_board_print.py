import base64
import html
from pathlib import Path


SOURCE = Path(__file__).resolve().with_name("3D_测试.png")
OUTPUT = Path("tmp/pdfs/ironlink-print.html")
BOARD_X, BOARD_Y, BOARD_SCALE = 30, 139, 0.115
INK = "#172b43"
MUTED = "#46566a"
RED = "#a91c18"
TEAL = "#00675f"
PURPLE = "#5c328f"
LINE = "#c4ced9"
PARTS = []


def add(element):
    PARTS.append(element)


def board_x(previous_x):
    return round(BOARD_X + (previous_x - 480) * BOARD_SCALE, 2)


def board_y(previous_y):
    return round(BOARD_Y + (previous_y - 540) * BOARD_SCALE, 2)


def text(x, y, value, size=9.5, *, anchor="start", color=INK, bold=False, font=""):
    family = f' font-family="{font}"' if font else ""
    add(
        f'<text x="{x}" y="{y}" font-size="{size}" text-anchor="{anchor}"'
        f' fill="{color}" font-weight="{700 if bold else 400}"{family}>'
        f'{html.escape(value)}</text>'
    )


def box(x, y, w, h, *, fill="none", stroke="none", line_width=1, radius=0):
    add(
        f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{radius}"'
        f' fill="{fill}" stroke="{stroke}" stroke-width="{line_width}"/>'
    )


def path(d, color=RED, width=1, *, tip="", halo=0):
    if halo:
        add(f'<path d="{d}" fill="none" stroke="#fff" stroke-width="{width+halo}" stroke-linecap="round" stroke-linejoin="round"/>')
    ending = f' marker-end="url(#arrow-{tip})"' if tip else ""
    add(f'<path d="{d}" fill="none" stroke="{color}" stroke-width="{width}" stroke-linecap="round" stroke-linejoin="round"{ending}/>')


def leader(x1, y1, x2, y2, color=RED, *, tip="red", width=1, halo=0):
    path(f"M{x1},{y1} L{x2},{y2}", color, width, tip=tip, halo=halo)


def callout(x, y, width, label, target_x, target_y):
    center = x + width / 2
    leader(center, y + 7, board_x(target_x), board_y(target_y), halo=1.4)
    box(x, y - 10, width, 16, fill="white", stroke=LINE, line_width=0.5, radius=2.3)
    text(center, y + 1, label, 9.5, anchor="middle", color=INK, bold=True)


add('<svg xmlns="http://www.w3.org/2000/svg" width="297mm" height="210mm" viewBox="0 0 842 595.35" lang="zh-CN">')
add('<defs>')
for name, color in [("red", RED), ("ink", INK), ("teal", TEAL), ("purple", PURPLE)]:
    add(f'<marker id="arrow-{name}" viewBox="0 0 7 7" markerUnits="userSpaceOnUse" markerWidth="6" markerHeight="6" refX="7" refY="3.5" orient="auto"><path d="M0,0 L7,3.5 L0,7 Z" fill="{color}"/></marker>')
add('</defs>')
box(0, 0, 842, 595.35, fill="white")
text(23, 34, "IronLink-DAQ V1.4", 22, bold=True)
text(246, 34, "板卡接口说明", 16, bold=True)
path("M23,48 H819", "#9aabbc", 0.8)

raw = base64.b64encode(SOURCE.read_bytes()).decode("ascii")
add(
    f'<image x="{BOARD_X}" y="{BOARD_Y}" width="{4096*BOARD_SCALE}" height="{2407*BOARD_SCALE}"'
    f' href="data:image/png;base64,{raw}"/>'
)

add('<g id="transistor-output">')
text(138, 77, "晶体管输出 · 4 路", 11.2, anchor="middle", bold=True)
text(138, 91, "初始化为关闭", 9.4, anchor="middle", color=MUTED)
transistor_outputs = [board_x(x) for x in (1022, 1278, 1534, 1793)]
path(f"M138,96 V108 M{transistor_outputs[0]},108 H{transistor_outputs[-1]}")
for position in transistor_outputs:
    leader(position, 108, position, board_y(574))
add('</g>')

add('<g id="relay-output">')
text(264, 77, "继电器输出 · 4 路", 11.2, anchor="middle", bold=True)
text(264, 92, "每组从左到右：NC / NO / COM", 9.3, anchor="middle")
text(256, 105, "NC 常闭  ·  NO 常开  ·  COM 公共端", 9.0, anchor="middle", color=MUTED)
relay_ports = [(1, 2010, 2181), (4, 2284, 2454), (3, 2560, 2731), (2, 2837, 3007)]
for channel, first, last in relay_ports:
    left, right = board_x(first) - 3.8, board_x(last) + 3.8
    middle = (left + right) / 2
    text(middle, 121, f"{channel} 路", 9.1, anchor="middle", color=RED, bold=True)
    leader(middle, 124, middle, board_y(598))
    box(left, board_y(603), right-left, 10.5, stroke="white", line_width=1.7, radius=1.2)
    box(left, board_y(603), right-left, 10.5, stroke=RED, line_width=0.8, radius=1.2)
add('</g>')

add('<g id="supply-polarities">')
for title, center, title_y, signs_y, labels, screws in [
    ("晶体管供电", 64, 105, 121, (47, 79), (737, 823)),
    ("继电器供电", 346, 78, 115, (335, 360), (3136, 3224)),
]:
    text(center, title_y, title, 9.7, anchor="middle", bold=True)
    for sign, label_x, screw_x, color, tip in zip(("− 负", "+ 正"), labels, screws, (INK, RED), ("ink", "red")):
        text(label_x, signs_y, sign, 9.6, anchor="middle", color=color, bold=True)
        leader(label_x, signs_y+4, board_x(screw_x), board_y(620), color, tip=tip, halo=1.4)
add('</g>')

add('<g id="digital-input">')
text(383, 76, "数字输入区", 11.2, bold=True)
text(383, 91, "DI1–2 高频输入 · DI3–6 四位模式选择", 9.2)
text(383, 105, "DI7–8 普通输入", 9.2)
input_centers = [3322, 3408, 3494, 3580, 3665, 3751, 3837, 3922, 4008]
for first, last, label, label_x in [
    (0, 0, "GND", 380), (1, 2, "DI1–2", 419), (3, 6, "DI3–6", 462), (7, 8, "DI7–8", 506),
]:
    left, right = board_x(input_centers[first])-4, board_x(input_centers[last])+4
    middle = (left+right)/2
    text(label_x, 123, label, 9.1, anchor="middle", bold=True)
    path(f"M{label_x},127 L{middle:.2f},145")
    box(left, 145, right-left, 15, stroke="white", line_width=2, radius=1)
    box(left, 145, right-left, 15, stroke=RED, line_width=0.9, radius=1)
add('</g>')

add('<g id="board-callouts">')
callout(70, 263, 101, "主电源 6.5–12 V DC", 675, 1690)
callout(70, 302, 52, "DC 输入", 650, 1920)
callout(60, 237, 54, "电源转换", 1410, 1490)
callout(182, 238, 56, "程序下载", 2225, 1540)
callout(287, 253, 56, "主控制器", 2640, 1730)
text(564, 269, "以太网 RJ45", 9.6, anchor="end", bold=True)
leader(544, 274, board_x(4315), board_y(1730))
for title, title_y, entries in [
    ("CAN · J11", 302, [(2092,315,"3  CANH"), (2177,327,"2  CANL"), (2263,339,"1  CAN_GND")]),
    ("RS485 · J9", 354, [(2398,367,"3  485A"), (2483,379,"2  485B"), (2568,391,"1  485_GND")]),
]:
    text(497, title_y, title, 10.3, bold=True)
    for previous_y, label_y, label in entries:
        pad_y = board_y(previous_y)
        path(f"M492,{label_y-3.1} L481,{pad_y} H{board_x(4321)}", width=0.85, tip="red")
        text(497, label_y, label, 9.3, bold=True)
text(564, 405, "GND 为对应总线参考地", 9.0, anchor="end", color=MUTED)
add('</g>')

add('<g id="terminal-strip">')
for first, last, color in [(2221,3493,RED), (3137,3291,TEAL), (3322,3476,PURPLE)]:
    top = board_y(2553 if color == RED else 2566)
    bottom = board_y(2744 if color == RED else 2731)
    box(board_x(first), top, board_x(last)-board_x(first), bottom-top, stroke="#fff", line_width=1.8, radius=1)
    box(board_x(first), top, board_x(last)-board_x(first), bottom-top, stroke=color, line_width=0.85, radius=1)
terminal_holes = [2270,2355,2440,2540,2624,2724,2809,2908,2992,3077,3172,3256,3357,3440]
for index, hole in enumerate(terminal_holes, 1):
    x = board_x(hole)
    box(x-4.7, 373, 9.4, 9.1, fill="white", radius=0.75)
    text(x, 380.25, f"{index:02}", 8.8, anchor="middle", color=RED, bold=True, font="Arial Narrow,Arial")
add('</g>')

add('<g id="adc-ports">')
port_centers = [788, 980, 1170, 1361, 1555, 1745, 1937, 2129]
for channel, (previous_x, connector) in enumerate(zip(port_centers, ("RF1","RF2","RF3","RF5","RF6","RF4","RF7","RF8")), 1):
    x = board_x(previous_x)
    leader(x, 418, x, board_y(2890), width=0.85)
    color = PURPLE if channel == 1 else TEAL if channel == 2 else INK
    text(x, 430, connector, 9.8, anchor="middle", color=color, bold=True)
    text(x, 441.5, f"CH{channel}", 9.0, anchor="middle")
add('</g>')

add('<g id="table-reference">')
path("M570,421 H267 V397", RED, 1.05, tip="red")
box(475, 410, 79, 14, fill="white", radius=2)
text(551, 420, "14 位端子见右表", 9.3, anchor="end", color=RED, bold=True)
add('</g>')

add('<g id="current-sampling-links">')
for source_x, pair_x, lane_y, color, tip, text_value in [
    (980, 3214, 459, TEAL, "teal", "RF2 / CH2 → 电流采样 2（11–12）"),
    (788, 3399, 478, PURPLE, "purple", "RF1 / CH1 → 电流采样 1（13–14）"),
]:
    start, end = board_x(source_x), board_x(pair_x)
    path(f"M{start},447 V{lane_y-4} q0,4 4,4 H{end-4} q4,0 4,-4 V394.6",
         color, 1.65, tip=tip, halo=2.6)
    box(112, lane_y-7.5, 193, 15, fill="white", stroke=color, line_width=0.7, radius=5)
    text(208.5, lane_y+3.25, text_value, 9.4, anchor="middle", color=color, bold=True)
add('</g>')

path("M23,494 H559", LINE, 0.7)
text(23, 511, "AD7606 · 8 路模拟采集", 12.5, bold=True)
for index, detail in enumerate([
    "RF1、RF2 是电流调理后的电压采样点。",
    "4–20 mA 电流回路接 11–14；电流（mA）≈ ADC 电压（mV）÷ 155。",
    "RF3–RF8 可接外部电压，SMA 中心为信号，外壳为 GND。",
    "量程可选 ±10 V 或 ±5 V，RF3 与预留音频前端共用 CH3。",
], 1):
    text(23, 526+13*(index-1), f"{index}. {detail}", 9.5)
text(23, 578, "4–20 mA 对应 ADC 电压约 0.62–3.10 V。", 9.2, color=MUTED)

groups = [
    ("三线 PT100（J1 · 装配预留）", [
        ("01","FORCE","激励端，与 02 接探头同端"),
        ("02","RTD+","测温正端，与 01 同端"),
        ("03","RTD−","测温负端，接探头另一端"),
    ]),
    ("音频输入（U51 · 装配预留）", [
        ("04","MIC IN","麦克风信号输入"), ("05","GND","音频信号地"),
    ]),
    ("0–10 V 电压输出（U54 / J15）", [
        ("06","GND","驱动电源负极及输出参考地"),
        ("07","+24 V","外部驱动电源正极"),
        ("08","UO+","0–10 V 电压输出正端"),
    ]),
    ("4–20 mA 电流输出（J15）", [
        ("09","IO−","电流输出回路地"),
        ("10","IO+","电流输出正端，负载接 09 / 10"),
    ]),
    ("4–20 mA 电流采样 2（U48 / RF2）", [
        ("11","I2+","正端，电流进入（CH2）"),
        ("12","I2−","负端，电流返回"),
    ]),
    ("4–20 mA 电流采样 1（U50 / RF1）", [
        ("13","I1+","正端，电流进入（CH1）"),
        ("14","I1−","负端，电流返回"),
    ]),
]

add('<g id="side-terminal-table">')
text(577, 70, "14 位端子分配", 15.2, bold=True)
text(577, 85, "板上从左到右对应 01–14", 9.6, color=MUTED)
table_x, table_y, table_width = 570, 94, 249
box(table_x, table_y, table_width, 20, fill="#20364f")
for x, heading, align in [(589,"编号","middle"), (612,"信号","start"), (662,"用途 / 接法","start")]:
    text(x, table_y+13.5, heading, 9.4, anchor=align, color="white", bold=True)
y = table_y+20
for group_index, (heading, rows) in enumerate(groups):
    section_color = TEAL if group_index == 4 else PURPLE if group_index == 5 else INK
    box(table_x, y, table_width, 21, fill="#eaf0f6")
    text(table_x+8, y+14, heading, 10.25, color=section_color, bold=True)
    y += 21
    for index, (number, signal, role) in enumerate(rows):
        box(table_x, y, table_width, 18, fill="#f7f9fc" if index % 2 else "white")
        text(589, y+12.4, number, 9.8, anchor="middle", color=section_color, bold=True)
        text(612, y+12.4, signal, 9.8, bold=True)
        text(662, y+12.4, role, 9.3)
        path(f"M{table_x},{y+18} H{table_x+table_width}", "#dbe3eb", 0.55)
        y += 18
box(table_x, table_y, table_width, y-table_y, stroke=LINE, line_width=0.7)
text(577, y+16, "06 与 09 均接板上 GND。", 9.6, color=MUTED)
add('</g>')
add('</svg>')

OUTPUT.parent.mkdir(parents=True, exist_ok=True)
OUTPUT.write_text(
    '<!doctype html><html lang="zh-CN"><meta charset="utf-8"><title>IronLink-DAQ V1.4 板卡接口说明</title>'
    '<style>@page{size:A4 landscape;margin:0}html,body{margin:0;padding:0}svg{display:block;'
    'font-family:"Microsoft YaHei",Arial,sans-serif;print-color-adjust:exact;-webkit-print-color-adjust:exact}</style>'
    '<body>' + '\n'.join(PARTS) + '</body></html>',
    encoding="utf-8",
)
print(OUTPUT.resolve())
