import base64,html
from pathlib import Path
src=Path(__file__).resolve().with_name('3D_测试.png')
out=Path('IronLink-DAQ_技术说明_可编辑.svg')
data=base64.b64encode(src.read_bytes()).decode()
s=[]
def add(x):s.append(x)
def t(x, y, text, size=42, anchor='middle', color='#bc201c', weight='700'):
    add(f'<text x="{x}" y="{y}" text-anchor="{anchor}" font-family="Microsoft YaHei, sans-serif" font-size="{size}" font-weight="{weight}" fill="{color}" stroke="{color}" stroke-width="0.6" paint-order="stroke fill">{html.escape(text)}</text>')

def line(x1, y1, x2, y2):
    add(f'<path d="M{x1},{y1} L{x2},{y2}" fill="none" stroke="#d52620" stroke-width="7" marker-end="url(#arrow)"/>')

def rect(x, y, w, h, stroke='#e53831', stroke_width=7):
    add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" fill="none" stroke="{stroke}" stroke-width="{stroke_width}" rx="6"/>')

add('<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink" width="5100" height="3460" viewBox="0 0 5100 3460"><defs><marker id="arrow" viewBox="0 0 10 10" refX="10" refY="5" markerWidth="38" markerHeight="38" markerUnits="userSpaceOnUse" orient="auto"><path d="M 0 0 L 10 5 L 0 10 z" fill="#d52620"/></marker></defs><rect width="5100" height="3460" fill="white"/>')
t(2550,95,'IronLink-DAQ V1.4  板卡接口说明',58,color='#172f4f')
add(f'<image x="480" y="540" width="4096" height="2407" xlink:href="data:image/png;base64,{data}"/>')
supply_terminals = [
    ('u44', '晶体管输出供电', 780, 50, (655, 907), (737, 823)),
    ('u43', '继电器驱动供电', 3180, 44, (3082, 3256), (3136, 3224)),
]
for ref, title, center, size, label_centers, screw_centers in supply_terminals:
    add(f'<g id="{ref}-supply-polarity">')
    t(center, 201, title, size)
    polarities = [('2', '− 负极', '#172f4f'), ('1', '+ 正极', '#c8241d')]
    for (pin, label, color), label_x, screw_x in zip(polarities, label_centers, screw_centers):
        add(f'<g id="{ref}-pin-{pin}">')
        t(label_x, 300, label, 52, color=color)
        leader = f'M{label_x},321 L{screw_x},510 V591'
        add(f'<path d="{leader}" fill="none" stroke="white" stroke-width="16" stroke-linejoin="round"/>')
        add(f'<path d="{leader}" fill="none" stroke="{color}" stroke-width="9" stroke-linejoin="round"/>')
        add(f'<path d="M{screw_x},620 l-19,-36 h38 z" fill="{color}" stroke="white" stroke-width="4" stroke-linejoin="round"/>')
        add('</g>')
    add('</g>')
t(1360,201,'晶体管输出 4 路',50);t(1360,257,'初始化为关闭',40)
add('<g id="transistor-output-leaders">')
add('<path d="M1360,283 V335 M1022,335 H1793" fill="none" stroke="#d52620" stroke-width="7"/>')
for center in (1022, 1278, 1534, 1793):
    line(center, 335, center, 574)
add('</g>')
t(2500,201,'继电器输出 4 路',50);t(2500,257,'NC 常闭   NO 常开   COM 公共端',38)
relay_centers = [1530, 1615, 1701, 1804, 1890, 1974, 2080, 2165, 2251, 2357, 2441, 2527]
for i, x in enumerate(relay_centers):
    t(480 + x, 390, ('NC', 'NO', 'COM')[i % 3], 34)
    line(480 + x, 407, 480 + x, 550)

t(3710,185,'数字输入区',54)
input_centers = [2842, 2928, 3014, 3100, 3185, 3271, 3357, 3442, 3528]
input_groups = [
    (0, 0, 'GND', None, 449),
    (1, 2, 'DI1–DI2', '高频输入', 329),
    (3, 6, 'DI3–DI6', '4 位模式选择', 329),
    (7, 8, 'DI7–DI8', '普通输入', 329),
]
for first, last, name, description, baseline in input_groups:
    left = 480 + input_centers[first] - 36
    right = 480 + input_centers[last] + 36
    midpoint = (left + right) / 2
    t(midpoint, baseline, name, 43)
    if description:
        t(midpoint, baseline + 52, description, 40)
    leader_start = baseline + (70 if description else 20)
    add(f'<path d="M{midpoint},{leader_start} V612" fill="none" stroke="#d52620" stroke-width="7"/>')
    rect(left, 612, right - left, 116, stroke='white', stroke_width=12)
    rect(left, 612, right - left, 116, stroke='#d52620', stroke_width=7)
add('<g id="analog-output-leaders">')
analog_output_pins = [
    (2724, 'GND · 驱动电源负极'),
    (2809, '+24 V · 驱动电源正极'),
    (2908, 'UO+ · 0–10 V 输出'),
    (2992, 'IO− · 电流回路地'),
    (3077, 'IO+ · 4–20 mA 输出'),
]
for index, (hole_x, label) in enumerate(analog_output_pins):
    baseline = 2820 + 72 * index
    route = f'M2720,{baseline-13} H{hole_x} V2678'
    add(f'<path d="{route}" fill="none" stroke="white" stroke-width="16" stroke-linejoin="round"/>')
    add(f'<path d="{route}" fill="none" stroke="#d52620" stroke-width="8" stroke-linejoin="round" marker-end="url(#arrow)"/>')
    t(2302, baseline, label, 40, anchor='start')
add('</g>')
# Side annotations.
t(85,1590,'主电源',48,anchor='start');t(85,1643,'DC 6.5–12V',42,anchor='start');line(345,1659,480+195,540+1150)
t(85,2000,'DC 输入',46,anchor='start');line(270,2015,480+170,540+1380)
t(4840,1685,'以太网 RJ45',46);line(4740,1710,480+3835,540+1190)
comm_ports = [
    ('can-j11', 'CAN · J11', (2092, 2177, 2263), ('CANH · 高线', 'CANL · 低线', 'CAN_GND · 参考地')),
    ('rs485-j9', 'RS485 · J9', (2398, 2483, 2568), ('485A · A 线', '485B · B 线', '485_GND · 参考地')),
]
for group_id, title, hole_centers, names in comm_ports:
    add(f'<g id="{group_id}">')
    t(4515, hole_centers[0] - 59, title, 51, anchor='start')
    for pin, y, name in zip((3, 2, 1), hole_centers, names):
        line(4475, y, 4321, y)
        t(4515, y + 14, f'{pin}    {name}', 38, anchor='start')
    add('</g>')
for x,y,w,h,label in [(760,1500,225,66,'电源转换'),(1580,1370,225,66,'程序下载'),(2570,1510,225,66,'主控制器')]:
 add(f'<rect x="{x}" y="{y-49}" width="{w}" height="{h}" fill="white" rx="4"/>');t(x+w/2,y,label,42)
line(985,1500,480+930,540+950)
line(1805,1370,480+1745,540+1000)
line(2570,1510,480+2160,540+1190)
# Each SMA annotation follows the populated footprint coordinates, left to right.
add('<g id="adc-sma">')
adc_ports = [
    (788, 'RF1', 'CH1'), (980, 'RF2', 'CH2'), (1170, 'RF3', 'CH3'),
    (1361, 'RF5', 'CH4'), (1555, 'RF6', 'CH5'), (1745, 'RF4', 'CH6'),
    (1937, 'RF7', 'CH7'), (2129, 'RF8', 'CH8'),
]
sampling_links = [
    ('RF1', 788, 3300, 3399, '#6736a3', 'RF1 / CH1 → 电流采样 1 · 13–14'),
    ('RF2', 980, 3195, 3214, '#00776d', 'RF2 / CH2 → 电流采样 2 · 11–12'),
]
sampling_colors = {ref: color for ref, _, _, _, color, _ in sampling_links}
for x, connector, channel in adc_ports:
    line(x, 2956, x, 2890)
    t(x, 3008, connector, 45, color=sampling_colors.get(connector, '#bc201c'))
    t(x, 3057, channel, 39, color='#172f4f')

add('<path d="M1080,3080 v17 H2221 v-17" fill="none" stroke="#172f4f" stroke-width="5"/>')
t(1650, 3155, '外接模拟电压输入', 40, color='#172f4f')

add('</g>')

# The colored arrows link the voltage test points to their own current-loop pairs.
add('<g id="current-sampling-links">')
for ref, rf_x, lane_y, terminal_x, color, label in sampling_links:
    add(f'<g id="{ref.lower()}-sampling-link">')
    route = f'M{rf_x},3081 V{lane_y-24} q0,24 24,24 H{terminal_x-24} q24,0 24,-24 V2797'
    add(f'<path d="{route}" fill="none" stroke="white" stroke-width="29" stroke-linecap="round"/>')
    add(f'<path d="{route}" fill="none" stroke="{color}" stroke-width="15" stroke-linecap="round"/>')
    add(f'<path d="M{terminal_x},2750 l-28,53 h56 z" fill="{color}" stroke="white" stroke-width="5" stroke-linejoin="round"/>')
    add(f'<circle cx="{rf_x}" cy="3081" r="11" fill="{color}" stroke="white" stroke-width="4"/>')
    add(f'<rect x="1920" y="{lane_y-35}" width="800" height="70" rx="30" fill="white" stroke="{color}" stroke-width="5"/>')
    t(2320, lane_y + 15, label, 41, color=color)
    add('</g>')
add('</g>')

add('</svg>');out.write_text('\n'.join(s),encoding='utf-8');print(str(out),out.stat().st_size)
