"""Orbit-style astronaut desk robot for the Waveshare ESP32-S3-Touch-AMOLED-1.75.
Original design. Three parts: helmet (head back shell), visor bezel, body.
Board: 48.96 mm OD x 10.40 mm deep. Units: mm.
"""
import numpy as np, zipfile, sys
from manifold3d import Manifold, Mesh

SEG = 128
M = Manifold

def sphere(r, c=(0, 0, 0)):
    return M.sphere(r, SEG).translate(c)

def cyl(h, r, r2=None, c=(0, 0, 0), seg=SEG):
    return M.cylinder(h, r, r if r2 is None else r2, seg).translate(c)

def box(sx, sy, sz, c=(0, 0, 0)):
    return M.cube([sx, sy, sz], True).translate(c)

def hull(*parts):
    return M.batch_hull(list(parts))

def rbox(sx, sy, sz, r, c=(0, 0, 0)):
    x, y, z = sx / 2 - r, sy / 2 - r, sz / 2 - r
    pts = [sphere(r, (c[0] + i * x, c[1] + j * y, c[2] + k * z))
           for i in (-1, 1) for j in (-1, 1) for k in (-1, 1)]
    return hull(*pts)

def rprism(sx, sy, r, z0, z1, cx=0, cy=0):
    x, y = sx / 2 - r, sy / 2 - r
    return hull(*[cyl(z1 - z0, r, c=(cx + i * x, cy + j * y, z0)) for i in (-1, 1) for j in (-1, 1)])

def capsule(p1, p2, r):
    return hull(sphere(r, p1), sphere(r, p2))

def stadium_z(w, d, h, c):  # slot lying in XZ, extruded along Y (axis Y), width w (X), depth d (Z)
    r = d / 2
    a = cyl(h, r, c=(0, 0, 0)).rotate([90, 0, 0])
    a1 = a.translate((c[0] - (w / 2 - r), c[1] + h / 2, c[2]))
    a2 = a.translate((c[0] + (w / 2 - r), c[1] + h / 2, c[2]))
    return hull(a1, a2)

# ---------------- key dimensions ----------------
BOARD_D, BOARD_T = 48.96, 10.40
POCKET_R = (BOARD_D + 0.6) / 2        # 24.78 radial clearance 0.3
POCKET_DEPTH = 10.5
R_HELMET = 34.0
CZ = 22.0                              # sphere centre height (print orientation)
FRONT_Z = 34.0                         # front face plane (cut)
FRONT_R = (R_HELMET**2 - (FRONT_Z - CZ)**2) ** 0.5   # 31.8
PIN_R, PIN_D, PIN_HOLE_D, PIN_L = 28.3, 3.0, 3.3, 4.0
WINDOW_D = 45.4
BEZEL_T = 2.2
# neck / cable
TUBE_OD, TUBE_ID, TUBE_H = 20.0, 16.4, 7.0
BORE_D, BORE_DEPTH = TUBE_OD + 0.6, 6.0
SLOT_W, SLOT_T = 16.0, 11.0            # USB-C plug passage into head
SLOT_Z = 27.5                          # centre of slot (print Z) = board edge region

# ================= HELMET (printed back-down, opening up) =================
def helmet():
    shell = sphere(R_HELMET, (0, 0, CZ))
    shell = shell ^ box(200, 200, FRONT_Z, (0, 0, FRONT_Z / 2))   # flat back at z=0, front at FRONT_Z
    # board pocket
    shell -= cyl(POCKET_DEPTH + 1, POCKET_R, c=(0, 0, FRONT_Z - POCKET_DEPTH))
    # speaker recess + wiring space behind board
    shell -= rbox(32, 24, 17.5, 3, (0, 0, FRONT_Z - POCKET_DEPTH - 17.5 / 2 + 1))
    # speaker grille (back of helmet)
    for i in range(-2, 3):
        for j in range(-2, 3):
            if i * i + j * j <= 5:
                shell -= cyl(12, 1.1, c=(i * 4.2, j * 4.2, -1), seg=24)
    # bezel pin holes
    for a in (90, 210, 330):
        t = np.radians(a)
        shell -= cyl(PIN_L + 1.5, PIN_HOLE_D / 2, c=(PIN_R * np.cos(t), PIN_R * np.sin(t), FRONT_Z - PIN_L - 1), seg=32)
    # neck bore (use-down = print -Y)
    ysurf = -((R_HELMET**2 - (SLOT_Z - CZ)**2) ** 0.5)
    bore = cyl(BORE_DEPTH + 10, BORE_D / 2).rotate([90, 0, 0])   # along -Y
    tip = cyl(BORE_DEPTH + 10, 0.4).rotate([90, 0, 0]).translate((0, 0, BORE_D / 2 * 1.41))
    bore = hull(bore, tip)                                          # teardrop: support-free
    shell -= bore.translate((0, ysurf + BORE_DEPTH, SLOT_Z))
    # USB-C plug passage from bore floor into pocket
    shell -= _slot(ysurf + BORE_DEPTH + 0.5)
    # decorative helmet rim groove near front
    groove = cyl(1.2, FRONT_R + 1, c=(0, 0, FRONT_Z - 5)) - cyl(1.2, FRONT_R - 0.8, c=(0, 0, FRONT_Z - 5))
    shell -= groove
    return shell

def _slot(y_start):
    # slot body along Y from y_start (bore floor) up into pocket (y = -POCKET_R + 4)
    r = SLOT_T / 2
    length = (-POCKET_R + 4) - y_start + 2
    c = cyl(length, r).rotate([-90, 0, 0])  # along +Y
    a1 = c.translate((-(SLOT_W / 2 - r), y_start - 1, SLOT_Z))
    a2 = c.translate(((SLOT_W / 2 - r), y_start - 1, SLOT_Z))
    s = hull(a1, a2)
    # keep slot below the board front (do not cut through front face)
    return s ^ box(100, 100, FRONT_Z - 0.01, (0, 0, (FRONT_Z - 0.01) / 2))

# ================= VISOR BEZEL (printed face-down) =================
def bezel():
    ring = cyl(BEZEL_T, FRONT_R) - cyl(BEZEL_T + 2, WINDOW_D / 2, c=(0, 0, -1))
    # soft chamfer on the visible window edge (face-down => z=0 is the visible face)
    ring -= cyl(0.8, WINDOW_D / 2 + 0.8, WINDOW_D / 2, c=(0, 0, 0))
    # outer edge round-over (visible side)
    ring -= (cyl(0.8, FRONT_R + 2, c=(0, 0, 0)) - cyl(0.8, FRONT_R - 0.8, FRONT_R, c=(0, 0, 0)))
    for a in (90, 210, 330):
        t = np.radians(a)
        ring += cyl(PIN_L, PIN_D / 2, c=(PIN_R * np.cos(t), -PIN_R * np.sin(t), BEZEL_T), seg=32)
    return ring

# ================= BODY (printed upright) =================
def body(battery=False):
    hips = hull(rbox(46, 34, 14, 5, (0, 0, 7)), rprism(46, 34, 5, 0, 7))   # straight walls at the bed
    legs = [hull(capsule((x, -6, 6), (x, -26, 6), 6.5), cyl(6, 6.5, c=(x, -6, 0)), cyl(6, 6.5, c=(x, -26, 0))) ^ box(30, 60, 12.5, (x, -16, 6.25)) for x in (-11, 11)]
    boots = [hull(rbox(15, 12, 9, 3.5, (x, -30, 4.5)), rprism(15, 12, 3.5, 0, 4.5, x, -30)) for x in (-11, 11)]
    torso = rbox(44, 30, 30, 8, (0, 1, 27))
    chest = rbox(22, 4, 12, 1.5, (0, -14, 28))
    pack = hull(rbox(32, 11, 40, 4, (0, 19, 18)), rprism(32, 11, 4, 0, 18, 0, 19))
    arms = [capsule((s * 21, -2, 37), (s * 27.5, -7, 6.5), 5.5) for s in (-1, 1)]
    hands = [hull(sphere(6.3, (s * 27.5, -7, 6.3)), cyl(0.5, 6.3, c=(s * 27.5, -7, 0))) for s in (-1, 1)]  # mitten resting flat on the desk
    b = hips + torso + chest + pack
    for p in legs + boots + arms + hands:
        b += p
    b = b ^ box(200, 200, 200, (0, 0, 100))   # flat bottom
    # chest buttons
    for i, x in enumerate((-6, 0, 6)):
        b += cyl(1.2, 1.8, seg=32).rotate([90, 0, 0]).translate((x, -15.8, 28.5))
    # neck tube
    top = 42.0
    b += cyl(TUBE_H + 1, TUBE_OD / 2, c=(0, 0, top - 1))
    b += cyl(2, TUBE_OD / 2 + 3, TUBE_OD / 2, c=(0, 0, top - 2))  # fillet collar
    # cable channel straight down
    b -= cyl(top + TUBE_H + 5, TUBE_ID / 2, c=(0, 0, -1))
    # underside groove from channel to back edge for the cable
    b -= rbox(7, 40, 10, 1, (0, 20, 0))
    if battery:
        # LiPo bay inside the backpack, open at the bottom (fits up to 26 x 33 x 6 mm,
        # e.g. 602530 ~400 mAh). Wires drop into the cable groove,
        # which already runs under the backpack to the central channel.
        b -= box(26.6, 6.6, 35.0, (0, 19, 35.0 / 2 - 0.5))
    return b

# ================= CHARGING DOCK =================
def dock():
    from manifold3d import CrossSection, JoinType
    bd = body()
    foot = bd.slice(0.3)
    for z in (0.8, 1.4, 2.0, 2.5):                 # widest outline within pocket depth
        foot = foot + bd.slice(z)
    pocket = foot.offset(0.6, JoinType.Round)
    outer_cs = foot.offset(7.0, JoinType.Round).hull()
    H, D = 7.0, 2.4
    base = M.extrude(outer_cs, H)
    # soft top edge: subtract a thin chamfer band
    top = M.extrude(foot.offset(5.6, JoinType.Round).hull(), 0.01)
    base = M.batch_hull([M.extrude(outer_cs, H - 1.4), top.translate((0, 0, H))])
    base -= M.extrude(pocket, D + 1).translate((0, 0, H - D))
    # cable channel: centre -> rear, under the body groove
    base -= rbox(7.5, 70, 8, 1.5, (0, 35, H - D))
    # USB plug clearance at the centre (plug stands up into the body channel)
    base -= cyl(H, 9.0, c=(0, 0, H - D - 3))
    # felt/rubber feet recesses
    bb = np.array(outer_cs.bounds())
    for x in (bb[0] + 12, bb[2] - 12):
        for y in (bb[1] + 12, bb[3] - 12):
            base -= cyl(1.2, 4.2, c=(x, y, -0.2), seg=48)
    return base

def to_mesh(m):
    mesh = m.to_mesh()
    v = np.asarray(mesh.vert_properties)[:, :3]
    f = np.asarray(mesh.tri_verts)
    return v, f

def write_3mf(path, objs):
    """objs: list of (name, vertices, faces, (tx,ty,tz))"""
    model = ['<?xml version="1.0" encoding="UTF-8"?>',
             '<model unit="millimeter" xml:lang="en-US" xmlns="http://schemas.microsoft.com/3dmanufacturing/core/2015/02">',
             '<metadata name="Title">Orbit-style astronaut (Waveshare ESP32-S3-Touch-AMOLED-1.75)</metadata>',
             '<metadata name="Designer">Original design</metadata>', '<resources>']
    for i, (name, v, f, _) in enumerate(objs, 1):
        model.append(f'<object id="{i}" name="{name}" type="model"><mesh><vertices>')
        model += [f'<vertex x="{a:.6f}" y="{b:.6f}" z="{c:.6f}"/>' for a, b, c in v]
        model.append('</vertices><triangles>')
        model += [f'<triangle v1="{a}" v2="{b}" v3="{c}"/>' for a, b, c in f]
        model.append('</triangles></mesh></object>')
    model.append('</resources><build>')
    for i, (_, _, _, t) in enumerate(objs, 1):
        model.append(f'<item objectid="{i}" transform="1 0 0 0 1 0 0 0 1 {t[0]} {t[1]} {t[2]}"/>')
    model.append('</build></model>')
    ct = ('<?xml version="1.0" encoding="UTF-8"?><Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">'
          '<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>'
          '<Default Extension="model" ContentType="application/vnd.ms-package.3dmanufacturing-3dmodel+xml"/></Types>')
    rels = ('<?xml version="1.0" encoding="UTF-8"?><Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">'
            '<Relationship Target="/3D/3dmodel.model" Id="rel0" Type="http://schemas.microsoft.com/3dmanufacturing/2013/01/3dmodel"/></Relationships>')
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        z.writestr('[Content_Types].xml', ct)
        z.writestr('_rels/.rels', rels)
        z.writestr('3D/3dmodel.model', '\n'.join(model))

if __name__ == '__main__':
    out = sys.argv[1]
    parts = {'Orbit_Helmet': helmet(), 'Orbit_Visor_Bezel': bezel(), 'Orbit_Body': body(),
             'Orbit_Body_BatteryBackpack': body(True), 'Orbit_Charging_Dock': dock()}
    meshes = {}
    for n, p in parts.items():
        print(n, 'volume cm3 %.1f' % (p.volume() / 1000), 'genus', p.genus(), 'bbox', np.round(np.array(p.bounding_box()), 1))
        meshes[n] = to_mesh(p.simplify(0.01))
    np.save(out + '/_meshes.npy', {k: (v, f) for k, (v, f) in meshes.items()}, allow_pickle=True)
    # centre each part, write single-part files, then full P2S plates (256 x 256 mm bed)
    centred = {}
    for n, (v, f) in meshes.items():
        mn, mx = v.min(0), v.max(0)
        centred[n] = (v - [(mn[0] + mx[0]) / 2, (mn[1] + mx[1]) / 2, mn[2]], f)
        write_3mf(f'{out}/{n}.3mf', [(n, *centred[n], (128, 128, 0))])
    plates = {
        'PLATE_1_Orbit_Standard_(helmet+bezel+body+dock)': [
            ('Orbit_Helmet', (68, 188)), ('Orbit_Body', (186, 188)),
            ('Orbit_Visor_Bezel', (68, 72)), ('Orbit_Charging_Dock', (186, 70))],
        'PLATE_2_Orbit_Battery_(helmet+bezel+battery body+dock)': [
            ('Orbit_Helmet', (68, 188)), ('Orbit_Body_BatteryBackpack', (186, 188)),
            ('Orbit_Visor_Bezel', (68, 72)), ('Orbit_Charging_Dock', (186, 70))],
    }
    for pn, items in plates.items():
        write_3mf(f'{out}/{pn}.3mf', [(n, *centred[n], (x, y, 0)) for n, (x, y) in items])
        # footprint check: every part inside the bed with 5 mm margin, no overlaps
        boxes = []
        for n, (x, y) in items:
            v = centred[n][0]; hx, hy = (v[:, 0].max() - v[:, 0].min()) / 2, (v[:, 1].max() - v[:, 1].min()) / 2
            boxes.append((x - hx, y - hy, x + hx, y + hy))
            assert x - hx >= 5 and y - hy >= 5 and x + hx <= 251 and y + hy <= 251, (pn, n)
        for i in range(len(boxes)):
            for j in range(i + 1, len(boxes)):
                A, B = boxes[i], boxes[j]
                assert A[2] + 3 <= B[0] or B[2] + 3 <= A[0] or A[3] + 3 <= B[1] or B[3] + 3 <= A[1], (pn, i, j)
        print(pn, 'fits P2S bed, no overlaps')
    print('written')
