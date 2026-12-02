"""Construye los FBX animados del Corazon Abierto: corazon_{walk,disparo,agachado_andar}.fbx.

Uso:
  "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b --factory-startup -P tools/characters/build_corazon.py -- <raiz_worktree>

Entradas: modelo con esqueleto sin animar (corazon/source/corazon.fbx) y clips propios, solo armature + accion
(assets/models/animations/corazon/{walk,disparo,agachado_andar}.fbx; mismo esqueleto Mixamo de 65 huesos). La accion se asigna tal cual
al armature del modelo (mismos nombres de hueso, sin retarget); fps y tiempos de clave se conservan.
Salidas (derivadas, ignoradas por git): <raiz>/assets/models/characters/corazon/corazon_{walk,disparo,agachado_andar}.fbx
"""
import bpy, sys, os, math
from mathutils import Matrix, Quaternion, Vector

ROOT = sys.argv[sys.argv.index('--') + 1]
CHR = os.path.join(ROOT, 'assets/models/characters/corazon')
ANI = os.path.join(ROOT, 'assets/models/animations/corazon')
# (clip, accion final, fotograma en el que debe empezar el clip al importar el FBX final). Los clips de animations/
# empiezan en el 1; el andar original arrancaba en t = 1/30 s (fotograma 2) y el disparo en t = -1/24 s (fotograma 0).
# Blender no exporta tiempos negativos: el disparo se exporta desde el fotograma 1 y despues se desplaza el FBX.
CLIPS = [('walk', 'corazon_walk', 2), ('disparo', 'corazon_disparo', 0),
         ('agachado_andar', 'corazon_agachado_andar', 1),
         ('punch_a', 'corazon_punch_a', 1), ('punch_b', 'corazon_punch_b', 1),
         ('gancho', 'corazon_gancho', 1),
         ('pray', 'corazon_pray', 1), ('levantar', 'corazon_levantar', 1),
         ('cargado_andar', 'corazon_cargado_andar', 2),
         ('run', 'corazon_run', 1)]
# Clips cuya fuente de Mixamo vive fuera de animations/corazon/ (ruta relativa a la raiz del worktree).
CLIP_SRC = {'cargado_andar': 'assets/models/animations/corazon/walk.fbx',
            'pray': 'assets/models/animations/pray/pray_standing.fbx',
            'levantar': 'assets/models/animations/levantar/levantar_gesto.fbx'}
# Rezar (DESIGN.md 6, Glifo): el clip de Mixamo «pray standing» es un bucle con las manos ya juntas, sin el gesto de
# juntarlas. Se construye un clip de 8 fotogramas que lleva al heroe de su pose de reposo (primer fotograma del andar) a la
# pose del rezo: la rotacion en mundo de cada hueso se interpola (slerp) con una rampa suave que cierra las manos en el
# fotograma PRAY_CLOSE_FRAME (0..7) y despues sigue el rezo de la fuente. (fotograma de la fuente, avance 0..1) por fotograma
PRAY_CLOSE_FRAME = 5
PRAY_PLAN = [(1, 0.0), (1, 0.104), (1, 0.352), (1, 0.648), (1, 0.896), (1, 1.0), (8, 1.0), (16, 1.0), (16, 1.0)]   # el 9.o fotograma duplica el ultimo: el lab muestrea i/8 de la duracion, asi cada muestra cae en su clave
# Recorte al tramo util del combo (DESIGN.md 2; walkthroughs/arpg-predemo/diseno_juego_final.md 10): fotogramas
# de la fuente a 30 fps, en coordenadas de clave del clip de Mixamo (F0 = clave 1). El clip exportado empieza en el
# primer fotograma del tramo, asi que el lab muestrea solo el golpe y no la pose de reposo de los extremos.
TRIM = {'punch_a': (1, 20),   # F0-F19
        'punch_b': (3, 21),   # F2-F20
        'gancho': (19, 43)}   # F54-F69: tramo de asentamiento del hechizo (cuerpo quieto); el trazo lo pone LEVANTAR_PATH   # F18-F42
# Retoque del andar agachado (procedural, tras el retarget): se baja la pelvis `drop` unidades del esqueleto (el modelo
# mide ~82 u de alto), los pies se quedan donde estaban (IK analitica de pierna con el polo hacia delante, rodillas
# hacia delante) y la espalda/cabeza se enderezan o inclinan: la inclinacion de Spine*, Neck y Head se multiplica por
# `spine`/`head` (1 = la del clip, 0 = erguido). Nivel elegido por el usuario (DESIGN-ROGUELIKE.md 6.9, ronda A/B/C del torso): A2,
# bajada 15, torso mas inclinado que el clip (spine 1,4), con la cabeza compensada para que siga mirando al frente.
# Altura media del sprite 20,8 px frente a 32,3 de pie (64 %). Descartados: a1 (spine 1,0), a3 (spine 1,8), el clip sin retocar (85 %).
CROUCH_LEVELS = {'a2': dict(drop=15.0, spine=1.4, head=-0.6)}
CROUCH_LEVEL = 'a2'      # nivel que sale como corazon_agachado_andar
CLIP_LEVEL = {'corazon_agachado_andar': CROUCH_LEVEL}
KTIME = 46186158000   # tics de tiempo FBX por segundo

def shift_fbx_times(path, dt):
    """Suma dt (tics FBX) a todas las claves y a los limites de la pila de animacion de un FBX binario."""
    from io_scene_fbx import parse_fbx, encode_bin
    root, version = parse_fbx.parse(path)

    def conv(e):
        n = encode_bin.FBXElem(e.id)
        for v, ty in zip(e.props, e.props_type):
            ty = chr(ty)
            if e.id == b'KeyTime' and ty == 'l':
                for i in range(len(v)):
                    v[i] += dt
            if ty == 'S':
                n.add_string(v)
            elif ty == 'L':
                if e.id == b'P' and e.props[0] in (b'LocalStart', b'LocalStop', b'ReferenceStart', b'ReferenceStop'):
                    v += dt
                n.add_int64(v)
            else:
                getattr(n, {'Z': 'add_int8', 'Y': 'add_int16', 'B': 'add_bool', 'C': 'add_char', 'I': 'add_int32',
                            'F': 'add_float32', 'D': 'add_float64', 'R': 'add_bytes', 'i': 'add_int32_array',
                            'l': 'add_int64_array', 'f': 'add_float32_array', 'd': 'add_float64_array',
                            'b': 'add_bool_array', 'c': 'add_byte_array'}[ty])(v)
        n.elems = [conv(c) for c in e.elems]
        return n

    out = conv(root)
    encode_bin.write(path, out, version)
    print('SHIFT', path, dt)


# Levantar (DESIGN.md, Elias encadena): el clip de Mixamo «Standing 1H Magic Attack 03» (levantar_gesto.fbx) entero, sin
# recorte ni retoques de brazo (cuerpo y brazos tal cual, 70 claves a 30 fps = 2,3 s). Sin retoque alguno: ni el giro de la
# cadera ni los brazos; solo un temblor minimo de cuello (ver levantar_neck).
# Andar cargando (DESIGN.md 5, Via Crucis): piernas y cadera del andar (walk.fbx, mismo ciclo y fotogramas), columna, cuello,
# cabeza y brazos fijos en la pose de �cargado del todo� = fotograma CARGADO_UPPER_FRAME del disparo (brazos en cruz, pecho
# expuesto). Esa pose se toma en rotacion de MUNDO (no local): el balanceo de la cadera del andar no tuerce el tronco.
CARGADO_UPPER_FRAME = int(os.environ.get('CARGADO_UPPER_FRAME', '1'))
LOWER_BONES = ('Hips', 'LeftUpLeg', 'LeftLeg', 'LeftFoot', 'LeftToeBase', 'LeftToe_End',
               'RightUpLeg', 'RightLeg', 'RightFoot', 'RightToeBase', 'RightToe_End')
RETARGET = ('cargado_andar', 'agachado_andar', 'punch_a', 'punch_b', 'gancho', 'pray', 'levantar', 'run')   # clips Mixamo con otra orientacion de ejes de hueso: se retargetean por orientacion en mundo

# Carrera (DESIGN.md 2): Mixamo "Running" (20 fotogramas, una zancada que cierra sola: fotograma 20 = 1) remuestreado a RS_FRAMES - 1 poses
# (fotogramas 1..7) y el fotograma 0 es la pose de reposo del andar antiguo (parado, el heroe la muestra; +1 que cierra el bucle: el lab muestrea i/N). clip -> (fotograma donde empieza el ciclo, periodo en fotogramas de la
# fuente, mezclar con la zancada anterior: False porque el ciclo es periodico).
RS_FRAMES = 8
RESAMPLE = {'run': (1.0, 19.0, False)}


def _rot3(m):
    return m.to_3x3().normalized()


def retarget_action(arm, sa, aname, level=None, pray=None, upper=None):
    """Copia al esqueleto del modelo (arm) la animacion del esqueleto Mixamo sa, sin tocar ninguno de los dos.

    Los dos tienen los mismos 65 huesos pero otros ejes locales, asi que no se copian las rotaciones locales: por cada
    hueso se toma el giro en mundo respecto a su reposo y se aplica al reposo del modelo. La cadera se escala a la
    altura del modelo y se le quita el avance horizontal (in-place, como walk.fbx)."""
    scene = bpy.context.scene
    act = sa.animation_data.action
    f0, f1 = int(round(act.frame_range[0])), int(round(act.frame_range[1]))
    rs = RESAMPLE.get(aname)
    if rs:
        a0, per, blend = rs
        # fotograma 0 = pose de reposo del andar antiguo (pray['T']); 1..RS_FRAMES-1 = las poses del ciclo; el ultimo se duplica (el lab muestrea i/N)
        plan = [a0] + [a0 + per * k / (RS_FRAMES - 1) for k in range(RS_FRAMES - 1)] + [a0 + per * (RS_FRAMES - 2) / (RS_FRAMES - 1)]
    else:
        plan = [pf[0] for pf in PRAY_PLAN] if pray else list(range(f0, f1 + 1))
    Rw = _rot3(sa.matrix_world)
    assert _rot3(arm.matrix_world).to_quaternion().angle < 1e-3, 'el modelo no esta alineado con el mundo'
    order = []

    def walk(b):
        order.append(b)
        for c in b.children:
            walk(c)
    for b in arm.data.bones:
        if b.parent is None:
            walk(b)
    hs, ht = sa.data.bones['mixamorig:Hips'], arm.data.bones['mixamorig:Hips']
    ratio = ht.head_local.z / (Rw @ hs.head_local).z

    def setf(f):
        scene.frame_set(int(f), subframe=f - int(f))

    def hips_off(f):
        setf(f)
        return Rw @ (sa.pose.bones['mixamorig:Hips'].head - hs.head_local)

    def world_T(f, rest):
        setf(f)
        out = {}
        for b in order:
            Ps = Rw @ _rot3(sa.pose.bones[b.name].matrix)
            Rs = Rw @ _rot3(sa.data.bones[b.name].matrix_local)
            out[b.name] = (Ps @ Rs.inverted()) @ rest[b.name]
        return out

    def slerp_T(Ta, Tb, w):
        out = {}
        for n in Ta:
            q0, q1 = Ta[n].to_quaternion(), Tb[n].to_quaternion()
            if q0.dot(q1) < 0:
                q1.negate()
            out[n] = q0.slerp(q1, w).to_matrix()
        return out
    drift = []
    for i, f in enumerate(plan):
        d0 = hips_off(f)
        if rs and blend and i > 0:
            d0 = d0.lerp(hips_off(f - per), i / RS_FRAMES)
        drift.append(d0)
    net = (hips_off(plan[-1]) - hips_off(plan[0])) if rs else (drift[-1] - drift[0])   # con mezcla de cierre, el avance es el de la fuente sin mezclar
    net.z = 0
    fwd = net.normalized() if net.length > 1e-3 else None
    if rs:
        print('STRIDE', aname, 'avance de raiz por ciclo en unidades del modelo (m): %.3f' % (net.length * ratio), 'escala', round(ratio, 3))
    rest = {b.name: _rot3(b.matrix_local) for b in arm.data.bones}
    rh = {b.name: b.head_local.copy() for b in arm.data.bones}
    P = 'mixamorig:'

    def fk(basis, hips_pos):
        T, pos = {}, {}
        for b in order:
            n = b.name
            if b.parent is None:
                T[n] = rest[n] @ basis[n]
                pos[n] = hips_pos.copy()
            else:
                pn = b.parent.name
                T[n] = T[pn] @ rest[pn].inverted() @ rest[n] @ basis[n]
                pos[n] = pos[pn] + T[pn] @ rest[pn].inverted() @ (rh[n] - rh[pn])
        return T, pos

    def retouch(T0, hips0, cfg):
        """Baja la pelvis, endereza el torso y recoloca las piernas (IK de dos huesos) con los pies en su sitio."""
        basis = {}
        for b in order:
            n = b.name
            basis[n] = (rest[n].inverted() @ T0[n]) if b.parent is None else (
                rest[n].inverted() @ rest[b.parent.name] @ T0[b.parent.name].inverted() @ T0[n])
        _, pos0 = fk(basis, hips0)
        for n, k in (('Spine', cfg['spine']), ('Spine1', cfg['spine']), ('Spine2', cfg['spine']),
                     ('Neck', cfg['head']), ('Head', cfg['head'])):
            ax, ang = basis[P + n].to_quaternion().to_axis_angle()      # k puede pasar de 1 (mas inclinado) o ser < 0
            basis[P + n] = Quaternion(ax, ang * k).to_matrix()
        hips1 = hips0 + Vector((0.0, 0.0, -cfg['drop']))
        T1, pos1 = fk(basis, hips1)
        yax = Vector((0.0, 1.0, 0.0))
        for side in ('Left', 'Right'):
            up, leg, foot = P + side + 'UpLeg', P + side + 'Leg', P + side + 'Foot'
            H, target = pos1[up], pos0[foot]
            l1, l2 = (rh[leg] - rh[up]).length, (rh[foot] - rh[leg]).length
            dv = target - H
            d = min(max(dv.length, abs(l1 - l2) + 1e-3), l1 + l2 - 1e-3)
            u = dv.normalized()
            a = (l1 * l1 - l2 * l2 + d * d) / (2 * d)
            h = max(l1 * l1 - a * a, 0.0) ** 0.5
            toe = rh[P + side + 'ToeBase'] - rh[foot]
            toe.z = 0.0
            fwd_now = (T1[P + 'Hips'] @ rest[P + 'Hips'].inverted()) @ toe.normalized()
            pole = fwd_now - u * fwd_now.dot(u)
            pole.normalize()
            K = H + u * a + pole * h
            diff = (T1[up] @ yax).rotation_difference((K - H).normalized()).to_matrix()
            T1[up] = diff @ T1[up]
            T1[leg] = diff @ T1[leg]
            diff2 = (T1[leg] @ yax).rotation_difference((target - K).normalized()).to_matrix()
            T1[leg] = diff2 @ T1[leg]
            for b in order:                       # pie y dedos conservan su orientacion original (suela plana)
                n = b.name
                if n == foot or (b.parent is not None and n.startswith(P + side + 'Toe')) or n == P + side + 'ToeBase':
                    T1[n] = T0[n]
                if n.startswith(P + side + 'Toe_End'):
                    T1[n] = T0[n]
        return T1, hips1

    def levantar_neck(T0, k):
        """El lab inclina cuello y cabeza (neckPitchDegrees) sobre lo que escribe el mixer: si sus pistas son constantes, la
        inclinacion se acumula fotograma a fotograma; un temblor de 0.1 grados por clave las mantiene vivas. El giro de cadera de
        Mixamo (de -58 a +56 grados respecto al reposo y de vuelta a -58) se deja tal cual: no hay deriva neta entre el
        primer y el ultimo fotograma."""
        T1 = dict(T0)
        tr = Matrix.Rotation(0.0017 * (1 if int(k) % 2 else -1), 3, 'X')
        for n in ('Neck', 'Head'):
            T1[P + n] = tr @ T1[P + n]
        return T1

    arm.animation_data_create()
    new_act = bpy.data.actions.new(aname)
    arm.animation_data.action = new_act
    for pb in arm.pose.bones:
        pb.rotation_mode = 'QUATERNION'
    for i, f in enumerate(plan):
        T = world_T(f, rest)
        if rs and blend and i > 0:         # cierre del bucle: mezcla con la misma pose de la zancada anterior
            T = slerp_T(T, world_T(f - per, rest), i / RS_FRAMES)
        setf(f)
        if upper:                                  # tronco, cuello, cabeza y brazos: giro en mundo de la pose fija del disparo
            sb2, f2 = upper
            scene.frame_set(f2)
            Rw2 = _rot3(sb2.matrix_world)
            for b in order:
                if b.name[len(P):] in LOWER_BONES:
                    continue
                s2 = sb2.data.bones[b.name]
                T[b.name] = ((Rw2 @ _rot3(sb2.pose.bones[b.name].matrix)) @ (Rw2 @ _rot3(s2.matrix_local)).inverted()) @ rest[b.name]
            scene.frame_set(f)
        d = drift[i].copy()
        if fwd is not None:
            d -= fwd * (d.dot(fwd) - (0.0 if rs else drift[0].dot(fwd)))   # trote/carrera: el ciclo no empieza en el origen de la fuente
        hips_pos = rh[P + 'Hips'] + d * ratio
        if aname == 'levantar':
            T = levantar_neck(T, f)
        if pray:
            k = (0.0 if i == 0 else 1.0) if rs else PRAY_PLAN[i][1]
            for b in order:
                q0, q1 = pray['T'][b.name].to_quaternion(), T[b.name].to_quaternion()
                if q0.dot(q1) < 0:
                    q1.negate()
                T[b.name] = q0.slerp(q1, k).to_matrix()
            hips_pos = pray['hips'].lerp(hips_pos, k)
        if level:
            T, hips_pos = retouch(T, hips_pos, CROUCH_LEVELS[level])
        for b in order:
            n = b.name
            if b.parent is None:
                basis = rest[n].inverted() @ T[n]
            else:
                basis = rest[n].inverted() @ rest[b.parent.name] @ T[b.parent.name].inverted() @ T[n]
            pb = arm.pose.bones[n]
            kf = i + 1 if (pray or rs) else f
            pb.rotation_quaternion = basis.to_quaternion()
            pb.keyframe_insert('rotation_quaternion', frame=kf)
            if b.parent is None:
                pb.location = rest[n].inverted() @ (hips_pos - rh[n])
                pb.keyframe_insert('location', frame=kf)
    arm.animation_data.action = None
    new_act.name = aname
    return new_act


def trim_action(act, ta, tb):
    """Borra las claves fuera de [ta, tb] y desplaza las que quedan para que la primera caiga en el fotograma 1."""
    for l in act.layers:
        for s in l.strips:
            for cb in s.channelbags:
                for fc in cb.fcurves:
                    pts = fc.keyframe_points
                    for i in range(len(pts) - 1, -1, -1):
                        if pts[i].co.x < ta - 0.5 or pts[i].co.x > tb + 0.5:
                            pts.remove(pts[i], fast=True)
                    for kp in fc.keyframe_points:
                        kp.co.x += 1 - ta; kp.handle_left.x += 1 - ta; kp.handle_right.x += 1 - ta
                    fc.update()


ONLY = os.environ.get('BUILD_ONLY')   # p. ej. BUILD_ONLY=pray: solo ese clip
for clip, name, start in CLIPS:
    if ONLY and clip != ONLY:
        continue
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    bpy.ops.import_scene.fbx(filepath=os.path.join(CHR, 'source/corazon.fbx'))
    arm = [o for o in bpy.data.objects if o.type == 'ARMATURE'][0]
    meshes = [o for o in bpy.data.objects if o.type == 'MESH']
    before = set(bpy.data.objects)
    bpy.ops.import_scene.fbx(filepath=os.path.join(ROOT, CLIP_SRC[clip]) if clip in CLIP_SRC else os.path.join(ANI, clip + '.fbx'))   # fija el fps de la escena al del clip
    fps = scene.render.fps
    new = [o for o in bpy.data.objects if o not in before]
    src_arm = [o for o in new if o.type == 'ARMATURE'][0]
    assert {b.name for b in src_arm.data.bones} == {b.name for b in arm.data.bones}, 'esqueletos distintos'
    pray = None
    if clip in ('pray', 'run'):
        # pose de reposo del heroe: primer fotograma del andar (mismos huesos y ejes que el modelo: se evalua tal cual)
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=os.path.join(ANI, 'walk.fbx'))
        wk = [o for o in bpy.data.objects if o not in before and o.type == 'ARMATURE'][0]
        scene.frame_set(int(round(wk.animation_data.action.frame_range[0])))
        bpy.context.view_layer.update()
        Rk = _rot3(wk.matrix_world)
        hk = wk.data.bones['mixamorig:Hips']
        pray = {'T': {pb.name: Rk @ _rot3(pb.matrix) for pb in wk.pose.bones},
                'hips': arm.data.bones['mixamorig:Hips'].head_local
                        + (Rk @ (wk.pose.bones['mixamorig:Hips'].head - hk.head_local))
                        * (arm.data.bones['mixamorig:Hips'].head_local.z / (Rk @ hk.head_local).z)}
        for o in [o for o in bpy.data.objects if o not in before]:
            bpy.data.objects.remove(o, do_unlink=True)
        new = [o for o in new if o.name in bpy.data.objects]
    up = None
    if clip == 'cargado_andar':
        before = set(bpy.data.objects)
        bpy.ops.import_scene.fbx(filepath=os.path.join(ANI, 'disparo.fbx'))
        dsp = [o for o in bpy.data.objects if o not in before and o.type == 'ARMATURE'][0]
        up = (dsp, CARGADO_UPPER_FRAME)
        new = new + [o for o in bpy.data.objects if o not in before and o not in new]
        scene.render.fps = fps
    act = retarget_action(arm, src_arm, clip, CLIP_LEVEL.get(name), pray, up) if clip in RETARGET else src_arm.animation_data.action
    if clip in TRIM:
        trim_action(act, *TRIM[clip])
    f0, f1 = int(round(act.frame_range[0])), int(round(act.frame_range[1]))
    print('TRIM', name, '->', f0, f1)
    act.use_fake_user = True
    if src_arm.animation_data:
        src_arm.animation_data.action = None
    for o in new:
        bpy.data.objects.remove(o, do_unlink=True)
    act.name = name
    arm.animation_data_create()
    arm.animation_data.action = act
    arm.animation_data.action_slot = act.slots[0]   # el slot del clip se llamaba como el armature de origen
    # el exportador escribe el tiempo de la clave como f/fps y el importador lo devuelve en f+1: las claves se llevan al
    # fotograma start-1 y la escena se limita a ese rango
    export_start = max(start, 1)
    post_shift = export_start - start   # fotogramas que se retrasan las claves en el FBX ya escrito
    dx = (export_start - 1) - f0
    for l in act.layers:
        for s in l.strips:
            for cb in s.channelbags:
                for fc in cb.fcurves:
                    for kp in fc.keyframe_points:
                        kp.co.x += dx; kp.handle_left.x += dx; kp.handle_right.x += dx
                    fc.update()
    scene.name = name
    scene.frame_start, scene.frame_end = f0 + dx, f1 + dx
    scene.frame_set(f0 + dx)
    bpy.context.view_layer.update()
    bpy.ops.object.select_all(action='DESELECT')
    for o in [arm] + meshes:
        o.select_set(True)
    bpy.context.view_layer.objects.active = arm
    path = os.path.join(CHR, name + '.fbx')
    bpy.ops.export_scene.fbx(
        filepath=path, use_selection=True, object_types={'ARMATURE', 'MESH'},
        use_mesh_modifiers=False, add_leaf_bones=False, path_mode='COPY', embed_textures=True,
        bake_anim=True, bake_anim_use_all_bones=True, bake_anim_use_nla_strips=False,
        bake_anim_use_all_actions=False, bake_anim_force_startend_keying=True,
        bake_anim_simplify_factor=0.0, bake_anim_step=1.0, mesh_smooth_type='FACE')
    print('EXPORTED', path, 'fps', fps, 'frames', f0, f1)
    if post_shift:
        shift_fbx_times(path, -post_shift * KTIME // fps)

