"""Informe HTML autocontenido del simulador de campaña (ver CONTRATO.md).

generar(entradas, parametros=None) -> str
  entradas = [{"resultado": dict, "imagenes": dict|None, "imagenes_completa": dict|None}]
  La primera entrada es la propuesta principal; con dos hay comparación.
Todo texto con cifras sale de los datos; las referencias fijas están arriba.
"""
import base64
import html
import io
import math
import re

# Referencias dadas por diseño, no salen del resultado.
PANTALLAS_HOY_TOTAL = 70
PANTALLAS_HOY_OBLIGATORIAS = 26
GOLPE_APRENDIDO_S = 9.0
GOLPE_PRIMERA_S = 4.0
MAX_BYTES = 12 * 1000 * 1000

RITMOS = (("rapido", "Rápido"), ("normal", "Normal"), ("completista", "Completista"))
ENEMIGOS = {
    "bebe": "Bebé", "monaguillo": "Monaguillo", "monja_cera": "Monja de cera",
    "exvoto": "Exvoto", "ojo": "Ojo", "cireneo": "Cireneo", "parroco": "Párroco",
    "smonja": "Súper Monja", "abanderado": "Abanderado",
}
PALABRAS = {
    # objetos y escuelas
    "sello_hospital": "Sello del Hospital", "sello_claustro": "Sello del Claustro",
    "llave_capilla": "Llave de la Capilla", "llave_cripta": "Llave de la Cripta",
    "lista_coro": "Lista del Coro", "clavo_tadeo": "Clavo de Tadeo", "denuncia": "Denuncia",
    "huida_terror": "Huida de terror", "asedio_misa": "Asedio de misa",
    "estandarte": "Estandarte", "monjarana": "La monjaraña", "prisionero": "El Prisionero",
    # equipo
    "rayo_dano_pct": "Daño del Rayo", "rayo_carga_pct": "Carga del Rayo",
    "ejec_dano_pct": "Daño del remate", "vida_extra": "Vida extra",
    "mana_extra": "Maná extra", "regen_pct": "Recuperación de maná",
}
ACENTOS = {
    "dano": "daño", "mana": "maná", "rapido": "rápido", "regeneracion": "regeneración",
    "duracion": "duración", "numero": "número", "minimo": "mínimo", "maximo": "máximo",
    "ejecucion": "ejecución", "combate": "combate", "fraccion": "parte", "pct": "(%)",
    "seg": "s", "punos": "puños", "alcance": "alcance", "pildora": "píldora",
}


def esc(v):
    return html.escape(str(v), quote=True)


def bonito(clave):
    """Nombre legible para una clave de datos."""
    c = str(clave)
    if c in ENEMIGOS:
        return ENEMIGOS[c]
    if c in PALABRAS:
        return PALABRAS[c]
    if "_" not in c and not c.islower():
        return c
    partes = [ACENTOS.get(p, p) for p in c.split("_") if p]
    t = " ".join(partes)
    return t[:1].upper() + t[1:] if t else c


def llano(texto):
    """Sustituye nombres internos que se hayan colado en un texto."""
    t = str(texto)
    for k in sorted(list(ENEMIGOS) + list(PALABRAS), key=len, reverse=True):
        if "_" in k or k in ("smonja", "monjarana", "parroco", "bebe"):
            sust = ENEMIGOS.get(k) or PALABRAS[k]
            t = re.sub(r"(?<![\w])%s(?![\w])" % k, sust, t)
    return t


def num(v, dec=1):
    if v is None:
        return "—"
    if isinstance(v, bool):
        return "sí" if v else "no"
    if not isinstance(v, (int, float)):
        return llano(v)
    if math.isinf(v) or math.isnan(v):
        return "sin límite"
    if abs(v - round(v)) < 0.05 or abs(v) >= 100:
        s = "{:,.0f}".format(v).replace(",", ".")
    else:
        s = ("{:.%df}" % dec).format(v).replace(".", ",")
    return s


def dur(s):
    """Duración legible, sin partirse en dos líneas."""
    return _dur(s).replace(" ", " ")


def _dur(s):
    if s is None:
        return "—"
    s = int(round(s))
    if s < 60:
        return "%d s" % s
    if s < 600:
        return "%d min %02d s" % (s // 60, s % 60)
    m = int(round(s / 60.0))
    if m < 60:
        return "%d min" % m
    return "%d h %02d min" % (m // 60, m % 60)


def seg(s):
    return "—" if s is None else num(s) + " s"


def tabla(cabeceras, filas, clase=""):
    """Las celdas llegan ya escapadas."""
    o = ['<div class="scroll"><table class="%s">' % clase]
    if cabeceras:
        o.append("<thead><tr>%s</tr></thead>" % "".join("<th>%s</th>" % c for c in cabeceras))
    o.append("<tbody>")
    for f in filas:
        if f[0].startswith('<span class="grupo">'):
            o.append('<tr><th colspan="%d">%s</th></tr>' % (len(f), f[0]))
            continue
        o.append("<tr>%s</tr>" % "".join(
            ("<th>%s</th>" if i == 0 else "<td>%s</td>") % c for i, c in enumerate(f)))
    o.append("</tbody></table></div>")
    return "".join(o)


# ---------------------------------------------------------------- acceso a datos

class Prop:
    def __init__(self, i, entrada):
        self.i = i
        self.letra = "AB"[i] if i < 2 else str(i + 1)
        self.r = entrada["resultado"]
        self.img = entrada.get("imagenes")
        self.img_completa = entrada.get("imagenes_completa")
        self.p = self.r.get("propuesta", {})
        self.nombre = llano(self.p.get("nombre") or self.p.get("id") or self.letra)

    def est(self, ritmo):
        return (self.r.get("estimacion") or {}).get(ritmo) or {}

    def ruta(self, nombre="principal"):
        return (self.r.get("rutas") or {}).get(nombre) or {}

    def analisis(self, ruta="principal"):
        return (self.r.get("jefes_analisis") or {}).get(ruta) or []

    def analisis_de(self, jid, ruta="principal"):
        return next((a for a in self.analisis(ruta) if a.get("id") == jid), None)

    def jefe_ruta(self, jid, ruta="principal"):
        return next((j for j in self.ruta(ruta).get("jefes", []) if j.get("id") == jid), {})

    def sala(self, sid):
        s = (self.r.get("salas") or {}).get(str(sid)) or {}
        return llano(s.get("nombre") or "Sala %s" % sid)

    def mision_def(self, mid):
        return next((m for m in self.p.get("misiones", []) if m.get("id") == mid), {})

    def mision_ruta(self, mid, ruta="principal"):
        return next((m for m in self.ruta(ruta).get("misiones", []) if m.get("id") == mid), {})

    def mision_nombre(self, mid):
        return llano(self.mision_def(mid).get("nombre") or mid or "—")

    def minutos_mision(self, ritmo, mid):
        return next((m for m in self.est(ritmo).get("por_mision", []) if m.get("id") == mid), {})

    def pantallas(self, ruta="principal"):
        """El contrato pone «pantallas» dentro de la ruta o en la raíz."""
        return self.ruta(ruta).get("pantallas") or (
            self.r.get("pantallas") if ruta == "principal" else None) or {}

    def novedades(self):
        return self.r.get("novedades") or {}


def chip(a):
    """Etiqueta de dificultad, con símbolo para no depender del color."""
    if not a:
        return '<span class="chip">sin datos</span>'
    if not a.get("vencible"):
        return '<span class="chip mal">&#10007; No se puede ganar</span>'
    if a.get("muy_duro_a_la_primera"):
        return '<span class="chip ojo">&#9650; Se puede, muy duro a la primera</span>'
    return '<span class="chip bien">&#10003; Se puede ganar</span>'


def chip_corto(a):
    if not a.get("vencible"):
        return '<span class="chip mal">&#10007; No gana</span>'
    if a.get("muy_duro_a_la_primera"):
        return '<span class="chip ojo">&#9650; Muy duro</span>'
    return '<span class="chip bien">&#10003; Gana</span>'


def marca(prop, varias):
    return '<span class="letra l%d">%s</span>' % (prop.i, prop.letra) if varias else ""


# ---------------------------------------------------------------- secciones

def sec_cifras(props):
    o = ['<section id="cifras"><h2>Cifras principales</h2>']
    varias = len(props) > 1
    for p in props:
        o.append('<div class="bloque"><h3>%s%s</h3><div class="cifras">' % (marca(p, varias), esc(p.nombre)))
        for k, n in RITMOS:
            o.append('<div class="cifra"><b>%s</b><span>Ritmo %s</span></div>'
                     % (esc(dur(p.est(k).get("total_s"))), n.lower()))
        pan = p.pantallas()
        o.append('<div class="cifra"><b>%s de %s</b><span>Pantallas obligatorias</span></div></div>' % (
            esc(num(pan.get("visitadas"))), esc(num(pan.get("total_mapa")))))
        a = p.analisis_de("abanderado")
        o.append('<p><strong>¿Se puede ganar al Abanderado?</strong> %s</p>' % chip(a))
        if a and a.get("veredicto"):
            o.append('<p class="sub">%s</p>' % esc(llano(a["veredicto"])))
        o.append("</div>")
    o.append('<p class="nota">Referencia del juego de hoy: %d pantallas, %d obligatorias.</p></section>'
             % (PANTALLAS_HOY_TOTAL, PANTALLAS_HOY_OBLIGATORIAS))
    return "".join(o)


def ids_jefes(props, ruta="principal"):
    vistos = {}
    for p in props:
        for j in p.ruta(ruta).get("jefes", []) or []:
            vistos.setdefault(j.get("id"), llano(j.get("nombre") or bonito(j.get("id"))))
        for a in p.analisis(ruta):
            vistos.setdefault(a.get("id"), llano(a.get("nombre") or bonito(a.get("id"))))
    return list(vistos.items())


def sec_comparacion(props):
    varias = len(props) > 1
    cab = [""] + [(marca(p, True) if varias else "") + ("Propuesta %s" % p.letra if varias else "Propuesta")
                  for p in props]
    filas = []

    def fila(t, f):
        filas.append([t] + [f(p) for p in props])

    def grupo(t):
        filas.append(['<span class="grupo">%s</span>' % t] + [""] * len(props))

    grupo("Duración")
    for k, n in RITMOS:
        fila("Ritmo %s" % n.lower(), lambda p: esc(dur(p.est(k).get("total_s"))))
    grupo("Nivel al llegar a cada jefe")
    for jid, nom in ids_jefes(props):
        fila(esc(nom), lambda p: esc(num((p.analisis_de(jid) or p.jefe_ruta(jid)).get("nivel"))))
    grupo("Dificultad de cada jefe: aguantas si te dan como mucho una vez cada…")

    def margen(p, jid):
        a = p.analisis_de(jid)
        if not a:
            return "—"
        return "<b>%s</b><br>%s" % (esc(seg(a.get("golpe_limite_s"))), chip(a))

    for jid, nom in ids_jefes(props):
        fila(esc(nom), lambda p: margen(p, jid))
    grupo("Novedades (ritmo normal)")
    fila("Por cada tramo de 5 min",
         lambda p: esc(" · ".join(num(n) for n in p.novedades().get("tramos_5min", [])) or "—"))
    fila("Mayor hueco sin novedad", lambda p: esc(dur(p.novedades().get("mayor_hueco_s"))))
    grupo("Mapa")
    fila("Pantallas obligatorias", lambda p: esc("%s de %s" % (
        num(p.pantallas().get("visitadas")), num(p.pantallas().get("total_mapa")))))

    o = ['<section id="comparacion"><h2>%s</h2>' % ("Comparación" if varias else "Resumen")]
    if varias:
        o.append("<ul class='leyenda'>%s</ul>" % "".join(
            "<li>%s%s</li>" % (marca(p, True), esc(p.nombre)) for p in props))
    o.append(tabla(cab, filas, "comp"))
    o.append('<p class="nota">Cuantos menos segundos, más margen: te pueden dar más a menudo y aun así ganas. '
             'Referencias: un jugador que ya conoce al jefe recibe un golpe cada %s s; en el primer intento, '
             'cada %s s. Si la cifra del jefe es mayor que la referencia, ese jugador no aguanta.</p></section>'
             % (num(GOLPE_APRENDIDO_S), num(GOLPE_PRIMERA_S)))
    return "".join(o)


class Imagenes:
    def __init__(self, escala):
        self.escala = escala

    def figura(self, im, ancho, pie):
        if im is None:
            return ""
        from PIL import Image
        w = min(im.width, int(ancho * self.escala))
        h = max(1, round(im.height * w / im.width))
        if h > 5500 * self.escala:
            h = int(5500 * self.escala)
            w = max(1, round(im.width * h / im.height))
        peq = im.convert("RGB")
        if (w, h) != im.size:
            peq = peq.resize((w, h), Image.LANCZOS)
        b = io.BytesIO()
        peq.save(b, "JPEG", quality=int(60 + 20 * self.escala), optimize=True)
        uri = "data:image/jpeg;base64," + base64.b64encode(b.getvalue()).decode("ascii")
        return ('<figure><button type="button" class="zoom" aria-label="Ampliar imagen">'
                '<img src="%s" width="%d" height="%d" alt="%s"></button><figcaption>%s · toca para ampliar'
                '</figcaption></figure>' % (uri, w, h, esc(pie), esc(pie)))


def sec_mapa(props, imgs):
    o = ['<section id="mapa"><h2>Mapa y recorrido</h2>']
    varias = len(props) > 1
    hay = False
    for p in props:
        partes = []
        if p.img and p.img.get("completo") is not None:
            partes.append(imgs.figura(p.img["completo"], 1500, "Recorrido obligatorio, propuesta %s" % p.letra
                                      if varias else "Recorrido obligatorio"))
        if p.img_completa and p.img_completa.get("completo") is not None:
            partes.append("<details><summary>Ver el recorrido completista (con opcionales)</summary>%s</details>"
                          % imgs.figura(p.img_completa["completo"], 1400, "Recorrido completista"))
        if not partes:
            continue
        hay = True
        cuerpo = "".join(partes)
        if p.i == 0:
            o.append(cuerpo)
        else:
            o.append("<details><summary>Mapa de la propuesta %s</summary>%s</details>" % (p.letra, cuerpo))
    if not hay:
        o.append('<p class="sub">Este informe se ha generado sin imágenes.</p>')
    o.append("</section>")
    return "".join(o)


def texto_ruta(p, salas):
    if not salas:
        return "—"
    return " &rarr; ".join(esc(p.sala(s)) for s in salas)


def lista_enemigos(d):
    if not d:
        return "ninguno"
    orden = list(ENEMIGOS)
    claves = sorted(d, key=lambda k: orden.index(k) if k in orden else 99)
    return ", ".join("%s %s" % (num(d[k]), bonito(k)) for k in claves if d[k])


LINEAS = {"DAMAGE": "daño", "CHARGE": "carga más rápida", "LIFE": "vida", "MANA": "maná",
          "MANA_REGEN": "recuperación de maná", "BURN": "quemadura", "COST": "menos coste", "RADIUS": "tamaño",
          "RANGE": "alcance", "SPEED": "velocidad", "WAIT": "menos espera", "REMATE_HEAL": "cura al rematar"}


AURAS = {"LANZA": "Lanza de Longinos", "LLAMA_VOTIVA": "Llama Votiva", "CIRIO_ROTO": "Cirio roto", "VIA_CRUCIS": "Vía Crucis",
         "REDIL": "Redil", "JUICIO": "Juicio", "ZARZA": "Zarza Ardiente",
         "ABSOLUCION": "Absolución", "PIRA": "Pira",
         "CILICIO": "Cilicio", "LLAGA": "Llaga Abierta", "LLAGA_ABIERTA": "Llaga Abierta",
         "AUTO_FE": "Auto de fe", "DOBLE_SELLO": "Doble sello"}
BONOS = {"rayo_dano_pct": "Daño del Rayo (%)", "rayo_carga_pct": "Carga del Rayo más rápida (%)",
         "ejec_dano_pct": "Daño del remate (%)", "vida_extra": "Vida extra", "mana_extra": "Maná extra",
         "regen_pct": "Recuperación de maná (%)"}


def texto_reliquia(r):
    t = "%s %s, nivel %s" % (bonito(r.get("escuela", "")), str(r.get("rareza_nombre", "")).lower(),
                             num(r.get("nivel")))
    extra = []
    for l in r.get("lineas") or []:
        v = l.get("valor")
        extra.append("%s +%s" % (LINEAS.get(l.get("tipo"), bonito(l.get("tipo", ""))), num(v)))
    if r.get("aura"):
        extra.append("aura: %s" % AURAS.get(r["aura"], bonito(r["aura"])))
    return llano(t + (" (" + "; ".join(extra) + ")" if extra else ""))


def sec_misiones(props, imgs):
    base = props[0]
    varias = len(props) > 1
    o = ['<section id="misiones"><h2>Misiones, una por una</h2>'
         '<p class="sub">Cifras de la ruta obligatoria salvo donde se dice «completista».</p>']
    for n, md in enumerate(base.p.get("misiones", []), 1):
        mid = md.get("id")
        color = md.get("color", "#888888")
        if not re.match(r"^#[0-9a-fA-F]{3,8}$", color):
            color = "#888888"
        o.append('<article class="mision" style="border-left-color:%s"><h3>%d. %s</h3>'
                 % (color, n, esc(base.mision_nombre(mid))))
        if base.img:
            o.append(imgs.figura((base.img.get("misiones") or {}).get(mid), 900, "Misión %d" % n))
        o.append("<p><strong>Ida:</strong> %s</p>" % texto_ruta(base, md.get("ida")))
        o.append("<p><strong>Vuelta:</strong> %s</p>" % (
            texto_ruta(base, md.get("vuelta")) if md.get("vuelta") else "no hay: la campaña acaba aquí."))
        for p in props[1:]:
            otra = p.mision_def(mid)
            if (otra.get("ida"), otra.get("vuelta")) != (md.get("ida"), md.get("vuelta")):
                o.append("<p><strong>En la propuesta %s:</strong> ida %s. Vuelta %s.</p>" % (
                    p.letra, texto_ruta(p, otra.get("ida")), texto_ruta(p, otra.get("vuelta"))))
        jefe = md.get("jefe")
        objetivo = base.mision_nombre(mid)
        if jefe:
            nom = ((base.p.get("jefes") or {}).get(jefe) or {}).get("nombre") or bonito(jefe)
            objetivo = "Derrotar a %s" % llano(nom)
        elif md.get("da"):
            objetivo = "Conseguir: %s" % ", ".join(bonito(x) for x in md["da"])
        o.append("<p><strong>Objetivo:</strong> %s</p>" % esc(objetivo))
        da = [bonito(x) for x in md.get("da") or []]
        if md.get("abre_atajos"):
            da.append("abre un atajo")
        o.append("<p><strong>Qué da:</strong> %s</p>" % esc(", ".join(da) or "—"))
        if md.get("modo") and md["modo"] != "normal":
            txt_modo = bonito(md["modo"])
            if md.get("tramo_especial"):
                txt_modo += " (%s)" % md["tramo_especial"]
            if md.get("limite_s") is not None:
                txt_modo += " · límite %s" % dur(md["limite_s"])
            o.append("<p><strong>Modo:</strong> %s%s</p>" % (
                esc(txt_modo),
                " — " + esc(md["nota_regla"]) if md.get("nota_regla") else ""))
        if md.get("repuebla_vuelta"):
            o.append("<p>A la vuelta, las salas ya limpias se vuelven a llenar.</p>")

        cab = [""] + [marca(p, True) if varias else "Valor" for p in props]
        filas = []

        def fila(t, f):
            filas.append([t] + [esc(f(p)) for p in props])

        if any((p.mision_def(mid).get("modo") or "normal") != "normal" for p in props):
            def _modo_str(p):
                m_def = p.mision_def(mid)
                m_est = p.minutos_mision("normal", mid)
                s = bonito(m_def.get("modo") or "normal")
                if m_est.get("limite_s") is not None:
                    cumple = "CUMPLE" if m_est.get("cumple_limite") else "NO CUMPLE"
                    s += " (%s / %s, %s)" % (dur(m_est.get("tramo_especial_s")), dur(m_est["limite_s"]), cumple)
                return s
            fila("Modo", _modo_str)
        if any(p.mision_def(mid).get("jefe") for p in props):
            def _jefe_estado(p):
                jid = p.mision_def(mid).get("jefe")
                jd = (p.p.get("jefes") or {}).get(jid) or {} if jid else {}
                return jd.get("estado") or "—"
            def _jefe_suelta(p):
                jid = p.mision_def(mid).get("jefe")
                jd = (p.p.get("jefes") or {}).get(jid) or {} if jid else {}
                return jd.get("suelta") or "—"
            fila("Estado del miniboss/jefe", _jefe_estado)
            fila("Suelta", _jefe_suelta)

        fila("Enemigos que mueren", lambda p: lista_enemigos(p.mision_ruta(mid).get("enemigos")))
        fila("Experiencia", lambda p: num(p.mision_ruta(mid).get("xp")))
        fila("Nivel al salir", lambda p: num(p.mision_ruta(mid).get("nivel_salida")))
        fila("Nivel al dormir", lambda p: num(p.mision_ruta(mid).get("nivel_al_dormir")))
        for k, nombre in RITMOS:
            fila("Duración, %s" % nombre.lower(), lambda p: dur(p.minutos_mision(k, mid).get("total_s")))
        o.append(tabla(cab, filas, "datos"))

        for p in props:
            pasos = [s for s in p.ruta().get("pasos", []) if s.get("mision") == mid]
            equipo, nuevas = [], []
            for s in pasos:
                equipo += [texto_reliquia(r) for r in s.get("equipa") or []]
                nuevas += [llano(x) for x in s.get("novedades") or []]
            pref = "Propuesta %s. " % p.letra if varias else ""
            o.append('<div class="extra">%s<p><strong>%sNovedades:</strong> %s</p>' % (
                "", pref, esc(", ".join(nuevas) or "ninguna")))
            if equipo:
                o.append("<p><strong>Equipo notable que se pone:</strong></p><ul>%s</ul>"
                         % "".join("<li>%s</li>" % esc(e) for e in equipo))
            else:
                o.append("<p><strong>Equipo notable:</strong> ninguno.</p>")
            opc = []
            for s in p.ruta("completa").get("pasos", []):
                if s.get("mision") == mid and s.get("tramo") == "opcional" and s.get("sala") in (
                        p.p.get("opcionales") or []):
                    if p.sala(s["sala"]) not in opc:
                        opc.append(p.sala(s["sala"]))
            if opc:
                o.append("<p><strong>Opcionales del completista:</strong> %s</p>" % esc(", ".join(opc)))
            o.append("</div>")
        o.append("</article>")
    o.append("</section>")
    return "".join(o)


def puntos_nivel(p):
    tiempos = {x["paso"]: x["t_s"] for x in p.est("normal").get("linea_tiempo", [])}
    pts = []
    for s in p.ruta().get("pasos", []):
        if s.get("i") in tiempos:
            pts.append((tiempos[s["i"]] / 60.0, s.get("nivel", 1), s.get("i")))
    return pts


def paso_marcas(maximo, n=5):
    bruto = maximo / float(n) or 1
    mag = 10 ** math.floor(math.log10(bruto))
    for m in (1, 2, 5, 10):
        if bruto <= m * mag:
            return max(1, m * mag)
    return max(1, 10 * mag)


def forma(i, x, y, r=8):
    if i == 0:
        return '<circle class="m m0" cx="%.1f" cy="%.1f" r="%d"/>' % (x, y, r)
    return '<rect class="m m1" x="%.1f" y="%.1f" width="%d" height="%d"/>' % (x - r, y - r, 2 * r, 2 * r)


def sec_curva(props):
    varias = len(props) > 1
    series = [puntos_nivel(p) for p in props]
    o = ['<section id="curva"><h2>Curva de nivel</h2>']
    if not any(series):
        return o[0] + '<p class="sub">Sin datos de tiempo.</p></section>'
    xmax = max([s[-1][0] for s in series if s] + [1])
    ymax = max([pt[1] for s in series for pt in s] + [2])
    W, H, L, R, T, B = 360, 260, 30, 12, 14, 38

    def X(v):
        return L + (W - L - R) * v / xmax

    def Y(v):
        return H - B - (H - T - B) * (v - 1) / max(1, ymax - 1)

    g = ['<svg viewBox="0 0 %d %d" role="img" aria-label="Nivel del héroe según los minutos jugados">' % (W, H)]
    py = int(paso_marcas(ymax - 1))
    for v in range(1, int(ymax) + 1, py):
        g.append('<line class="rej" x1="%d" x2="%d" y1="%.1f" y2="%.1f"/><text x="%d" y="%.1f" text-anchor="end">%d</text>'
                 % (L, W - R, Y(v), Y(v), L - 5, Y(v) + 4, v))
    px = paso_marcas(xmax, 6)
    v = 0
    while v <= xmax + 1e-6:
        g.append('<text x="%.1f" y="%d" text-anchor="middle">%d</text>' % (X(v), H - B + 15, v))
        v += px
    g.append('<text x="%d" y="%d" text-anchor="middle">minutos (ritmo normal)</text>' % (W // 2, H - 4))
    g.append('<text x="2" y="10">nivel</text>')
    for p, pts in zip(props, series):
        if not pts:
            continue
        d = "M%.1f %.1f" % (X(0), Y(pts[0][1]))
        for t, niv, _ in pts:
            d += " H%.1f V%.1f" % (X(t), Y(niv))
        g.append('<path class="serie s%d" d="%s"/>' % (p.i, d))
    filas = []
    numeros = {jid: n for n, (jid, _) in enumerate(ids_jefes(props), 1)}
    for p, pts in zip(props, series):
        por_paso = {i: (t, niv) for t, niv, i in pts}
        for j in p.ruta().get("jefes", []):
            if j.get("paso") in por_paso:
                t, niv = por_paso[j["paso"]]
                x, y = X(t), Y(j.get("nivel", niv))
                if varias:
                    y += 9 if p.i == 0 else -9
                g.append(forma(p.i, x, y))
                g.append('<text class="mt mt%d" x="%.1f" y="%.1f" text-anchor="middle">%s</text>'
                         % (p.i, x, y + 3.8, numeros.get(j.get("id"), "?")))
    g.append("</svg>")
    for jid, nom in ids_jefes(props):
        fila = ["%d. %s" % (numeros[jid], esc(nom))]
        for p in props:
            pts = {i: t for t, _, i in puntos_nivel(p)}
            j = p.jefe_ruta(jid)
            t = pts.get(j.get("paso"))
            fila.append(esc("nivel %s · min %s" % (num(j.get("nivel")), num(t, 0)) if t is not None else "—"))
        filas.append(fila)
    if varias:
        o.append('<ul class="leyenda">%s</ul>' % "".join(
            '<li><svg class="muestra" viewBox="0 0 44 18" aria-hidden="true"><line class="serie s%d" x1="0" y1="9" x2="44" y2="9"/>%s</svg> %s%s</li>'
            % (p.i, forma(p.i, 22, 9, 6), marca(p, True),
               "línea continua, círculos" if p.i == 0 else "línea discontinua, cuadrados") for p in props))
    o.append('<div class="grafico">%s</div>' % "".join(g))
    o.append('<p class="nota">El nivel solo sube al dormir en el campamento. Los números son los jefes; '
             'el minuto es el momento en que se completa la sala del jefe.</p>')
    o.append(tabla(["Jefe"] + [(p.letra if varias else "Llegada") for p in props], filas, "datos"))
    o.append("</section>")
    return "".join(o)


def sec_novedades(props):
    varias = len(props) > 1
    o = ['<section id="novedades"><h2>Novedades cada 5 minutos</h2>'
         '<p class="sub">Ritmo normal. Una barra por cada tramo de 5 minutos. Un tramo con rayas no trae nada nuevo.</p>']
    maximo = max([n for p in props for n in p.novedades().get("tramos_5min", [])] + [1])
    ntr = max([len(p.novedades().get("tramos_5min", [])) for p in props] + [1])
    for p in props:
        nv = p.novedades()
        tramos = nv.get("tramos_5min", [])
        o.append("<h3>%s%s</h3>" % (marca(p, varias), esc(p.nombre)))
        W, H, B, T = 360, 140, 30, 16
        paso = (W - 4) / float(ntr)
        g = ['<svg viewBox="0 0 %d %d" role="img" aria-label="Novedades por tramo de cinco minutos">' % (W, H),
             '<defs><pattern id="rayas%d" width="6" height="6" patternUnits="userSpaceOnUse" patternTransform="rotate(45)">'
             '<line class="raya" x1="0" y1="0" x2="0" y2="6"/></pattern></defs>' % p.i,
             '<line class="eje" x1="0" x2="%d" y1="%d" y2="%d"/>' % (W, H - B, H - B)]
        cada = max(1, int(math.ceil(26 / paso)))
        for k, n in enumerate(tramos):
            x = 2 + k * paso
            alto = (H - B - T) * n / float(maximo)
            if n:
                g.append('<rect class="barra b%d" x="%.1f" y="%.1f" width="%.1f" height="%.1f"/>'
                         % (p.i, x + 1, H - B - alto, max(1, paso - 2), alto))
            else:
                g.append('<rect x="%.1f" y="%d" width="%.1f" height="%d" fill="url(#rayas%d)"/>'
                         % (x + 1, H - B - 22, max(1, paso - 2), 22, p.i))
            if paso >= 11:
                g.append('<text x="%.1f" y="%.1f" text-anchor="middle">%s</text>'
                         % (x + paso / 2, H - B - (alto if n else 22) - 4, num(n)))
            if k % cada == 0:
                g.append('<text x="%.1f" y="%d">%d</text>' % (x, H - B + 13, k * 5))
        g.append('<text x="%d" y="%d" text-anchor="middle">minuto en que empieza el tramo</text></svg>' % (W // 2, H - 3))
        o.append('<div class="grafico">%s</div>' % "".join(g))
        o.append("<p><strong>Mayor hueco sin novedad:</strong> %s.</p>" % esc(dur(nv.get("mayor_hueco_s"))))
        filas = [["%s" % esc(num((x.get("t_s") or 0) / 60.0, 0)), esc(llano(x.get("nombre", ""))),
                  esc(bonito(x.get("tipo", ""))), esc(p.mision_nombre(x.get("mision")))]
                 for x in sorted(nv.get("lista", []), key=lambda x: x.get("t_s") or 0)]
        o.append("<details><summary>Lista de novedades (%d)</summary>%s</details>"
                 % (len(filas), tabla(["Min", "Novedad", "Tipo", "Misión"], filas, "datos lista")))
    o.append("</section>")
    return "".join(o)


def generico(v, nivel=0):
    """Pinta datos de forma libre (sensibilidad, detalle, supuestos)."""
    if isinstance(v, dict):
        if not v:
            return "—"
        filas = [[esc(bonito(k)), generico(x, nivel + 1)] for k, x in v.items()]
        return tabla(None, filas, "datos libre")
    if isinstance(v, (list, tuple)):
        if not v:
            return "—"
        if all(isinstance(x, dict) for x in v):
            claves = []
            for x in v:
                claves += [k for k in x if k not in claves]
            return tabla([esc(bonito(k)) for k in claves],
                         [[generico(x.get(k), nivel + 1) for k in claves] for x in v], "datos libre")
        if all(not isinstance(x, (dict, list, tuple)) for x in v):
            return esc(", ".join(num(x, 2) for x in v))
        return "<ul>%s</ul>" % "".join("<li>%s</li>" % generico(x, nivel + 1) for x in v)
    return esc(num(v, 2))


PALANCAS = {"jefe_con_20pct_menos_vida": "El jefe con un 20 % menos de vida",
            "un_nivel_mas": "Llegar con un nivel más", "mejor_reliquia": "Llevar una reliquia mejor"}
DETALLE = {
    "composicion": "Enemigos del combate", "escolta": "Escolta", "vida_jefe": "Vida a quitar",
    "golpe_medio": "Daño medio de cada golpe que recibes", "dps_medio": "Daño por segundo del héroe",
    "dps_total": "Daño por segundo del héroe", "dps_al_jefe": "De ese daño, al jefe",
    "dps_a_escolta": "De ese daño, a la escolta", "rayos": "Rayos que hacen falta",
    "rayos_totales_al_jefe": "Rayos que recibe el jefe", "ingreso_mana_s": "Maná que se gana por segundo",
    "pausa_fases_s": "", "pausas_fase_s": "Segundos de pausa entre fases",
    "dps_para_matar_toda_la_escolta": "Daño por segundo necesario para matar toda la escolta",
    "duracion_con_mana_inicial_s": "Segundos si empiezas con el maná lleno",
    "mala_suerte_duracion_s": "Segundos de combate con mala suerte en el equipo",
    "vida_jefe_para_duro": "Vida del jefe a partir de la cual es muy duro a la primera",
    "vida_jefe_maxima_vencible": "Vida máxima del jefe con la que aún se gana",
}


def detalle_jefe(det):
    o = []
    sens = det.get("sensibilidad_uptime")
    if sens:
        filas = [[esc(num(100 * x.get("uptime", 0), 0) + " %"), esc(dur(x.get("duracion_s"))),
                  esc(seg(x.get("golpe_limite_s"))), chip_corto(x)] for x in sens]
        o.append("<p><strong>Si pasas más o menos tiempo pegando</strong> (el resto, esquivando):</p>"
                 + tabla(["Tiempo pegando", "Combate", "Un golpe cada…", "Resultado"], filas, "datos"))
    if det.get("palancas"):
        filas = [[esc(PALANCAS.get(k, bonito(k))), esc(dur(x.get("duracion_s"))), esc(seg(x.get("golpe_limite_s")))]
                 for k, x in det["palancas"].items()]
        o.append("<p><strong>Qué cambia con cada ajuste:</strong></p>"
                 + tabla(["Ajuste", "Combate", "Un golpe cada…"], filas, "datos"))
    filas = []
    for k, etiqueta in DETALLE.items():
        v = det.get(k)
        if not etiqueta or v is None or v == {}:
            continue
        filas.append([esc(etiqueta), esc(lista_enemigos(v) if isinstance(v, dict) else num(v))])
    if det.get("fraccion_dano_de_rayo") is not None:
        filas.append(["Parte del daño que hace el Rayo", esc(num(100 * det["fraccion_dano_de_rayo"], 0) + " %")])
    if filas:
        o.append("<details><summary>Detalle del cálculo</summary>%s</details>" % tabla(None, filas, "datos"))
    return "".join(o)


def ficha_jefe(p, a, ruta):
    j = p.jefe_ruta(a.get("id"), ruta)
    o = ['<article class="jefe"><h4>%s</h4><p>%s</p>' % (esc(llano(a.get("nombre", ""))), chip(a))]
    if a.get("veredicto"):
        o.append("<p>%s</p>" % esc(llano(a["veredicto"])))
    filas = [
        ["Nivel del héroe al llegar", esc(num(a.get("nivel")))],
        ["Vida del jefe", esc(num(j.get("vida")))],
        ["Escolta", esc(lista_enemigos(j.get("escolta")) if j.get("escolta") else "—")],
        ["Duración del combate", esc(dur(a.get("duracion_s")))],
        ["Vida del héroe contando curas", esc(num(a.get("vida_efectiva")))],
        ["Golpes que aguanta", esc(num(a.get("golpes_que_aguanta")))],
        ["Un golpe como mucho cada…", esc(seg(a.get("golpe_limite_s")))],
        ["Lo mismo con mala suerte en el equipo", esc(seg(a.get("golpe_limite_mala_suerte_s")))],
    ]
    intentos = a.get("intentos_fallidos") or {}
    for k, n in RITMOS:
        if k in intentos:
            filas.append(["Intentos fallidos supuestos, %s" % n.lower(), esc(num(intentos[k]))])
    vuelta = j.get("vuelta_tras_morir") or {}
    if vuelta.get("andar_s") is not None:
        filas.append(["Camino de vuelta si mueres (solo andar)", esc(dur(vuelta["andar_s"]))])
    o.append(tabla(None, filas, "datos"))
    if j.get("piezas"):
        o.append("<details><summary>Equipo que lleva</summary><ul>%s</ul></details>"
                 % "".join("<li>%s</li>" % esc(llano(x)) for x in j["piezas"]))
    if j.get("equipo"):
        mala = j.get("equipo_mala_suerte") or {}
        fe = [[esc(BONOS.get(k, bonito(k))), esc(num(v)), esc(num(mala.get(k)))] for k, v in j["equipo"].items()]
        o.append("<details><summary>Bonos del equipo</summary>%s</details>"
                 % tabla(["Bono", "Habitual", "Mala suerte"], fe, "datos"))
    o.append(detalle_jefe(a.get("detalle") or {}))
    o.append("</article>")
    return "".join(o)


def sec_jefes(props):
    varias = len(props) > 1
    o = ['<section id="jefes"><h2>¿Se puede ganar a los jefes?</h2>'
         '<p class="sub">Referencias: un golpe cada %s s si ya conoces al jefe; cada %s s en el primer intento.</p>'
         % (num(GOLPE_APRENDIDO_S), num(GOLPE_PRIMERA_S))]
    for p in props:
        o.append("<h3>%s%s</h3>" % (marca(p, varias), esc(p.nombre)))
        for a in p.analisis():
            o.append(ficha_jefe(p, a, "principal"))
        if p.analisis("completa"):
            o.append("<details><summary>Llegando con la ruta completista</summary>%s</details>"
                     % "".join(ficha_jefe(p, a, "completa") for a in p.analisis("completa")))
    o.append("</section>")
    return "".join(o)


def buscar_supuestos(v, donde, salida):
    if isinstance(v, dict):
        etiqueta = v.get("nombre") if isinstance(v.get("nombre"), str) else donde
        for k, x in v.items():
            if k == "supuesto":
                salida.append((etiqueta, x))
            else:
                buscar_supuestos(x, bonito(k), salida)
    elif isinstance(v, list):
        for x in v:
            buscar_supuestos(x, donde, salida)


GRUPOS_SUPUESTOS = {"andar": "Caminar", "combate": "Combate normal", "ritmos": "Ritmos de juego",
                    "jefe": "Jefes", "grupos_jefe": "Grupos que hacen de jefe"}
JERGA = (("la polilínea limpia (lo aplica el simulador)", "el trayecto ideal"),
         ("(s_groups de encounters_act1.c)", ""), ("uptime", "tiempo pegando"))


def explicados(parametros):
    """Cada supuesto con su explicación; sin explicación, nombre legible y valor."""
    textos = parametros.get("explicaciones") or {}
    o = []
    for g, contenido in parametros.items():
        if g == "explicaciones" or not isinstance(contenido, dict):
            continue
        items = []
        for k, v in contenido.items():
            t = textos.get("%s.%s" % (g, k))
            if t:
                for a, b in JERGA:
                    t = t.replace(a, b)
                t = llano(t).replace(" .", ".")
                if g == "grupos_jefe" and isinstance(v, dict):
                    t = "El grupo de la monjaraña: %s." % lista_enemigos(v)
                elif g == "ritmos":
                    t = "<strong>%s.</strong> %s" % (esc(bonito(k)), esc(t))
                    items.append("<li>%s</li>" % t)
                    continue
                elif isinstance(v, bool):
                    pass
                elif isinstance(v, (int, float)):
                    t += " (valor usado: %s)" % num(v, 2)
                items.append("<li>%s</li>" % esc(t))
            elif g != "grupos_jefe":
                items.append("<li>%s: %s</li>" % (esc(bonito(k)), generico(v)))
        if items:
            o.append("<details><summary>%s (%d)</summary><ul>%s</ul></details>"
                     % (esc(GRUPOS_SUPUESTOS.get(g, bonito(g))), len(items), "".join(items)))
    return "".join(o) if textos else generico(parametros)


def sec_supuestos(props, parametros):
    varias = len(props) > 1
    o = ['<section id="supuestos"><h2>Qué es supuesto</h2>',
         "<ul><li><strong>El recorrido es de eficiencia perfecta:</strong> sigue la ruta prevista, "
         "sin perderse ni dar rodeos.</li>"
         "<li>Para contar experiencia y botín, al entrar en una sala mueren todos sus enemigos y se recoge todo. "
         "El tiempo de pelea se calcula aparte.</li>"
         "<li>Duraciones, dificultad e intentos fallidos son una estimación calculada, no una partida medida.</li>"
         "<li>El equipo de los jefes sale de repetir el reparto de botín muchas veces.</li></ul>"]
    vistos = {}
    for p in props:
        lst = []
        buscar_supuestos(p.p, "Propuesta", lst)
        for donde, txt in lst:
            vistos.setdefault((llano(donde), llano(txt)), []).append(p.letra)
    if vistos:
        o.append("<h3>De la propuesta</h3><ul>")
        for (donde, txt), letras in vistos.items():
            solo = " (solo %s)" % ", ".join(letras) if varias and len(letras) < len(props) else ""
            o.append("<li><strong>%s:</strong> %s%s</li>" % (esc(donde), esc(txt), solo))
        o.append("</ul>")
    if parametros:
        o.append("<h3>De combate y ritmos</h3>")
        o.append(explicados(parametros))
    o.append("</section>")
    return "".join(o)


CLARO = ("--fondo:#f6f3ec;--panel:#fffdf8;--texto:#23201b;--tenue:#605a50;--linea:#d8d0c0;"
         "--a:#1f5f99;--b:#a4561a;--bien:#25663a;--ojo:#7c5a00;--mal:#9c2b2b;--sobre:#ffffff")
OSCURO = ("--fondo:#15140f;--panel:#1e1c17;--texto:#ece7dc;--tenue:#b0a898;--linea:#3d382e;"
          "--a:#7db4e8;--b:#e6a065;--bien:#86cf98;--ojo:#e3c065;--mal:#ee9090;--sobre:#15140f")

CSS = """
:root{%(claro)s}
@media (prefers-color-scheme: dark){:root:not([data-theme="light"]){%(oscuro)s}}
:root[data-theme="dark"]{%(oscuro)s}
*{box-sizing:border-box}
body{margin:0;background:var(--fondo);color:var(--texto);font:16px/1.45 system-ui,-apple-system,Segoe UI,Roboto,sans-serif;overflow-wrap:break-word}
.pagina{max-width:820px;margin:0 auto;padding:12px 16px 48px}
h1{font-size:1.5rem;margin:8px 0 4px}h2{font-size:1.25rem;margin:32px 0 10px;padding-bottom:4px;border-bottom:2px solid var(--linea)}
h3{font-size:1.05rem;margin:18px 0 8px}h4{margin:0 0 6px;font-size:1rem}p{margin:8px 0}ul{padding-left:20px}
.sub,.nota,figcaption{color:var(--tenue);font-size:.9rem}
nav{display:flex;flex-wrap:wrap;gap:6px;margin:10px 0}
nav a{color:var(--texto);border:1px solid var(--linea);background:var(--panel);border-radius:16px;padding:4px 11px;text-decoration:none;font-size:.85rem}
.bloque,.mision,.jefe{background:var(--panel);border:1px solid var(--linea);border-radius:10px;padding:12px;margin:12px 0}
.bloque h3{margin-top:0}.mision{border-left:6px solid}.mision h3{margin-top:0}
.cifras{display:grid;grid-template-columns:1fr 1fr;gap:8px}
@media (min-width:640px){.cifras{grid-template-columns:repeat(4,1fr)}}
.cifra{border:1px solid var(--linea);border-radius:8px;padding:8px}
.cifra b{display:block;font-size:1.3rem;line-height:1.2}.cifra span{font-size:.8rem;color:var(--tenue)}
.chip{white-space:nowrap;display:inline-block;border:1.5px solid currentColor;border-radius:6px;padding:1px 7px;font-size:.85rem;font-weight:600}
.chip.bien{color:var(--bien)}.chip.ojo{color:var(--ojo)}.chip.mal{color:var(--mal)}
.letra{display:inline-block;min-width:1.5em;text-align:center;margin-right:6px;font-weight:700;font-size:.85rem;color:var(--sobre);background:var(--a);border-radius:50%%}
.letra.l1{background:var(--b);border-radius:3px}
.leyenda{list-style:none;padding:0}.leyenda li{margin:4px 0}
.muestra{width:44px;height:18px;vertical-align:middle}
.scroll{overflow-x:auto;max-width:100%%;margin:8px 0}
table{border-collapse:collapse;width:100%%;font-size:.9rem}
th,td{border-bottom:1px solid var(--linea);padding:6px;text-align:left;vertical-align:top;overflow-wrap:normal}
thead th{font-size:.82rem;color:var(--tenue)}tbody th{font-weight:500}
.comp tbody th{width:36%%}.comp .chip{white-space:normal}.bloque .chip{white-space:normal}.datos tbody th{min-width:104px}
.grupo{font-weight:700}
.lista td:nth-child(2){min-width:110px}
figure{margin:10px 0}figure img{display:block;width:100%%;height:auto;max-height:80vh;object-fit:contain;border-radius:6px}
.zoom{display:block;width:100%%;padding:0;border:0;background:none;cursor:zoom-in}
summary{cursor:pointer;padding:6px 0;font-weight:600}
.extra{border-top:1px solid var(--linea);margin-top:8px}
.grafico svg{display:block;width:100%%;height:auto;max-width:720px}
svg text{fill:var(--texto);font-size:11px;font-family:system-ui,sans-serif}
.rej,.eje{stroke:var(--linea);stroke-width:1}
.serie{fill:none;stroke-width:2.5}.s0{stroke:var(--a)}.s1{stroke:var(--b);stroke-dasharray:7 4}
.m0{fill:var(--a)}.m1{fill:var(--b)}
svg text.mt{fill:var(--sobre);font-weight:700}
.b0{fill:var(--a)}.b1{fill:var(--b)}.raya{stroke:var(--tenue);stroke-width:2}
#visor{position:fixed;inset:0;z-index:10;background:#0b0a08;display:none;flex-direction:column}
#visor.abierto{display:flex}
#visor .barra-visor{display:flex;gap:8px;justify-content:flex-end;padding:8px 16px}
#visor button{font:inherit;color:#f2eee4;background:#2c2922;border:1px solid #6a6355;border-radius:8px;padding:8px 14px}
#visor .lienzo{flex:1;overflow:auto;touch-action:pan-x pan-y pinch-zoom;-webkit-overflow-scrolling:touch}
#visor img{display:block;max-width:none;margin:0 auto}
""" % {"claro": CLARO, "oscuro": OSCURO}

JS = """
(function(){
var v=document.getElementById('visor'),l=v.querySelector('.lienzo'),im=l.querySelector('img'),z=1;
function pon(n){var cx=(l.scrollLeft+l.clientWidth/2)/(l.scrollWidth||1),cy=(l.scrollTop+l.clientHeight/2)/(l.scrollHeight||1);
z=Math.min(8,Math.max(1,n));im.style.width=(l.clientWidth*z)+'px';
l.scrollLeft=cx*l.scrollWidth-l.clientWidth/2;l.scrollTop=cy*l.scrollHeight-l.clientHeight/2;}
function cierra(){v.classList.remove('abierto');document.body.style.overflow='';}
document.addEventListener('click',function(e){
var b=e.target.closest&&e.target.closest('.zoom');
if(b){im.src=b.querySelector('img').src;v.classList.add('abierto');document.body.style.overflow='hidden';z=1;pon(1);l.scrollTop=0;l.scrollLeft=0;return;}
var a=e.target.getAttribute&&e.target.getAttribute('data-v');
if(a==='mas')pon(z*1.6);if(a==='menos')pon(z/1.6);if(a==='cerrar')cierra();});
im.addEventListener('dblclick',function(){pon(z>1?1:2.5);});
document.addEventListener('keydown',function(e){if(e.key==='Escape')cierra();});
})();
"""


def _pagina(props, parametros, escala):
    imgs = Imagenes(escala)
    mapa = llano((props[0].r.get("mapa") or {}).get("nombre") or "")
    titulo = "Campaña de la demo" if mapa in ("rom", "mapa_c") else ("Campaña %s" % (mapa[:1].lower() + mapa[1:])).strip()
    secciones = [
        ("cifras", "Cifras", sec_cifras(props)),
        ("comparacion", "Comparación" if len(props) > 1 else "Resumen", sec_comparacion(props)),
        ("mapa", "Mapa", sec_mapa(props, imgs)),
        ("misiones", "Misiones", sec_misiones(props, imgs)),
        ("curva", "Nivel", sec_curva(props)),
        ("novedades", "Novedades", sec_novedades(props)),
        ("jefes", "Jefes", sec_jefes(props)),
        ("supuestos", "Supuestos", sec_supuestos(props, parametros)),
    ]
    return "".join([
        '<!doctype html><html lang="es"><head><meta charset="utf-8">',
        '<meta name="viewport" content="width=device-width,initial-scale=1">',
        "<title>%s</title><style>%s</style></head><body><div class='pagina'>" % (esc(titulo), CSS),
        "<h1>%s</h1><p class='sub'>Campaña simulada. Son cálculos, no una partida jugada.</p>" % esc(titulo),
        "<nav>%s</nav>" % "".join('<a href="#%s">%s</a>' % (i, n) for i, n, _ in secciones),
        "".join(s for _, _, s in secciones),
        "</div><div id='visor' role='dialog' aria-label='Imagen ampliada'><div class='barra-visor'>"
        "<button type='button' data-v='menos'>&#8722;</button><button type='button' data-v='mas'>+</button>"
        "<button type='button' data-v='cerrar'>Cerrar</button></div><div class='lienzo'><img alt='Imagen ampliada'></div></div>",
        "<script>%s</script></body></html>\n" % JS,
    ])


def generar(entradas, parametros=None):
    """Devuelve el HTML; reduce las imágenes si pasa de MAX_BYTES."""
    global GOLPE_APRENDIDO_S, GOLPE_PRIMERA_S
    jefe = (parametros or {}).get("jefe") or {}
    GOLPE_APRENDIDO_S = jefe.get("intervalo_golpe_aprendido_s", GOLPE_APRENDIDO_S)
    GOLPE_PRIMERA_S = jefe.get("intervalo_golpe_primer_intento_s", GOLPE_PRIMERA_S)
    props = [Prop(i, e) for i, e in enumerate(entradas)]
    for escala in (1.0, 0.8, 0.65, 0.5, 0.35):
        pagina = _pagina(props, parametros, escala)
        if len(pagina.encode("utf-8")) <= MAX_BYTES:
            return pagina
    raise ValueError("El informe pasa de 12 MB incluso con las imágenes reducidas")
