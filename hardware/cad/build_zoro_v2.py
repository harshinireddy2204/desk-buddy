"""ZORO v2: AMS-free body. The body prints in white only, and the black details
(boots, backpack, chest plate) print together in black only, then peg + glue on.
Zero filament swaps. Helmet, visor ring and dock are unchanged from v1.
"""
import sys, os, numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import build_orbit as b
import build_zoro as z
from build_orbit import M, sphere, cyl, box, hull, rbox, rprism, capsule
from manifold3d import CrossSection, FillRule
from matplotlib.textpath import TextPath
from matplotlib.font_manager import FontProperties

TOP = 42.0
BOOT_FACE_Y = -25.0           # legs end here; boots glue onto this face
PANEL = dict(w=26.0, h=10.5, t=1.6, zc=28.25)
PEG_BOOT = (4.0, 3.5)         # diameter, length (on the legs)
PEG_PACK = (3.0, 3.0)         # diameter, length (on the torso back)
PEG_PACK_Z = 35.5             # above the battery bay
CLR = 0.3                     # hole clearance on diameter

def peg(d, L):
    r = d / 2
    return cyl(L - 0.4, r, seg=48) + cyl(0.4, r, r - 0.4, c=(0, 0, L - 0.4), seg=48)   # 0.4 mm tip chamfer

def hole(d, L, mouth=0.5):
    r = d / 2
    return cyl(L, r, c=(0, 0, -0.01), seg=48) + cyl(mouth + 0.01, r + mouth, r, c=(0, 0, -0.01), seg=48)  # lead-in

def pack_shape():
    return hull(rbox(32, 11, 40, 4, (0, 19, 18)), rprism(32, 11, 4, 0, 18, 0, 19))

def groove():
    return rbox(7, 40, 10, 1, (0, 20, 0))

# ---------------- white body ----------------
def body_white():
    hips = hull(rbox(46, 34, 14, 5, (0, 0, 7)), rprism(46, 34, 5, 0, 7))
    legs = [hull(capsule((x, -6, 6), (x, -26, 6), 6.5), cyl(6, 6.5, c=(x, -6, 0)), cyl(6, 6.5, c=(x, -26, 0)))
            ^ box(30, 60, 12.5, (x, -16, 6.25)) for x in (-11, 11)]
    legs = [l ^ box(40, 40, 40, (0, BOOT_FACE_Y + 20, 20)) for l in legs]        # flat end face at y=-25
    torso = rbox(44, 30, 30, 8, (0, 1, 27))
    arms = [capsule((s * 21, -2, 37), (s * 27.5, -7, 6.5), 5.5) for s in (-1, 1)]
    hands = [hull(sphere(6.6, (s * 27.5, -7, 6.6)), cyl(0.5, 6.6, c=(s * 27.5, -7, 0)),
                  sphere(5.9, (s * 26.6, -6.4, 12.5))) for s in (-1, 1)]
    bd = hips + torso
    for p in legs + arms + hands:
        bd = bd + p
    bd = bd ^ box(200, 200, 200, (0, 0, 100))
    bd = bd + cyl(2, b.TUBE_OD / 2 + 3, b.TUBE_OD / 2, c=(0, 0, TOP - 2)) + cyl(b.TUBE_H + 1, b.TUBE_OD / 2, c=(0, 0, TOP - 1))
    # pegs: legs -> boots, torso back -> backpack
    d, L = PEG_BOOT
    for x in (-11, 11):
        bd = bd + peg(d, L).rotate([90, 0, 0]).translate((x, BOOT_FACE_Y + 0.01, 6))
    d, L = PEG_PACK
    for x in (-8, 8):
        bd = bd + peg(d, L + 0.5).rotate([-90, 0, 0]).translate((x, 15.5, PEG_PACK_Z))
    # shallow pocket that locates the chest plate
    p = PANEL
    bd = bd - box(p['w'] + 0.4, 1.2, p['h'] + 0.4, (0, -14, p['zc']))   # 0.6 mm deep into the torso front
    # cable channel + groove
    bd = bd - cyl(TOP + b.TUBE_H + 5, b.TUBE_ID / 2, c=(0, 0, -1))
    bd = bd - groove()
    return bd

# ---------------- black parts ----------------
def boot(x):
    shell = hull(rbox(15.6, 11.3, 13, 3.5, (x, -30.65, 6.5)), rprism(15.6, 11.3, 3.5, 0, 6.5, x, -30.65),
                 box(15.6, 0.01, 13, (x, BOOT_FACE_Y - 0.005, 6.5)))
    shell = shell ^ box(40, 40, 40, (0, -30, 20))
    d, L = PEG_BOOT
    shell = shell - hole(d + CLR, L + 0.6).rotate([90, 0, 0]).translate((x, BOOT_FACE_Y, 6))
    # print standing on the flat back face (the face that glues to the leg)
    s = shell.rotate([-90, 0, 0])
    bb = s.bounding_box()
    return s.translate((-(bb[0] + bb[3]) / 2, -(bb[1] + bb[4]) / 2, -bb[2]))

def backpack(battery=False):
    body = body_white()
    pk = pack_shape() - body.translate((0, 0.2, 0)) - groove()
    d, L = PEG_PACK
    for x in (-8, 8):
        pk = pk - hole(d + CLR, L + 1.1, mouth=0.9).rotate([-90, 0, 0]).translate((x, 15.4, PEG_PACK_Z))
    if battery:
        pk = pk - box(26.6, 6.6, 33.0, (0, 19.2, 33.0 / 2 - 0.5))   # LiPo up to 26 x 31 x 6 mm (e.g. 602530)
    pk = pk ^ box(200, 200, 200, (0, 0, 100))
    bb = pk.bounding_box()
    return pk.translate((-(bb[0] + bb[3]) / 2, -(bb[1] + bb[4]) / 2, -bb[2]))

def chest_plate():
    p = PANEL
    plate = rprism(p['w'], p['h'], 1.5, 0, p['t'])
    tp = TextPath((0, 0), 'ZORO', size=80.0, prop=FontProperties(family='DejaVu Sans', weight='bold'))
    raw = [np.asarray(q)[:-1] for q in tp.to_polygons() if len(q) > 3]
    cs = CrossSection(raw, FillRule.EvenOdd)
    x0, y0, x1, y1 = cs.bounds()
    sc = min(19.5 / (x1 - x0), 6.6 / (y1 - y0))
    cs = cs.translate((-(x0 + x1) / 2, -(y0 + y1) / 2)).scale((sc, sc))
    # stencil bridges through every letter counter so the inner islands stay attached
    def area(pts):
        x, y = pts[:, 0], pts[:, 1]; return 0.5 * (np.dot(x, np.roll(y, 1)) - np.dot(y, np.roll(x, 1)))
    cx0 = -(x0 + x1) / 2; cy0 = -(y0 + y1) / 2
    outer_sign = np.sign(area(raw[0]))
    bridges = []
    for q in raw:
        if np.sign(area(q)) != outer_sign:               # inner contour = counter
            qx = (q[:, 0] + cx0) * sc
            xc = (qx.min() + qx.max()) / 2
            bridges.append(CrossSection.square((1.0, 12.0), True).translate((xc, 0)))
    if bridges:
        br = bridges[0]
        for bq in bridges[1:]:
            br = br + bq
        cs = cs - br
    cs = cs.mirror((1, 0))                                # printed face down: mirror so it reads right
    plate = plate - M.extrude(cs, p['t'] + 2).translate((0, 0, -1))
    return plate, len(bridges)

if __name__ == '__main__':
    out = sys.argv[1]
    W = body_white()
    plate, nb = chest_plate()
    parts = {
        'Zoro_v2_Body_WHITE': W,
        'Zoro_v2_Boot_L_BLACK': boot(-11), 'Zoro_v2_Boot_R_BLACK': boot(11),
        'Zoro_v2_Backpack_BLACK': backpack(), 'Zoro_v2_Backpack_Battery_BLACK': backpack(True),
        'Zoro_v2_Chest_Plate_BLACK': plate,
    }
    print('stencil bridges', nb)
    meshes = {}
    for n, p in parts.items():
        mesh = p.simplify(0.01).to_mesh()
        v = np.asarray(mesh.vert_properties)[:, :3]; f = np.asarray(mesh.tri_verts)
        mn, mx = v.min(0), v.max(0); v = v - [(mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, mn[2]]
        col = np.full(len(f), 1 if 'BLACK' in n else 0, dtype=np.int8)
        meshes[n] = (v, f, col)
        print(f'{n:32s} vol {p.volume()/1000:5.1f} cm3 genus {p.genus()} size {np.round(mx-mn,1)}')
    np.save(f'{out}/_v2.npy', meshes, allow_pickle=True)
    z.write_3mf(f'{out}/PRINT_A_Zoro_Body_WHITE_only.3mf', [('Zoro_Body_WHITE', *meshes['Zoro_v2_Body_WHITE'], (128, 128))], 'Zoro body, white only')
    blk = [('Boot_L', *meshes['Zoro_v2_Boot_L_BLACK'], (95, 150)), ('Boot_R', *meshes['Zoro_v2_Boot_R_BLACK'], (125, 150)),
           ('Chest_Plate', *meshes['Zoro_v2_Chest_Plate_BLACK'], (110, 115))]
    z.write_3mf(f'{out}/PRINT_B_Zoro_Black_Parts.3mf', blk + [('Backpack', *meshes['Zoro_v2_Backpack_BLACK'], (165, 135))], 'Zoro black parts')
    z.write_3mf(f'{out}/PRINT_B_Zoro_Black_Parts_BATTERY.3mf', blk + [('Backpack_Battery', *meshes['Zoro_v2_Backpack_Battery_BLACK'], (165, 135))], 'Zoro black parts, battery backpack')
    print('written')
