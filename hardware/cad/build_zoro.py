"""ZORO: two-colour (white + black PLA) astronaut desk robot for the
Waveshare ESP32-S3-Touch-AMOLED-1.75. Original design. Units: mm.

Colours are written as standard 3MF per-triangle colours (materials extension):
colour 1 = white, colour 2 = black. Bambu Studio maps them to AMS filaments on import.
Every part prints without supports in the orientation it is saved in.
"""
import sys, zipfile, numpy as np
sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
import build_orbit as b
from build_orbit import (M, sphere, cyl, box, hull, rbox, rprism, capsule,
                         helmet as orbit_helmet, bezel as orbit_bezel)
from manifold3d import CrossSection, FillRule, JoinType
from matplotlib.textpath import TextPath
from matplotlib.font_manager import FontProperties

WHITE, BLACK = '#FFFFFFFF', '#000000FF'
BLACK_IDS = set()

def black(m):
    m = m.as_original()
    BLACK_IDS.add(m.original_id())
    return m

def white(m):
    return m.as_original()

# ---------------- text ----------------
def text_solid(txt, size, depth):
    tp = TextPath((0, 0), txt, size=size, prop=FontProperties(family='DejaVu Sans', weight='bold'))
    polys = [np.asarray(p)[:-1] for p in tp.to_polygons() if len(p) > 3]
    cs = CrossSection(polys, FillRule.EvenOdd)
    x0, y0, x1, y1 = cs.bounds()
    cs = cs.translate((-(x0 + x1) / 2, -(y0 + y1) / 2))
    return M.extrude(cs, depth), (x1 - x0, y1 - y0)

# ---------------- helmet: white shell + black ear caps ----------------
def helmet():
    shell = white(orbit_helmet())
    R, CZ = b.R_HELMET, b.CZ
    for s in (-1, 1):
        # shallow dome (cap height 3 mm, base radius 9 mm) on each side: <=37 deg overhang
        rc = (9 ** 2 + 3 ** 2) / (2 * 3)
        cap = sphere(rc, (s * (R + 3 - rc), 0, CZ)) ^ box(10, 40, 40, (s * (R + 3 - 5), 0, CZ))
        cap = cap - sphere(R - 0.01, (0, 0, CZ))          # only the part outside the shell
        shell = shell + black(cap)
    return shell

# ---------------- visor bezel: all black ----------------
def bezel():
    return black(orbit_bezel())

# ---------------- body ----------------
def body(battery=False):
    hips = white(hull(rbox(46, 34, 14, 5, (0, 0, 7)), rprism(46, 34, 5, 0, 7)))
    legs = [white(hull(capsule((x, -6, 6), (x, -26, 6), 6.5), cyl(6, 6.5, c=(x, -6, 0)), cyl(6, 6.5, c=(x, -26, 0)))
                  ^ box(30, 60, 12.5, (x, -16, 6.25))) for x in (-11, 11)]
    boots = [black(hull(rbox(15.6, 12.6, 9.4, 3.5, (x, -30, 4.7)), rprism(15.6, 12.6, 3.5, 0, 4.7, x, -30))) for x in (-11, 11)]
    torso = white(rbox(44, 30, 30, 8, (0, 1, 27)))
    pack = black(hull(rbox(32, 11, 40, 4, (0, 19, 18)), rprism(32, 11, 4, 0, 18, 0, 19)))
    arms = [white(capsule((s * 21, -2, 37), (s * 27.5, -7, 6.5), 5.5)) for s in (-1, 1)]
    gloves = [black(hull(sphere(6.6, (s * 27.5, -7, 6.6)), cyl(0.5, 6.6, c=(s * 27.5, -7, 0)),
                         sphere(5.9, (s * 26.6, -6.4, 12.5)))) for s in (-1, 1)]
    # chest panel (black) with raised white ZORO letters
    panel = black(rbox(28, 4, 11.5, 1.5, (0, -14, 28.5)))
    letters, (tw, th) = text_solid('ZORO', 7.0, 1.2)
    letters = white(letters.rotate([90, 0, 0]).translate((0, -15.6, 28.5)))   # sticks out 0.8 mm
    collar = black(cyl(2, b.TUBE_OD / 2 + 3, b.TUBE_OD / 2, c=(0, 0, 40)) + cyl(1.1, b.TUBE_OD / 2 + 0.8, c=(0, 0, 41.5)))  # stays below the head's neck hole (starts ~z43)

    bd = hips + torso + pack + panel + letters + collar
    for p in legs + boots + arms + gloves:
        bd = bd + p
    bd = bd ^ box(200, 200, 200, (0, 0, 100))
    top = 42.0
    bd = bd + white(cyl(b.TUBE_H + 1, b.TUBE_OD / 2, c=(0, 0, top - 1)))
    bd = bd - cyl(top + b.TUBE_H + 5, b.TUBE_ID / 2, c=(0, 0, -1))
    bd = bd - rbox(7, 40, 10, 1, (0, 20, 0))
    if battery:
        bd = bd - box(26.6, 6.6, 35.0, (0, 19, 35.0 / 2 - 0.5))
    return bd, (tw, th)

# ---------------- dock: all black ----------------
def dock():
    bd = body()[0]
    foot = bd.slice(0.3)
    for z in (0.8, 1.4, 2.0, 2.5):
        foot = foot + bd.slice(z)
    pocket = foot.offset(0.6, JoinType.Round)
    outer = foot.offset(7.0, JoinType.Round).hull()
    H, D = 7.0, 2.4
    base = M.batch_hull([M.extrude(outer, H - 1.4),
                         M.extrude(foot.offset(5.6, JoinType.Round).hull(), 0.01).translate((0, 0, H))])
    base -= M.extrude(pocket, D + 1).translate((0, 0, H - D))
    base -= rbox(7.5, 70, 8, 1.5, (0, 35, H - D))
    base -= cyl(H, 9.0, c=(0, 0, H - D - 3))
    bb = np.array(outer.bounds())
    for x in (bb[0] + 12, bb[2] - 12):
        for y in (bb[1] + 12, bb[3] - 12):
            base -= cyl(1.2, 4.2, c=(x, y, -0.2), seg=48)
    return black(base)

# ---------------- export ----------------
def coloured_mesh(m):
    mesh = m.simplify(0.01).to_mesh()
    v = np.asarray(mesh.vert_properties)[:, :3]
    f = np.asarray(mesh.tri_verts)
    ri = np.asarray(mesh.run_index) // 3
    col = np.zeros(len(f), dtype=np.int8)
    for k, oid in enumerate(np.asarray(mesh.run_original_id)):
        if int(oid) in BLACK_IDS:
            col[ri[k]:ri[k + 1]] = 1
    return v, f, col

def write_3mf(path, objs, title):
    """objs: list of (name, v, f, colours, (tx, ty))"""
    out = ['<?xml version="1.0" encoding="UTF-8"?>',
           '<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02" '
           'xmlns:m="http://schemas.microsoft.com/3dmanufacturing/material/2015/02">',
           f'<metadata name="Title">{title}</metadata>', '<metadata name="Designer">Original design</metadata>',
           '<resources>', f'<m:colorgroup id="1"><m:color color="{WHITE}"/><m:color color="{BLACK}"/></m:colorgroup>']
    for i, (name, v, f, col, _) in enumerate(objs, 2):
        base = 1 if col.mean() > 0.5 else 0          # object default = majority colour
        out.append(f'<object id="{i}" name="{name}" type="model" pid="1" pindex="{base}"><mesh><vertices>')
        out += [f'<vertex x="{a:.6f}" y="{bb:.6f}" z="{c:.6f}"/>' for a, bb, c in v]
        out.append('</vertices><triangles>')
        for (a, bb, c), k in zip(f, col):
            out.append(f'<triangle v1="{a}" v2="{bb}" v3="{c}"/>' if k == base
                       else f'<triangle v1="{a}" v2="{bb}" v3="{c}" pid="1" p1="{k}"/>')
        out.append('</triangles></mesh></object>')
    out.append('</resources><build>')
    for i, (_, _, _, _, t) in enumerate(objs, 2):
        out.append(f'<item objectid="{i}" transform="1 0 0 0 1 0 0 0 1 {t[0]} {t[1]} 0"/>')
    out.append('</build></model>')
    ct = ('<?xml version="1.0" encoding="UTF-8"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
          '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
          '<Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/></Types>')
    rels = ('<?xml version="1.0" encoding="UTF-8"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
            '<Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>')
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('[Content_Types].xml', ct)
        z.writestr('_rels/.rels', rels)
        z.writestr('3D/3dmodel.model', '\n'.join(out))

if __name__ == '__main__':
    out = sys.argv[1]
    body_std, tsize = body()
    parts = {'Zoro_Helmet': helmet(), 'Zoro_Visor_Ring': bezel(), 'Zoro_Body': body_std,
             'Zoro_Body_BatteryBackpack': body(True)[0], 'Zoro_Charging_Dock': dock()}
    print('ZORO text size mm', np.round(tsize, 2))
    meshes = {}
    for n, p in parts.items():
        v, f, col = coloured_mesh(p)
        mn, mx = v.min(0), v.max(0)
        v = v - [(mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, mn[2]]
        meshes[n] = (v, f, col)
        print(f'{n:28s} vol {p.volume()/1000:5.1f} cm3  genus {p.genus()}  black faces {col.mean()*100:5.1f}%  size {np.round(mx-mn,1)}')
        write_3mf(f'{out}/{n}.3mf', [(n, v, f, col, (128, 128))], n)
    np.save(f'{out}/_zoro_meshes.npy', meshes, allow_pickle=True)
    plates = {
        'PLATE_1_Zoro_Standard': [('Zoro_Helmet', (68, 188)), ('Zoro_Body', (186, 188)),
                                  ('Zoro_Visor_Ring', (68, 72)), ('Zoro_Charging_Dock', (186, 70))],
        'PLATE_2_Zoro_Battery': [('Zoro_Helmet', (68, 188)), ('Zoro_Body_BatteryBackpack', (186, 188)),
                                 ('Zoro_Visor_Ring', (68, 72)), ('Zoro_Charging_Dock', (186, 70))],
    }
    for pn, items in plates.items():
        write_3mf(f'{out}/{pn}.3mf', [(n, *meshes[n], xy) for n, xy in items], pn)
        bxs = []
        for n, (x, y) in items:
            v = meshes[n][0]; hx, hy = np.ptp(v[:, 0]) / 2, np.ptp(v[:, 1]) / 2
            assert x - hx >= 5 and y - hy >= 5 and x + hx <= 251 and y + hy <= 251, (pn, n)
            bxs.append((x - hx, y - hy, x + hx, y + hy))
        for i in range(len(bxs)):
            for j in range(i + 1, len(bxs)):
                A, B = bxs[i], bxs[j]
                assert A[2] + 3 <= B[0] or B[2] + 3 <= A[0] or A[3] + 3 <= B[1] or B[3] + 3 <= A[1], (pn, i, j)
        print(pn, 'fits the P2S bed')
