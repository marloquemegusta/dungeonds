"""PROTOTIPO (prueba minima de arte): Sor Leonor SALE por el vientre de una Monja de cera ("la puerta del vientre").

La Monja (huesped) reza de pie; el vientre se abre por una raja vertical y dos hojas (como una puerta de dos hojas con
bisagra en los costados) giran hacia fuera, tiradas por las manos negras de Leonor (la Super Monja). Sin sangre: el corte
es cera clara y saltan virutas. Leonor sale agachada y deja a la Monja detras, como un cascaron abierto.

Pensado para crecer a animacion completa: todo va por datos.
  HOST   = el que se abre (fbx + accion + fotograma + escala)
  GUEST  = el que sale (fbx + accion + escala)
  ANCHOR = punto comun del suelo (x, y) donde esta el huesped
  KEYS   = lista de fotogramas (apertura de las hojas en grados, separacion, pose del invitado, ...); hoy 3 (F1..F3),
           mas adelante se interpolan entre ellos.

Una direccion (la camara mira desde +X,-Y: az 45, como los remates); el huesped mira a camara (FACE_DEG).
Uso (Blender -b, ver regen en la cabecera del informe):
  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup -P tools/characters/proto_salida_leonor.py -- <raiz_modelos> <salida> [fotogramas 1-based, opcional]
  QUICK=1       vistas Workbench rapidas en <salida>/quick/
  GLB_DIR=<dir> un GLB por fotograma (fNN.glb) para tools/lab/fast/export_scene_fast.cjs
"""
import sys, os, math
import numpy as np
import bpy, bmesh
from mathutils import Vector, Matrix

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
A_ = sys.argv[sys.argv.index('--') + 1:]
ROOT, OUT = A_[0], A_[1]
ONLY = [int(x) - 1 for x in A_[2].split(',')] if len(A_) > 2 else None
GLB_DIR = os.environ.get('GLB_DIR')
QUICK = os.environ.get('QUICK') == '1'
E = lambda k, d: float(os.environ.get(k, d))

import ds_remate_exvoto_lib as L
from ds_remate_exvoto_lib import flat_mat, update, load_action, make_char, capture, apply_basis, bone_world, set_bone_world, \
    head_world, tail_world, setup_render, place_cam, render_to, bake
V = Vector
P = 'mixamorig:'
L.CELL = (160, 160)
L.PPM = 38.0
for _o in list(bpy.data.objects):
    bpy.data.objects.remove(_o, do_unlink=True)
CAM = setup_render()

# ------------------------------------------------------------------------------------------------ datos
HOST = dict(fbx=os.environ.get('HOST_FBX', 'C:/codexlocal/dungeonds/assets/models/characters/exvoto/exvoto_pray_stand.fbx'),
            act=os.environ.get('HOST_FBX', 'C:/codexlocal/dungeonds/assets/models/characters/exvoto/exvoto_pray_stand.fbx'), frame=int(E('HOST_FRAME', 30)), scale=E('HOST_SCALE', 100.0))
GUEST = dict(fbx=ROOT + '/assets/models/characters/exvoto_super_monja/exvoto_super_monja_walk.fbx',
             act=ROOT + '/assets/models/characters/exvoto_super_monja/exvoto_super_monja_walk.fbx', frame=1, scale=1.0)
ANCHOR = V((0.0, 0.0, 0.0))
FACE_DEG = E('FACE_DEG', 0.0)         # el hueso del pie apunta atras en estos rigs: +180 para mirar a camara
GUEST_FACE_DEG = E('GUEST_FACE_DEG', 0.0)          # giro extra del huesped respecto a "mirando a camara"
CAM_AZ = 45.0 + E('YAW_DEG', 45.0)     # orientacion de la escena en el mundo (para que la vista d0 del lab vea al huesped de frente)
CDIR = V((math.sin(math.radians(CAM_AZ)), -math.cos(math.radians(CAM_AZ)), 0.0))     # hacia la camara
UDIR = V((math.cos(math.radians(CAM_AZ)), math.sin(math.radians(CAM_AZ)), 0.0))      # derecha de la camara

# belleza del vientre (en metros del huesped; se ajusta al medir)
BELLY_T = E('BELLY_T', -0.05)      # z del vientre = lerp(Hips, Spine1, T)
DOOR_W = E('DOOR_W', 0.08)        # medio ancho de cada hoja
DOOR_H = E('DOOR_H', 0.10)        # medio alto de la apertura

NF = 40

# ------------------------------------------------------------------------------------------------ utilidades
MAT_CORTE = flat_mat('cera_corte', (0.80, 0.74, 0.60, 1.0))     # cera clara de la seccion
MAT_HUECO = flat_mat('cera_hueco', (0.17, 0.12, 0.09, 1.0))     # interior hueco, cera oscura apagada


def smooth(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3 - 2 * t)


def rot_axis(ch, name, axis, deg):
    """Gira el hueso (y sus hijos) alrededor de su cabeza sobre un eje de mundo."""
    Mw = bone_world(ch, name)
    h = Mw.translation.copy()
    R = Matrix.Rotation(math.radians(deg), 4, axis)
    set_bone_world(ch, name, Matrix.Translation(h) @ R @ Matrix.Translation(-h) @ Mw)


def aim_to(ch, name, target):
    Mw = bone_world(ch, name)
    head = Mw.translation.copy()
    cur = (Mw.to_3x3() @ V((0, 1, 0))).normalized()
    want = (target - head).normalized()
    q = cur.rotation_difference(want).to_matrix().to_4x4()
    set_bone_world(ch, name, Matrix.Translation(head) @ q @ Matrix.Translation(-head) @ Mw)


# ------------------------------------------------------------------------------------------------ personajes
host = make_char(HOST['fbx'], 0, 0.01 * HOST['scale'], (0, 0, 0))
guest = make_char(GUEST['fbx'], 0, 0.01 * GUEST['scale'], (0, 0, 0))
L.ACT['host'] = load_action(HOST['act'], 'host_act')
L.ACT['guest'] = load_action(GUEST['act'], 'guest_act')
print('HOST arm scale', tuple(host.arm.scale), 'GUEST arm scale', tuple(guest.arm.scale))
host_basis = capture(host, 'host', HOST['frame'])
guest_basis = capture(guest, 'guest', GUEST['frame'])
apply_basis(host, host_basis)
apply_basis(guest, guest_basis)


def forward_of(ch):
    f = tail_world(ch, 'LeftToeBase') - head_world(ch, 'LeftFoot')
    f.z = 0
    return f.normalized()


# orientar al huesped hacia la camara
fw = forward_of(host)
rz = math.degrees(math.atan2(CDIR.y, CDIR.x) - math.atan2(fw.y, fw.x)) + FACE_DEG
host.root.rotation_euler = (0, 0, math.radians(rz))
host.root.location = ANCHOR
update()
print('HOST forward before', tuple(round(x, 2) for x in fw), 'after', tuple(round(x, 2) for x in forward_of(host)))
for nm in ('Hips', 'Spine', 'Spine1', 'Spine2', 'Head', 'LeftHand', 'RightHand', 'LeftFoot'):
    print('  host bone', nm, tuple(round(x, 3) for x in head_world(host, nm)))

hips = head_world(host, 'Hips')
ANCHOR = V((hips.x, hips.y, 0.0))     # punto comun en el suelo: bajo las caderas del huesped
spn1 = head_world(host, 'Spine1')
belly = hips.lerp(spn1, BELLY_T)


def loc(p):
    """mundo -> (a lateral derecha de camara, b hacia camara, z)"""
    d = p - ANCHOR
    return d.dot(UDIR), d.dot(CDIR), d.z


Z = V((0, 0, 1))
HK = E('HAND_K', 1.3)                 # manos de Leonor agrandadas (efecto de terror)
MAT_NEGRO = flat_mat('hueco_cera_oscura', (0.20, 0.08, 0.065, 1.0))
MAT_MANO = flat_mat('mano_negra', (0.07, 0.06, 0.06, 1.0))


def pw(f, pts):
    """interpolacion lineal a trozos [(f, v), ...]"""
    if f <= pts[0][0]:
        return pts[0][1]
    for (f0, v0), (f1, v1) in zip(pts, pts[1:]):
        if f <= f1:
            return v0 + (v1 - v0) * (f - f0) / float(f1 - f0)
    return pts[-1][1]


# ------------------------------------------------------------------------------------------------ huesped: torso fijo + brazos animados
HM = host.mesh
HM.hide_render = True
_hg = {g.index: g.name.replace(P, '') for g in HM.vertex_groups}
NHV = len(HM.data.vertices)
arm_w = np.zeros(NHV)
for v in HM.data.vertices:
    for g in v.groups:
        n = _hg[g.group]
        if 'Shoulder' in n or 'Arm' in n or 'Hand' in n:
            arm_w[v.index] += g.weight
arm_face = [bool(np.mean([arm_w[i] for i in p.vertices]) > 0.5) for p in HM.data.polygons]
print('caras de brazo', sum(arm_face), 'de', len(arm_face))
HA = {}
for _nm in ('Arm', 'ForeArm', 'Hand'):
    for _sd in ('Left', 'Right'):
        HA[_sd + _nm] = (tail_world(host, _sd + _nm) - head_world(host, _sd + _nm)).normalized()
HSIDE = {sd: (1.0 if loc(head_world(host, sd + 'Arm'))[0] > 0 else -1.0) for sd in ('Left', 'Right')}
print('lado de los brazos de la monja (a)', HSIDE)


def host_arms(t):
    """t=0 rezando, t=1 brazos caidos a los lados (hacia fuera y abajo)"""
    apply_basis(host, host_basis)
    for sd in ('Left', 'Right'):
        s = HSIDE[sd]
        d1 = {'Arm': (UDIR * s * E('ARM_OUT', 0.45) + CDIR * (-0.05) - Z).normalized(),
              'ForeArm': (UDIR * s * 0.12 + CDIR * 0.12 - Z).normalized()}
        d1['Hand'] = d1['ForeArm']
        for nm in ('Arm', 'ForeArm', 'Hand'):
            d = (HA[sd + nm] * (1.0 - t) + d1[nm] * t).normalized()
            aim_to(host, sd + nm, head_world(host, sd + nm) + d)


def keep_faces_obj(src_obj, keep_arm):
    b2 = bmesh.new()
    b2.from_mesh(src_obj.data)
    b2.faces.ensure_lookup_table()
    kill = [f for f in b2.faces if arm_face[f.index] != keep_arm]
    bmesh.ops.delete(b2, geom=kill, context='FACES')
    bmesh.ops.delete(b2, geom=[v for v in b2.verts if not v.link_faces], context='VERTS')
    return b2


def mesh_obj(name, b2, mats):
    me = bpy.data.meshes.new(name)
    b2.to_mesh(me)
    for m in mats:
        me.materials.append(m)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


host_arms(1.0)
host_final = bake(HM, 'host_final', ())
host_mat = host_final.data.materials[0]
bm = keep_faces_obj(host_final, False)
bpy.data.objects.remove(host_final, do_unlink=True)
wv = np.array([v.co[:] for v in bm.verts])
a_ = (wv - np.array(ANCHOR[:])) @ np.array(UDIR[:])
b_ = (wv - np.array(ANCHOR[:])) @ np.array(CDIR[:])
z_ = wv[:, 2]
bz = E('BZ', 0.70)
slab = (np.abs(z_ - bz) < 0.04)
BC = float((b_[slab].min() + b_[slab].max()) / 2)
BD = float((b_[slab].max() - b_[slab].min()) / 2)
A0 = E('A0', float((a_[slab].min() + a_[slab].max()) / 2))
print('TORSO slab a', round(float(a_[slab].min()), 3), round(float(a_[slab].max()), 3), 'b', round(float(b_[slab].min()), 3), round(float(b_[slab].max()), 3), 'bz', bz, 'A0', round(A0, 3), 'zmax', round(float(z_.max()), 3))


def vloc(co):
    d = co - ANCHOR
    return d.dot(UDIR) - A0, d.dot(CDIR), d.z


def plane_cut(bm, co, no):
    geom = bm.verts[:] + bm.edges[:] + bm.faces[:]
    bmesh.ops.bisect_plane(bm, geom=geom, dist=1e-5, plane_co=co, plane_no=no)


def world_pt(a, b, z):
    return ANCHOR + UDIR * (A0 + a) + CDIR * b + V((0, 0, z))


bm_src = bm.copy()
for da in (-DOOR_W, DOOR_W):
    plane_cut(bm, ANCHOR + UDIR * (A0 + da), UDIR)
for dz in (-DOOR_H, DOOR_H):
    plane_cut(bm, V((0, 0, bz + dz)), Z)
bm.faces.ensure_lookup_table()
hole = []
for f in bm.faces:
    a, b, z = vloc(f.calc_center_median())
    if abs(a) < DOOR_W - 1e-4 and abs(z - bz) < DOOR_H - 1e-4 and b > BC - 0.2 * BD:
        hole.append(f)
print('caras del hueco', len(hole))
bmesh.ops.delete(bm, geom=hole, context='FACES')
bmesh.ops.delete(bm, geom=[v for v in bm.verts if not v.link_faces], context='VERTS')
monja = mesh_obj('monja', bm, [host_mat])
bm.free()

from mathutils.bvhtree import BVHTree
from mathutils.interpolate import poly_3d_calc
bm_src.faces.ensure_lookup_table()
bvh = BVHTree.FromBMesh(bm_src)
uvl = bm_src.loops.layers.uv.active
NC, NR, MARG = 7, 20, 0.006
TH = E('PANEL_T', 0.03)
PANEL = {}
PAN_INFO = {}
MAT_COSTILLA = flat_mat('cera_costilla', (0.42, 0.27, 0.18, 1.0))


def ray_front(a, z):
    o = world_pt(a, BC + BD + 0.6, z)
    hit = bvh.ray_cast(o, -CDIR)
    if hit[0] is None:
        return None
    f = bm_src.faces[hit[2]]
    w = poly_3d_calc([v.co for v in f.verts], hit[0])
    uv = (sum(wi * l[uvl].uv.x for wi, l in zip(w, f.loops)), sum(wi * l[uvl].uv.y for wi, l in zip(w, f.loops)))
    return float((hit[0] - ANCHOR).dot(CDIR)), uv


def groove(j):
    return j % 5 == 2


for sd, s in (('L', -1.0), ('R', 1.0)):
    A = [s * (DOOR_W + MARG) * i / NC for i in range(NC + 1)]
    ZS = [bz - DOOR_H - MARG + (2 * DOOR_H + 2 * MARG) * j / NR for j in range(NR + 1)]
    Bg = np.zeros((NR + 1, NC + 1))
    UVg = np.zeros((NR + 1, NC + 1, 2))
    for j, zz in enumerate(ZS):
        for i, aa in enumerate(A):
            r = ray_front(aa, zz) or ray_front(aa + s * 0.004, zz) or (BC + BD * 0.5, (0.0, 0.0))
            Bg[j, i], UVg[j, i] = r[0], r[1]
    for _ in range(3):
        P_ = np.pad(Bg, 1, mode='edge')
        Bg = (P_[:-2, 1:-1] + P_[2:, 1:-1] + P_[1:-1, :-2] + P_[1:-1, 2:] + 4 * P_[1:-1, 1:-1]) / 8.0
    AA, ZZ = np.meshgrid(A, ZS)
    X_ = np.stack([np.ones(AA.size), AA.ravel(), ZZ.ravel(), AA.ravel() ** 2, ZZ.ravel() ** 2, (AA * ZZ).ravel()], 1)
    cf = np.linalg.lstsq(X_, Bg.ravel(), rcond=None)[0]
    fit = (X_ @ cf).reshape(Bg.shape)
    Bg = fit + E('PANEL_RES', 0.3) * (Bg - fit) + 0.003
    for i in range(NC + 1):                   # caja toracica: la hoja se curva hacia atras hacia el borde exterior
        Bg[:, i] -= E('CAGE', 0.025) * (abs(A[i]) / (DOOR_W + MARG)) ** 2
    pb = bmesh.new()
    uvl2 = pb.loops.layers.uv.new('UVMap')
    vo = [[pb.verts.new(world_pt(A[i], float(Bg[j, i]), ZS[j])) for i in range(NC + 1)] for j in range(NR + 1)]
    vi = [[pb.verts.new(world_pt(A[i] * 0.97, float(Bg[j, i]) - TH - (0.0 if groove(j) else 0.012), ZS[j])) for i in range(NC + 1)] for j in range(NR + 1)]
    cen = world_pt(s * DOOR_W * 0.5, float(Bg.mean()) - TH * 0.5, bz)

    def addq(vs, mat, want):
        f = pb.faces.new(vs)
        f.normal_update()
        if not want(f):
            f.normal_flip()
        f.material_index = mat
        return f
    for j in range(NR):
        for i in range(NC):
            q = [(j, i), (j, i + 1), (j + 1, i + 1), (j + 1, i)]
            f = addq([vo[a_i][b_i] for a_i, b_i in q], 0, lambda f: f.normal.dot(CDIR) > 0)
            for l, (a_i, b_i) in zip(f.loops, q):
                l[uvl2].uv = (float(UVg[a_i, b_i, 0]), float(UVg[a_i, b_i, 1]))
            addq([vi[a_i][b_i] for a_i, b_i in q], 1 if groove(j) else 2, lambda f: f.normal.dot(CDIR) < 0)
    out = lambda f: f.normal.dot(f.calc_center_median() - cen) > 0
    for i in range(NC):
        addq([vo[0][i], vo[0][i + 1], vi[0][i + 1], vi[0][i]], 1, out)
        addq([vo[NR][i], vo[NR][i + 1], vi[NR][i + 1], vi[NR][i]], 1, out)
    for j in range(NR):
        addq([vo[j][0], vo[j + 1][0], vi[j + 1][0], vi[j][0]], 1, out)
        addq([vo[j][NC], vo[j + 1][NC], vi[j + 1][NC], vi[j][NC]], 1, out)
    PAN_INFO[sd] = dict(hinge_b=float(Bg[:, -1].mean()), free_b=float(Bg[:, 0].max()), min_b=float(Bg.min()))
    PANEL[sd] = mesh_obj('panel' + sd, pb, [host_mat, MAT_CORTE, MAT_COSTILLA])
    pb.free()
print('panel info', PAN_INFO)
bm_src.free()
BF = max(PAN_INFO['L']['free_b'], PAN_INFO['R']['free_b'])
BMIN = min(PAN_INFO['L']['min_b'], PAN_INFO['R']['min_b'])

# hueco: cera oscura rojiza (caja opaca detras de la ventana)
cb = bmesh.new()
bmesh.ops.create_cube(cb, size=1.0)
bx0, bx1 = BC - BD + 0.03, BC - 0.2 * BD - 0.01
for v in cb.verts:
    sa = 1 if v.co.x > 0 else -1
    sb = 1 if v.co.y > 0 else -1
    sz = 1 if v.co.z > 0 else -1
    v.co = ANCHOR + UDIR * (A0 + sa * (DOOR_W - 0.008)) + CDIR * (bx1 if sb > 0 else bx0) + V((0, 0, bz + sz * (DOOR_H - 0.01)))
cavity = mesh_obj('hueco', cb, [MAT_NEGRO])
cb.free()

# PORTAL: el vientre es una puerta a otro sitio. Todo lo de Leonor que queda detras del plano de la puerta no existe todavia:
# se aplasta sobre el fondo del hueco (dentro de la ventana), asi nada suyo asoma por la espalda ni por los costados de la monja.
PB = bx1 + E('PORTAL_EPS', 0.006)
PCLIP = BF - E('PORTAL_DEPTH', 0.035)     # plano de la puerta: lo que no lo ha cruzado no existe aun
_AN, _UD, _CD = np.array(ANCHOR[:]), np.array(UDIR[:]), np.array(CDIR[:])


def portal_clip(co):
    rel = co - _AN
    a = rel @ _UD - A0
    b = rel @ _CD
    m = b < PCLIP
    if not m.any():
        return co
    a2 = np.clip(a[m], -(DOOR_W - 0.012), DOOR_W - 0.012)
    z2 = np.clip(co[m, 2], bz - DOOR_H + 0.012, bz + DOOR_H - 0.012)
    out = co.copy()
    out[m] = _AN + np.outer(A0 + a2, _UD) + np.outer(np.full(m.sum(), PB), _CD)
    out[m, 2] = z2
    return out


def panel_matrix(sd, phi, gap, push=0.0):
    s = -1.0 if sd == 'L' else 1.0
    piv = world_pt(s * DOOR_W, PAN_INFO[sd]['hinge_b'], bz)
    R = Matrix.Rotation(math.radians(phi) * s, 4, 'Z')
    sh = Matrix.Translation(UDIR * (s * gap * 0.5) + CDIR * push)
    return sh @ Matrix.Translation(piv) @ R @ Matrix.Translation(-piv)


def free_edge(sd, phi, gap):
    return panel_matrix(sd, phi, gap) @ world_pt(0.0, PAN_INFO[sd]['free_b'], bz)


# ------------------------------------------------------------------------------------------------ virutas
import random
rnd = random.Random(7)
CHIPS = []
for k in range(16):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=0.011 + 0.006 * (k % 3))
    c = bpy.context.active_object
    c.name = 'viruta%02d' % k
    c.data.materials.append(flat_mat('gota%02d' % k, (0.78, 0.60, 0.38, 1.0)))
    CHIPS.append((c, rnd.uniform(-1, 1), rnd.uniform(0.0, 1.0), rnd.uniform(0.3, 1.0), rnd.uniform(0, 360), rnd.choice((-1.0, 1.0))))
HIDE_P = world_pt(0.0, BC, 0.4)


def hide_pt(c):
    c.matrix_world = Matrix.Translation(HIDE_P) @ Matrix.Scale(1e-5, 4)


# ------------------------------------------------------------------------------------------------ invitado
GM = guest.mesh
GM.hide_render = True
gme = GM.data
gnames = {g.index: g.name.replace(P, '') for g in GM.vertex_groups}
NV = len(gme.vertices)
hand_w = np.zeros(NV)
limb_w = np.zeros(NV)
right_w = np.zeros(NV)
left_w = np.zeros(NV)
for v in gme.vertices:
    for g in v.groups:
        n = gnames[g.group]
        if 'Hand' in n:
            hand_w[v.index] += g.weight
        if 'Hand' in n or 'ForeArm' in n:
            limb_w[v.index] += g.weight
        if n.startswith('Right'):
            right_w[v.index] += g.weight
        elif n.startswith('Left'):
            left_w[v.index] += g.weight
hand_w = np.clip(hand_w, 0, 1)
is_right = right_w > left_w
hand_face = [bool(all(hand_w[i] > 0.5 for i in p.vertices)) for p in gme.polygons]
_rest = np.array([v.co[:] for v in gme.vertices])
_wr_l = np.array((guest.arm.matrix_world @ guest.arm.pose.bones[P + 'LeftHand'].head)[:])
_wr_r = np.array((guest.arm.matrix_world @ guest.arm.pose.bones[P + 'RightHand'].head)[:])
_rest_w = np.array([(guest.mesh.matrix_world @ V(r))[:] for r in _rest])
_dist = np.minimum(np.linalg.norm(_rest_w - _wr_l, axis=1), np.linalg.norm(_rest_w - _wr_r, axis=1))
RLIM = E('FOREARM_CUT', 0.10)
limb_face = [bool(all((hand_w[i] > 0.5) or (limb_w[i] > 0.5 and _dist[i] < RLIM) for i in p.vertices)) for p in gme.polygons]
print('hand verts', int((hand_w > 0.5).sum()), 'limb faces', sum(limb_face), 'de', len(limb_face))


GK = [1.0]


def fwd_dir(yaw_deg):
    return Matrix.Rotation(math.radians(yaw_deg), 3, 'Z') @ CDIR


def guest_basepose(wframe, yaw_deg):
    guest.root.scale = (0.01 * GK[0],) * 3
    guest.root.rotation_euler = (0, 0, 0)
    guest.root.location = V((0, 0, 0))
    update()
    apply_basis(guest, capture(guest, 'guest', int(wframe)))
    gfw = forward_of(guest)
    guest.root.rotation_euler = (0, 0, math.atan2(CDIR.y, CDIR.x) - math.atan2(gfw.y, gfw.x) + math.radians(GUEST_FACE_DEG + yaw_deg))
    guest.root.location = V((0, 0, 0))
    update()


def lean(yaw_deg, pitch, crouch):
    """tronco doblado hacia delante (eje lateral de ella) y rodillas flexionadas"""
    fd = fwd_dir(yaw_deg)
    ax = Z.cross(fd)                       # +grados = inclina hacia delante
    for nm, k in (('Spine', 0.35), ('Spine1', 0.35), ('Spine2', 0.30)):
        rot_axis(guest, nm, ax, pitch * k)
    rot_axis(guest, 'Neck', ax, -pitch * 0.30)
    rot_axis(guest, 'Head', ax, -pitch * 0.25)
    hip = E('HIP_FLEX', 70.0) * crouch
    for sd in ('Left', 'Right'):
        rot_axis(guest, sd + 'UpLeg', ax, -hip)
        rot_axis(guest, sd + 'Leg', ax, 1.4 * hip)
        rot_axis(guest, sd + 'Foot', ax, -0.4 * hip)


HSGN = {'Left': -1.0, 'Right': 1.0}     # lado de la puerta que agarra cada mano (hoja L = a<0)


def guest_hands(tL, tR, mode='poke', curl=0.0):
    """poke: dedos hacia delante saliendo por la raja; grip: dedos hacia fuera, por encima del canto de la hoja"""
    for sd, tg in (('Left', tL), ('Right', tR)):
        aim_to(guest, sd + 'Arm', tg)
        aim_to(guest, sd + 'ForeArm', tg)
        s = HSGN[sd]
        if mode == 'poke':
            d = CDIR + Z * 0.25 + UDIR * s * 0.25
        else:
            d = UDIR * s * 0.9 + CDIR * 0.7 + Z * 0.1
        aim_to(guest, sd + 'Hand', head_world(guest, sd + 'Hand') + d.normalized() * 0.1)
    curl_fingers(curl)


CSIGN = {'Left': 1.0, 'Right': 1.0}


def _hand_axes(sd):
    Mh = bone_world(guest, sd + 'Hand').to_3x3()
    ax_y = (Mh @ V((0, 1, 0))).normalized()
    ax_x = (Mh @ V((1, 0, 0))).normalized()
    palm = head_world(guest, sd + 'HandThumb1') - head_world(guest, sd + 'Hand')
    palm = (palm - ax_y * palm.dot(ax_y)).normalized()
    return ax_x, palm


def curl_fingers(deg):
    """garra: dobla las falanges hacia la palma"""
    if deg == 0:
        return
    for sd in ('Left', 'Right'):
        ax, _ = _hand_axes(sd)
        for fn in ('Index', 'Middle', 'Ring', 'Pinky'):
            for k, w in (('1', 0.5), ('2', 1.0), ('3', 0.8)):
                rot_axis(guest, sd + 'Hand' + fn + k, ax, deg * w * CSIGN[sd])


def behind_door(tL, tR):
    """coloca a Leonor de pie un brazo por detras de la puerta, para que los brazos apunten hacia delante"""
    tg = (tL + tR) / 2
    sp = head_world(guest, 'Spine2')
    shift_root(tg - CDIR * E('ARM_BACK', 0.30) * GK[0] / 0.72 - V((0, 0, 0.04)) - sp)


def hmid():
    return (head_world(guest, 'LeftHand') + head_world(guest, 'RightHand')) / 2


def shift_root(off):
    guest.root.location = guest.root.location + off
    update()


def feet_floor():
    low = min(tail_world(guest, 'LeftToeBase').z, tail_world(guest, 'RightToeBase').z, head_world(guest, 'LeftFoot').z, head_world(guest, 'RightFoot').z)
    shift_root(V((0, 0, 0.012 - low)))


def hips_to(a, b):
    hp = head_world(guest, 'Hips')
    tgt = world_pt(a, b, hp.z - ANCHOR.z)
    shift_root(V((tgt.x - hp.x, tgt.y - hp.y, 0)))


def bake_guest(i):
    """malla de Leonor ya posada -> (cuerpo, extremidades) como objetos estaticos; manos agrandadas en origen"""
    gb = bake(GM, 'leonor_tmp', ())
    me0 = gb.data
    co = np.empty(NV * 3)
    me0.vertices.foreach_get('co', co)
    co = co.reshape(-1, 3)
    wl, wr = head_world(guest, 'LeftHand'), head_world(guest, 'RightHand')
    piv = np.where(is_right[:, None], np.array(wr[:]), np.array(wl[:]))
    k = 1.0 + (HK - 1.0) * hand_w
    co2 = piv + (co - piv) * k[:, None]
    co2 = portal_clip(co2)
    me0.vertices.foreach_set('co', co2.reshape(-1))
    me0.update()
    out = {}
    for nm, keep in (('leonor', False), ('limbs', True)):
        b2 = bmesh.new()
        b2.from_mesh(me0)
        b2.faces.ensure_lookup_table()
        for f in b2.faces:
            if hand_face[f.index]:
                f.material_index = len(me0.materials)
        kill = [f for f in b2.faces if limb_face[f.index] != keep]
        bmesh.ops.delete(b2, geom=kill, context='FACES')
        bmesh.ops.delete(b2, geom=[v for v in b2.verts if not v.link_faces], context='VERTS')
        me = bpy.data.meshes.new(nm)
        b2.to_mesh(me)
        for m in me0.materials:
            me.materials.append(m)
        me.materials.append(MAT_MANO)
        for pg in me.polygons:
            pass
        ob = bpy.data.objects.new(nm, me)
        bpy.context.scene.collection.objects.link(ob)
        out[nm] = ob
        b2.free()
    bpy.data.objects.remove(gb, do_unlink=True)
    return out


# ------------------------------------------------------------------------------------------------ calendario
# Todo lo de abajo va en "tiempo de historia" (0..40). La salida real (NF_OUT fotogramas) lo recorre con TMAP:
# los latidos del pecho y, sobre todo, el paso por la herida van lentos (un parto, no una puerta de armario).
NF_OUT = int(E('NF_OUT', 58))
TMAP = [(0, 0), (4, 4), (14, 8), (22, 14), (30, 21), (46, 31), (58, 40)]
# ---- la monja (en fotogramas de salida): latidos del pecho, cabeza atras, retroceso y borde elastico
BULGE = [(4, 0), (6, 0.04), (7, 0.01), (9, 0.06), (10, 0.02), (12, 0.08), (14, 0.09), (16, 0.09), (18, 0.0)]
HEADBACK = [(5, 0), (8, 25), (10, 15), (13, 40), (16, 55), (30, 62), (46, 55), (NF_OUT, 48)]
HEADSIDE = [(5, 0), (13, 10), (16, 22), (30, 26), (NF_OUT, 20)]
RECOIL = [(28, 0.0), (34, 0.03), (42, 0.045), (NF_OUT, 0.04)]
STRETCH = [(28, 0.0), (32, 0.02), (38, 0.035), (44, 0.02), (50, 0.008), (NF_OUT, 0.006)]
SHAKE_O = [(3, 0), (5, 0.008), (7, 0.002), (9, 0.012), (10, 0.003), (12, 0.016), (16, 0.02), (22, 0.012), (30, 0.006), (40, 0.004), (46, 0)]
WRIGGLE = [(30, 0), (32, 14), (42, 14), (46, 0)]          # Leonor se retuerce al pasar (grados de giro del tronco)
PHI = [(0, 0), (8, 0), (13, 8), (14, 12), (15, 45), (16, 80), (17, 104), (18, 98), (NF, 96)]
GAP = [(0, 0), (4, 0.004), (7, 0.03), (13, 0.06), (14, 0.05), (19, 0.02), (NF, 0.02)]
SHAKE = [(0, 0), (3, 0), (4, 0.012), (8, 0.02), (13, 0.025), (17, 0.035), (19, 0.01), (20, 0)]
REACH = [(8, -0.12), (10, -0.06), (12, -0.01), (13, 0.02), (14, 0.02)]    # dedos asomando por la raja (b respecto a BF)
CURL = [(8, 20.0), (13, 35.0), (15, 55.0), (20, 65.0)]                       # garra
ARMS_T = [(0, 0), (5, 0), (12, 1), (NF, 1)]                 # brazos de la monja: rezando -> caidos
F_BURST, F_BODY, F_RELEASE = 15, 21, 25
# salida: de cabeza por la puerta del pecho, cae agachada delante y se levanta; luego se da la vuelta hacia las monjas
HB = [(21, BF - 0.55), (24, BF - 0.32), (26, BF - 0.12), (28, BF + 0.12), (30, BF + 0.32), (33, BF + 0.42), (NF, BF + 0.42)]
HA_ = [(0, 0.0), (30, 0.0), (34, E('EXIT_A', 0.10)), (NF, E('EXIT_A', 0.10))]
HZ = [(21, bz), (25, bz), (27, bz - 0.08), (29, bz - 0.28)]       # altura de caderas mientras cruza la puerta
W_HZ = [(27, 1.0), (29, 1.0), (31, 0.0)]
CROUCH = [(21, 0.0), (27, 0.1), (30, 0.35), (33, 0.35), (36, 0.1), (38, 0.0), (NF, 0.0)]
PITCH = [(21, 85), (26, 85), (29, 75), (33, 70), (36, 35), (38, 0), (39, -8), (NF, -8)]
YAW = [(0, 0.0), (35, 0.0), (39, E('TURN', 180.0)), (NF, E('TURN', 180.0))]     # se da la vuelta, rigida, hacia las monjas
SPREAD = E('SPREAD', 0.6)
KF = [(0, E('LEO_K0', 0.72)), (31, E('LEO_K0', 0.72)), (37, E('LEO_K', 1.1)), (NF, E('LEO_K', 1.1))]       # Leonor crece un 50 % al levantarse fuera


def export_glb(path, objs):
    update()
    bpy.ops.object.select_all(action='DESELECT')
    tmp = []
    dg = bpy.context.evaluated_depsgraph_get()
    for name, o in objs:
        me = bpy.data.meshes.new_from_object(o.evaluated_get(dg), preserve_all_data_layers=True, depsgraph=dg)
        no = bpy.data.objects.new(name, me)
        no.matrix_world = o.matrix_world.copy()
        bpy.context.scene.collection.objects.link(no)
        no.select_set(True)
        tmp.append((no, me))
    bpy.context.view_layer.objects.active = tmp[0][0]
    bpy.ops.export_scene.gltf(filepath=path, export_format='GLB', use_selection=True, export_materials='EXPORT',
                              export_yup=True, export_animations=False, export_apply=False)
    for no, me in tmp:
        bpy.data.objects.remove(no, do_unlink=True)
        bpy.data.meshes.remove(me)


def spread_fingers(amount):
    """abre los dedos en abanico (giro de la base de cada dedo sobre el eje vertical)"""
    for sd in ('Left', 'Right'):
        sg = FSIGN[sd]
        for fn, ang in (('Thumb', 25.0), ('Index', 16.0), ('Middle', 5.0), ('Ring', -6.0), ('Pinky', -17.0)):
            rot_axis(guest, sd + 'Hand' + fn + '1', CDIR, ang * sg * amount)


def _fdist(sd):
    return (head_world(guest, sd + 'HandIndex3') - head_world(guest, sd + 'HandPinky3')).length


# ------------------------------------------------------------------------------------------------ la monja como carne de cera
ZN = head_world(host, 'Neck').z
MONJA_BASE = np.array([v.co[:] for v in monja.data.vertices])
PANEL_BASE = {sd: np.array([v.co[:] for v in PANEL[sd].data.vertices]) for sd in 'LR'}
REC_V = [V((0, 0, 0))]
_PIV = np.array((ANCHOR + UDIR * A0 + CDIR * BC)[:]) + np.array((0, 0, ZN))


def _rot_about(co, piv, axis, deg):
    k = np.array(axis[:]) / np.linalg.norm(np.array(axis[:]))
    t = math.radians(deg)
    v = co - piv
    c, s_ = math.cos(t), math.sin(t)
    return piv + v * c + np.cross(k, v) * s_ + np.outer(v @ k, k) * (1 - c)


def host_deform(co, fo, panel=False):
    """latidos del pecho (se abomba desde dentro), borde de la herida que cede al paso, cabeza echada atras"""
    rel = co - _AN
    a = rel @ _UD - A0
    b = rel @ _CD
    z = co[:, 2]
    out = co.copy()
    front = np.clip((b - (BC - 0.2 * BD)) / (0.6 * BD + 1e-6), 0, 1)
    bu = pw(fo, BULGE)
    if bu > 0:
        d = np.sqrt((a / (DOOR_W * 1.7)) ** 2 + ((z - bz) / (DOOR_H * 1.7)) ** 2)
        w = np.clip(1 - d, 0, 1) ** 1.5 * front
        out += np.outer(w * bu, _CD)
    if panel:
        return out
    st = pw(fo, STRETCH)
    if st > 0:
        d2 = np.sqrt((a / DOOR_W) ** 2 + ((z - bz) / DOOR_H) ** 2)
        ring = np.clip(1 - (d2 - 1) / 0.9, 0, 1) * (d2 >= 0.95) * front
        dd = np.maximum(d2, 1e-6)
        ra, rz = a / dd / DOOR_W, (z - bz) / dd / DOOR_H
        out += np.outer(ring * st * ra, _UD) + np.outer(ring * st * 0.6, _CD)
        out[:, 2] += ring * st * rz
    hb = pw(fo, HEADBACK)
    if hb > 0:
        wv = np.clip((z - (ZN - 0.05)) / 0.12, 0, 1)
        wv = wv * wv * (3 - 2 * wv)
        rot = _rot_about(out, _PIV, UDIR, -hb)       # la cara se va hacia atras y arriba
        rot = _rot_about(rot, _PIV, CDIR, pw(fo, HEADSIDE))
        out = out + (rot - out) * wv[:, None]
    return out


# ------------------------------------------------------------------------------------------------ hilos de cera viscosa
MAT_BABA = flat_mat('cera_baba', (0.80, 0.64, 0.42, 1.0))
NS, NRING = 8, 6


def _strand_obj(name):
    me = bpy.data.meshes.new(name)
    verts = [(0, 0, 0)] * ((NS + 1) * NRING)
    faces = []
    for i in range(NS):
        for j in range(NRING):
            a0, a1 = i * NRING + j, i * NRING + (j + 1) % NRING
            faces.append((a0, a1, a1 + NRING, a0 + NRING))
    me.from_pydata(verts, [], faces)
    for pl in me.polygons:
        pl.use_smooth = True          # liso: el exportador no parte ni fusiona vertices segun la forma del hilo
    me.materials.append(MAT_BABA)
    ob = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def rim_pt(t_deg, k=0.92):
    t = math.radians(t_deg)
    return world_pt(DOOR_W * k * math.cos(t), BF - 0.004, bz + DOOR_H * k * math.sin(t))


# (ancla, hueso de Leonor, aparece, se rompe, grosor) en fotogramas de salida; ancla = punto del borde (angulo) o canto de hoja
STRANDS = [
    (('rim', 200), 'LeftHand', 17, 29, 0.010), (('rim', 340), 'RightHand', 18, 31, 0.010),
    (('rim', 160), 'LeftForeArm', 20, 33, 0.012), (('rim', 20), 'RightForeArm', 21, 34, 0.012),
    (('rim', 95), 'Head', 30, 38, 0.016), (('rim', 70), 'Neck', 31, 41, 0.014), (('rim', 120), 'Neck', 32, 39, 0.012),
    (('rim', 175), 'LeftShoulder', 33, 43, 0.015), (('rim', 5), 'RightShoulder', 34, 42, 0.015),
    (('panelL', 0), 'LeftArm', 32, 40, 0.012), (('panelR', 0), 'RightArm', 33, 44, 0.012),
    (('rim', 250), 'Spine2', 36, 45, 0.016), (('rim', 290), 'Spine1', 38, 47, 0.014), (('rim', 270), 'Hips', 42, 50, 0.016),
]
STRAND_OBJ = [_strand_obj('hilo%02d' % i) for i in range(len(STRANDS))]


def strand_anchor(an, phi, gap):
    kind, t = an
    if kind == 'rim':
        return rim_pt(t) + REC_V[0]
    return free_edge('L' if kind == 'panelL' else 'R', phi, gap) + REC_V[0]


def place_strand(ob, p0, p1, r0, life):
    """hilo con caida, mas fino en el centro y cuanto mas estirado; life 0..1 hasta romperse"""
    L = max((p1 - p0).length, 1e-4)
    sag = max(0.004, 0.05 - 0.12 * L) + 0.02 * life
    thin = min(1.0, math.sqrt(0.08 / L)) * (1.0 - 0.55 * life)
    d = (p1 - p0).normalized()
    side = d.cross(Z)
    if side.length < 1e-4:
        side = UDIR.copy()
    side.normalize()
    up = side.cross(d).normalized()
    co = []
    for i in range(NS + 1):
        t = i / NS
        c = p0.lerp(p1, t) - Z * (sag * 4 * t * (1 - t))
        r = 2.2 * r0 * thin * (1.0 - 0.6 * math.sin(math.pi * t))
        for j in range(NRING):
            ang = 2 * math.pi * j / NRING
            co.extend((c + (side * math.cos(ang) + up * math.sin(ang)) * r)[:])
    ob.data.vertices.foreach_set('co', co)
    ob.data.update()


def hide_strand(ob):
    # hilo diminuto pero no degenerado (el exportador fusiona vertices identicos y cambiaria la topologia)
    place_strand(ob, HIDE_P, HIDE_P + Z * 0.002, 0.0003, 0.0)


FSIGN = {'Left': 1.0, 'Right': 1.0}
guest_basepose(1, 0.0)
lean(0.0, 55.0, 0.0)
for _sd in ('Left', 'Right'):
    aim_to(guest, _sd + 'Hand', head_world(guest, _sd + 'Hand') + (Z + CDIR * 0.35).normalized() * 0.1)
    d0 = _fdist(_sd)
    rot_axis(guest, _sd + 'HandIndex1', CDIR, 16.0)
    rot_axis(guest, _sd + 'HandPinky1', CDIR, -17.0)
    d1 = _fdist(_sd)
    FSIGN[_sd] = 1.0 if d1 > d0 else -1.0
    # signo de la garra: la punta del corazon debe acercarse a la palma
    ax, palm = _hand_axes(_sd)
    hh = head_world(guest, _sd + 'Hand')
    t0 = (tail_world(guest, _sd + 'HandMiddle3') - hh).dot(palm)
    rot_axis(guest, _sd + 'HandMiddle2', ax, 30.0)
    t1 = (tail_world(guest, _sd + 'HandMiddle3') - hh).dot(palm)
    rot_axis(guest, _sd + 'HandMiddle2', ax, -30.0)
    CSIGN[_sd] = 1.0 if t1 > t0 else -1.0
print('FSIGN', FSIGN, 'CSIGN', CSIGN)


os.makedirs(OUT, exist_ok=True)
log = []
for fo in range(NF_OUT):
    if ONLY is not None and fo not in ONLY:
        continue
    f = pw(fo, TMAP)
    phi, gap = pw(f, PHI), pw(f, GAP)
    sk = (pw(f, SHAKE) + pw(fo, SHAKE_O)) * (1.0 if fo % 2 else -1.0)
    rec = pw(fo, RECOIL)
    REC_V[0] = UDIR * sk - CDIR * rec
    shake = Matrix.Translation(REC_V[0])
    monja.data.vertices.foreach_set('co', host_deform(MONJA_BASE, fo).reshape(-1))
    monja.data.update()
    monja.matrix_world = shake
    cavity.matrix_world = shake
    for sd in 'LR':
        pb0 = PANEL_BASE[sd]
        PANEL[sd].data.vertices.foreach_set('co', (host_deform(pb0, fo, panel=True) if phi < 1.0 else pb0).reshape(-1))
        PANEL[sd].data.update()
        PANEL[sd].matrix_world = shake @ panel_matrix(sd, phi, gap)
    # ---- brazos de la monja
    host_arms(pw(f, ARMS_T))
    hb_ = bake(HM, 'brazos_tmp', ())
    bb_ = keep_faces_obj(hb_, True)
    bpy.data.objects.remove(hb_, do_unlink=True)
    brazos = mesh_obj('brazos', bb_, [host_mat])
    bb_.free()
    brazos.matrix_world = shake
    # ---- Leonor
    GK[0] = pw(f, KF)
    body_vis = f >= 8          # el portal ya esconde lo que queda dentro
    limbs_vis = f >= 8
    if f < 14:
        r = pw(f, REACH)
        tL, tR = world_pt(-0.035, BF + r, bz + 0.03), world_pt(0.035, BF + r, bz - 0.01)
        guest_basepose(1, 0.0)
        lean(0.0, E('HAND_PITCH', 10.0), 0.0)
        behind_door(tL, tR)
        guest_hands(tL, tR, 'poke', pw(f, CURL))
        spread_fingers(SPREAD)
        shift_root((tL + tR) / 2 - hmid())
    elif f < F_BODY:
        tL = free_edge('L', phi, gap) + CDIR * 0.01
        tR = free_edge('R', phi, gap) + CDIR * 0.01
        guest_basepose(1, 0.0)
        lean(0.0, E('HAND_PITCH', 10.0), 0.0)
        behind_door(tL, tR)
        guest_hands(tL, tR, 'grip', pw(f, CURL))
        spread_fingers(SPREAD)
        shift_root((tL + tR) / 2 - hmid())
    else:
        yaw, pit, cr = pw(f, YAW), pw(f, PITCH), pw(f, CROUCH)
        wf = 1
        guest_basepose(wf, yaw)
        lean(yaw, pit, cr)
        wr = pw(fo, WRIGGLE) * math.sin(fo * 1.3)
        if wr != 0:
            for nm_, k_ in (('Spine', 0.4), ('Spine1', 0.6), ('Spine2', 0.5), ('Neck', -0.6)):
                rot_axis(guest, nm_, fwd_dir(yaw), wr * k_)
        if f < F_RELEASE:
            tL = free_edge('L', phi, gap) + CDIR * 0.01
            tR = free_edge('R', phi, gap) + CDIR * 0.01
            guest_hands(tL, tR, 'grip', pw(f, CURL))
            spread_fingers(SPREAD)
        if f >= F_RELEASE:
            for sd_ in ('Left', 'Right'):
                for nm_ in ('Arm', 'ForeArm', 'Hand'):
                    aim_to(guest, sd_ + nm_, head_world(guest, sd_ + nm_) + (fwd_dir(yaw) * 0.25 - Z).normalized())
        hips_to(pw(f, HA_), pw(f, HB))
        feet_floor()
        zf = head_world(guest, 'Hips').z
        w = pw(f, W_HZ) if f <= 30 else 0.0
        zt = w * pw(f, HZ) + (1.0 - w) * zf
        shift_root(V((0, 0, zt - zf)))
        if f < F_RELEASE:          # sigue agarrada a los cantos mientras pasa: brazos re-apuntados desde donde ha quedado
            guest_hands(tL, tR, 'grip', 0.0)
    gobj = bake_guest(f)
    _bz = np.array([v.co.z for v in gobj['leonor'].data.vertices])
    _bb = np.array([(v.co - ANCHOR).dot(CDIR) for v in gobj['leonor'].data.vertices])
    log.append((fo, 'head(a,b,z)', [round(x, 2) for x in loc(head_world(guest, 'Head'))], 'hips', [round(x, 2) for x in loc(head_world(guest, 'Hips'))],
                'handL', [round(x, 2) for x in loc(head_world(guest, 'LeftHand'))], 'maxz %.2f' % _bz.max()))
    # ---- virutas
    for c, ra, rb, rs, rr, sg in CHIPS:
        tau = (f - F_BURST - 4.0 * rb) / 15.0 * 1.0
        if tau < 0:
            hide_pt(c)
            continue
        p0 = world_pt(ra * DOOR_W * 0.8, BF + 0.01, bz - DOOR_H * (0.2 + 0.7 * rs))
        va, vb, vz = ra * 0.08, 0.04 + 0.08 * rb, 0.05 * rs
        pa, pb_, pz = va * tau, vb * tau, vz * tau - 0.5 * 2.2 * tau * tau
        pos = p0 + UDIR * pa + CDIR * pb_ + V((0, 0, pz))
        if pos.z <= 0.004:
            pos.z = 0.004
            c.matrix_world = Matrix.Translation(pos) @ Matrix.Diagonal((1.8, 1.8, 0.25, 1.0))
        else:
            c.matrix_world = Matrix.Translation(pos) @ Matrix.Diagonal((0.8, 0.8, 1.6, 1.0))
    for (an, bone, f0, f1, r0), ob in zip(STRANDS, STRAND_OBJ):
        if f0 <= fo < f1:
            place_strand(ob, strand_anchor(an, phi, gap), head_world(guest, bone), r0, (fo - f0) / float(f1 - f0))
        else:
            hide_strand(ob)
    objs = [('monja', monja), ('brazos', brazos), ('panelL', PANEL['L']), ('panelR', PANEL['R']), ('hueco', cavity)]
    objs += [(ob.name, ob) for ob in STRAND_OBJ]
    extra = [brazos]
    for nm in ('leonor', 'limbs'):
        ob = gobj[nm]
        if (nm == 'leonor' and not body_vis) or (nm == 'limbs' and not limbs_vis):
            n = len(ob.data.vertices)
            ob.data.vertices.foreach_set('co', list(HIDE_P[:]) * n)
            ob.data.update()
        objs.append((nm, ob))
        extra.append(ob)
    objs += [(c.name, c) for c, *_ in CHIPS]
    ctr = V((ANCHOR.x, ANCHOR.y, 0.5))
    if QUICK:
        for _o in (monja, brazos, PANEL['L'], PANEL['R'], cavity):
            _o.hide_render = os.environ.get('ONLY_GUEST') == '1'
        os.makedirs(os.path.join(OUT, 'quick'), exist_ok=True)
        sc = bpy.context.scene
        sc.render.resolution_x = sc.render.resolution_y = int(E('QRES', 640))
        for az in [float(x) for x in os.environ.get('AZS', '90').split(',')]:
            place_cam(CAM, ctr, az=az, elev=30.0, zoom=0.45)
            CAM.data.ortho_scale = E('QZOOM', 2.0)
            render_to(os.path.join(OUT, 'quick', 'q%02d_az%d.png' % (fo, int(az))))
    if GLB_DIR:
        os.makedirs(GLB_DIR, exist_ok=True)
        export_glb(os.path.join(GLB_DIR, 'f%02d.glb' % fo), objs)
    for ob in extra:
        bpy.data.objects.remove(ob, do_unlink=True)
for l in log:
    print('LOG frame', l)
print('OK')
