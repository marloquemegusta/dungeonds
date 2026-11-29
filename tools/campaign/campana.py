"""Entrada única del simulador de campaña.

python tools/campaign/campana.py propuestas/a.json [propuestas/b.json] --out <dir>
Simula, estima, pinta y escribe resultado_<id>.json y <dir>/campana.html.
"""
import argparse
import json
import os
import sys

AQUI = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, AQUI)

import informe  # noqa: E402


def localizar(ruta):
    """Acepta rutas relativas al directorio actual o a tools/campaign."""
    for c in (ruta, os.path.join(AQUI, ruta)):
        if os.path.isfile(c):
            return os.path.abspath(c)
    raise SystemExit("No encuentro el archivo: %s" % ruta)


def a_json(o):
    if hasattr(o, "item"):  # escalares de numpy
        return o.item()
    if hasattr(o, "tolist"):
        return o.tolist()
    if isinstance(o, (set, tuple)):
        return list(o)
    raise TypeError("No se puede guardar un %s" % type(o).__name__)


def main(argv=None):
    ap = argparse.ArgumentParser(description="Simulador de campaña: informe para móvil.")
    ap.add_argument("propuestas", nargs="+", help="una o dos propuestas .json")
    ap.add_argument("--out", required=True, help="carpeta de salida")
    ap.add_argument("--parametros", help="supuestos de combate y ritmos (por defecto parametros.json)")
    ap.add_argument("--sin-imagenes", action="store_true", help="no pintar mapas")
    args = ap.parse_args(argv)
    if len(args.propuestas) > 2:
        ap.error("como mucho dos propuestas")

    from simula import simular
    from tiempos import estimar

    ruta_par = localizar(args.parametros or os.path.join(AQUI, "parametros.json"))
    with open(ruta_par, encoding="utf-8") as f:
        parametros = json.load(f)
    os.makedirs(args.out, exist_ok=True)

    entradas, usados = [], set()
    for ruta in args.propuestas:
        resultado = simular(localizar(ruta), ruta_par)
        resultado = estimar(resultado, parametros)
        # El JSON se relee para que el informe vea lo mismo que queda en disco.
        texto = json.dumps(resultado, ensure_ascii=False, indent=1, default=a_json)
        pid = resultado.get("propuesta", {}).get("id") or os.path.splitext(os.path.basename(ruta))[0]
        while pid in usados:
            pid += "_2"
        usados.add(pid)
        salida = os.path.join(args.out, "resultado_%s.json" % pid)
        with open(salida, "w", encoding="utf-8", newline="\n") as f:
            f.write(texto + "\n")
        print("escrito", os.path.abspath(salida))

        entrada = {"resultado": json.loads(texto), "imagenes": None, "imagenes_completa": None}
        if not args.sin_imagenes:
            from pinta import pintar
            fondos = os.path.join(AQUI, "fondos")
            entrada["imagenes"] = pintar(resultado, "principal", fondos)
            if not entradas:  # el completista solo se dibuja para la propuesta principal
                imgs = entrada["imagenes"]
                p_comp = os.path.join(args.out, "poster_completo.jpg")
                imgs["completo"].convert("RGB").save(p_comp, "JPEG", quality=90)
                print("escrito", os.path.abspath(p_comp))
                for mid, im in imgs["misiones"].items():
                    p_mis = os.path.join(args.out, "mision_%s.jpg" % mid)
                    im.convert("RGB").save(p_mis, "JPEG", quality=90)
                    print("escrito", os.path.abspath(p_mis))
                entrada["imagenes_completa"] = pintar(resultado, "completa", fondos)
        entradas.append(entrada)

    pagina = informe.generar(entradas, parametros)
    destino = os.path.join(args.out, "campana.html")
    with open(destino, "w", encoding="utf-8", newline="\n") as f:
        f.write(pagina)
    print("escrito %s (%.2f MB)" % (os.path.abspath(destino), os.path.getsize(destino) / 1e6))
    return 0


if __name__ == "__main__":
    sys.exit(main())
