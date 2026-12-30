from pathlib import Path
import math
import json
import zipfile
import ezdxf
from PIL import Image, ImageDraw, ImageFont

root = Path(__file__).parent
width, height, radius = 227.35, 128.73, 3.0
edge, hole_radius = 4.442, 1.7
holes = [(edge, height-edge), (width-edge, height-edge),
         (width-edge, edge), (edge, edge)]

# A is calculated from the outermost pin centers in V1.4 production data,
# a 5.08 mm terminal pitch, and 0.5 mm clearance at each side.
# P3's physical terminal body must be verified: the PCB calls it Header 9.
archive = root / 'V1.4_采控板.zip'
production = json.loads(zipfile.ZipFile(archive).read('FlyingProbeTesting.json'))
names = ('U44','U47','U46','U41','U35','J3','J4','J5','J6','U43','P3')
pins = [p for p in production['pins']['rows'] if any(p[1].startswith(n+'_') for n in names)]
assert len({p[1] for p in pins}) == 33
xs = [p[2]*0.0254 - 0.03 for p in pins]
ys = [p[3]*0.0254 + 128.75 for p in pins]
margin = 0.5
top = (min(xs)-2.54-margin, min(ys)-10.70/2-margin,
       max(xs)+2.54+margin, height)
# All other terminal slots use the same outer-pin and body projection method.
def pin_coordinates(component_names):
    matching = [p for p in production['pins']['rows']
                if any(p[1].startswith(n+'_') for n in component_names)]
    assert matching
    return ([p[2]*0.0254 - 0.03 for p in matching],
            [p[3]*0.0254 + 128.75 for p in matching])
bottom_x, bottom_y = pin_coordinates(('J1','U51','U54','J15','U48','U50'))
right_x, right_y = pin_coordinates(('J9','J11'))
bottom = (min(bottom_x)-2.54-margin, 0,
          max(bottom_x)+2.54+margin, max(bottom_y)+10.70/2+margin)
right = (min(right_x)-10.70/2-margin, min(right_y)-2.54-margin,
         width, max(right_y)+2.54+margin)
bulge = math.tan(math.pi / 8)
outline_bottom = [(radius,0,0), (width-radius,0,bulge),
                  (width,radius,0), (width,height-radius,bulge),
                  (width-radius,height,0), (radius,height,bulge),
                  (0,height-radius,0), (0,radius,bulge)]
outline_top = [(radius,0,0), (bottom[0],0,0), (bottom[0],bottom[3],0),
               (bottom[2],bottom[3],0), (bottom[2],0,0), (width-radius,0,bulge),
               (width,radius,0), (width,right[1],0), (right[0],right[1],0),
               (right[0],right[3],0), (width,right[3],0), (width,height-radius,bulge),
               (width-radius,height,0), (top[2],height,0), (top[2],top[1],0),
               (top[0],top[1],0), (top[0],height,0), (radius,height,bulge),
               (0,height-radius,0), (0,radius,bulge)]
for name, outline in [('TOP_DRAFT.dxf', outline_top), ('BOTTOM_DRAFT.dxf', outline_bottom)]:
    doc = ezdxf.new('R2010', setup=True)
    doc.units = ezdxf.units.MM
    doc.layers.new('CUT', dxfattribs={'color':1})
    msp = doc.modelspace()
    msp.add_lwpolyline(outline, format='xyb', close=True, dxfattribs={'layer':'CUT'})
    for x,y in holes:
        msp.add_circle((x,y), hole_radius, dxfattribs={'layer':'CUT'})
    doc.saveas(root / name)
    check = ezdxf.readfile(root / name)
    assert not check.audit().has_errors
    assert len(check.modelspace().query('CIRCLE')) == 4
    pl = list(check.modelspace().query('LWPOLYLINE'))
    assert len(pl) == 1 and pl[0].closed
    from ezdxf import bbox
    ext = bbox.extents(check.modelspace())
    assert abs(ext.extmin.x) < 1e-8 and abs(ext.extmin.y) < 1e-8
    assert abs(ext.extmax.x-width) < 1e-8 and abs(ext.extmax.y-height) < 1e-8

scale=4
im=Image.new('RGB',(1040,660),'white')
d=ImageDraw.Draw(im)
font=ImageFont.truetype('C:/Windows/Fonts/msyh.ttc',18)
small=ImageFont.truetype('C:/Windows/Fonts/msyh.ttc',14)
ox,oy=60,65
def xy(x,y): return ox+x*scale,oy+(height-y)*scale
def rect(x1,y1,x2,y2): return (*xy(x1,y2),*xy(x2,y1))
d.text((60,18),'上盖草案：227.35 × 128.73 mm，四角 R3',font=font,fill='#10283d')
d.rounded_rectangle(rect(0,0,width,height),radius=radius*scale,outline='#1473a1',width=3,fill='#eef8fc')
for x1,y1,x2,y2 in (top,bottom,right):
    d.rectangle(rect(x1,y1,x2,y2),fill='#ffe1d9',outline='#c44830',width=2)
d.text((ox + 430, oy + 8), 'A1', font=font, fill='#a02f1e')
d.text(xy(bottom[0]+4, bottom[3]-2), 'A2', font=font, fill='#a02f1e')
d.text(xy(right[0]+1, right[3]-2), 'A3', font=font, fill='#a02f1e')
for i,(x,y) in enumerate(holes,1):
    cx,cy=xy(x,y); rr=hole_radius*scale
    d.ellipse((cx-rr,cy-rr,cx+rr,cy+rr),fill='white',outline='#c52b42',width=2)
    d.text((cx+9 if x<100 else cx-25,cy+5 if y>60 else cy-25),str(i),font=small,fill='#172b3b')
d.text((60,590),'红色为端子开口示意，尺寸仍需实物核对；底板仅有四孔。',font=small,fill='#85412f')
d.text((60,614),'四孔圆心距相邻两边各 4.442 mm；开口不超板边。',font=small,fill='#334858')
im.save(root/'预览_上盖草案.png')

lines=['DAQ-800 亚克力上下板草案（不得直接投产）',
       '外形：227.35 × 128.73 mm；四角 R3；单位 mm。',
       '四孔：按用户指定，距相邻两边均为 4.442 mm；孔径暂定 3.4 mm。',
       '四孔位置（从左下角算起）：']
lines += [f'{i}: X={x:.3f}, Y={y:.3f}' for i,(x,y) in enumerate(holes,1)]
lines += [f'A1顶部：X={top[0]:.3f}..{top[2]:.3f}，Y={top[1]:.3f}..{top[3]:.3f} mm。',
          f'A2底部：X={bottom[0]:.3f}..{bottom[2]:.3f}，Y={bottom[1]:.3f}..{bottom[3]:.3f} mm。',
          f'A3右侧：X={right[0]:.3f}..{right[2]:.3f}，Y={right[1]:.3f}..{right[3]:.3f} mm。',
          '各开口按 V1.4 生产数据端子引脚坐标，首末引脚外扩2.54 mm和两侧各0.5 mm间隙计算。',
          'KF128-5.08 外壳深度10.70 mm；开口纵深按端子引脚位置及0.5 mm间隙计算。',
          'KF128-5.08 垂直高度14.10 mm，与平面投影深度不同。P3标注为Header 9，必须确认实物外壳尺寸。',
          '底板无端子开口。A3距右下安装孔边缘约1.53 mm，强度及尺寸须核对。',
          '参考：https://a2.ldycdn.com/KF128-5.08-aidqnBpqKirRliSlorkonlri.pdf',
          '用户指定孔位与 V1.4 生产钻孔文件中的实际孔位存在约 0.1–0.36 mm 的差异，必须核对实物。',
          '切割前必须核对板卡版本、四孔中心、端子实际包络与操作空间、材料厚度和铜柱高度。',
          'DXF 均为从板卡上方俯视，不镜像；仅 CUT 图层，无文字及刀缝补偿。']
(root/'README.txt').write_text('\n'.join(lines)+'\n',encoding='utf-8')
print('\n'.join(lines))
