# Contrato entre las piezas del simulador de campaña

Todo en Python 3 del host (numpy y PIL disponibles). Sin dependencias nuevas. No toca `source/` ni la ROM.
Archivos LF (en Windows, escribir con `newline="\n"`).

```
tools/campaign/
  campana.py        entrada única (dueño: informe)
  datos.py          lee las cifras del juego desde los fuentes C (dueño: simulador)
  simula.py         recorrido perfecto: XP, nivel, botín (dueño: simulador)
  tiempos.py        combate, jefes, duraciones (dueño: tiempos)
  parametros.json   supuestos de combate y ritmos (dueño: tiempos)
  pinta.py          recorrido sobre el póster (dueño: pintor)
  informe.py        HTML autocontenido y comparador (dueño: informe)
  fondos/mapa_c.jpg + mapa_c.json   fondo limpio del póster (dueño: fondo)
  mapas/mapa_c.json     grafo (ya escrito, no cambiar el formato)
  propuestas/*.json     propuestas (ya escritas, no cambiar el formato)
```

## Propuesta
Ejemplo completo: `propuestas/campana-demo.json`. `hereda: <id>` = carga esa propuesta del mismo directorio y sobrescribe las claves de primer nivel presentes.
- `curva`: `{"tipo":"rom"}` (tabla `s_arpg_xp_needed`) o `{"tipo":"geometrica","primero":P,"factor":F}` (pasar de L a L+1 cuesta P·F^(L-1)).
- `poblacion` (regla `peldano`): peldaño = nave + objetos entregados + 1 si llevas uno, con `tope`. Por encima de la nave de la sala se usa la lista del juego de ese peldaño; `peldano5` = `{cantidad, ascensos_por_grupo}` sobre la lista de la Nave 4. Las salas especiales no cambian.
- `poblacion.listas` (opcional): `{"3": [ {tipo: n}, ... ]}` sustituye la lista de grupos de ese peldaño (se reparten en orden por sala y bloque; no se aplica `peldano5`).
- `poblacion.salas` (opcional): `{"<sala>": {"<bloque>": {tipo: n}}}` fija grupos concretos, sea cual sea el peldaño.
- `fuentes` (opcional, o `--fuentes` en `simula.py`): raíz de otro árbol del repo del que leer salas, grupos y cifras. `"mapa": "rom"` toma las puertas de `s_rooms[]`.
- `jefes.momento`: `mision` o `final`. Con `bloque`: grupo fijo con `vida`, `xp` y `escolta` propios. Con `grupo`: grupo especial del juego (`escolta` opcional lo sustituye). Con `de_la_rom`: el Abanderado del juego.
- `misiones`: `ida`, `vuelta` (vacía = fin), `jefe`, `da`, `repuebla_vuelta`, `abre_atajos`, `premio_entrega`. `misiones_libres`, `opcionales`, `premios_fijos`, `cerraduras`, `altares`, `campamento` y `novedades` completan la propuesta.
- Reglas del recorrido: entrar en una sala mata al instante a sus enemigos y recoge todo; los muertos no reaparecen en la misma salida; el nivel solo sube al dormir; cofres y premios, solo la primera vez. Dos salas seguidas necesitan puerta o atajo abierto; el simulador falla con un mensaje claro si algo no cuadra.

## Coordenadas dentro de una sala
`x` 0..208 (suelo, izquierda→derecha), `y` 0..bloques·384 desde el borde de abajo hacia arriba. Bloque k = filas y∈[k·384, (k+1)·384], k=0 abajo. Los enemigos de `room_enemies()` del póster vienen como (x, y_local desde ARRIBA del bloque, k): y = k·384 + (384 − y_local).
Puerta L: x=0; R: x=208; su y sale de `pantalla` como en `door_cy()` de `tools/poster/poster_arpg.py`. Puerta U: (104, bloques·384); entrada desde abajo: (104, 0).

## `simula.py`
`simular(ruta_propuesta, ruta_parametros=None) -> dict`; CLI `python simula.py prop.json -o res.json`. No calcula tiempos de combate (eso es `tiempos.py`); sí el tiempo andado en limpio.
```
{
 "propuesta": {...propuesta ya resuelta...},
 "mapa": {...},
 "salas": {"0": {"nombre":..,"bloques":..,"nave":..,"nivel":..,"puertas":[..]}},
 "rutas": {"principal": RUTA, "completa": RUTA}
}
RUTA = {
 "pasos": [ { "i":0, "mision":"m1", "tramo":"ida"|"vuelta"|"opcional", "sala":8, "primera_vez":true, "repoblada":false,
     "puntos":[[x,y],...],            // polilínea andada dentro de la sala, de la entrada a la salida
     "andar_px": float, "andar_s": float,   // incluye px de cruzar el hueco entre salas
     "grupos":[{"bloque":0,"enemigos":{"bebe":6,"monja_cera":1}}],
     "enemigos":{kind: cantidad},     // suma del paso (vacío si ya estaba limpia)
     "xp": float, "xp_acumulada": float, "nivel": int, "nivel_pendiente": int,   // pendiente = el que tendrá al dormir
     "botin":[RELIQUIA], "equipa":[RELIQUIA],  // equipa = cambios de equipo notables (premios garantizados) al ponérselos
     "novedades":["Rayo"], "jefe": null|"prisionero" } ],
 "misiones": [ {"id","nombre","color","andar_s","xp","nivel_salida","nivel_al_dormir","enemigos":{...}} ],
 "jefes": [ {"id","nombre","sala","mision","nivel":int,"equipo":EQUIPO,"equipo_mala_suerte":EQUIPO,"piezas":["texto legible"],"vida":..,"escolta":{...},"paso":i,
             "vuelta_tras_morir": {"andar_s":..,"grupos":[...]}  // desde el campamento o el altar más cercano ya visitado hasta el jefe, con la población normal renovada
           } ],
 "pantallas": {"total_mapa": int, "visitadas": int}   // 1 bloque = 2 pantallas; visitadas = salas distintas de la ruta
}
EQUIPO = {"rayo_dano_pct","rayo_carga_pct","ejec_dano_pct","vida_extra","mana_extra","regen_pct"}   // mediana (equipo_mala_suerte: percentil 10 de cada cifra)
RELIQUIA = {"escuela","rareza":0..4,"rareza_nombre","nivel","lineas":[{"tipo","valor"}],"aura":str|null,"origen":"cofre"|"premio"|"enemigo"}
```
Botín: Monte Carlo (≥200 semillas) para el equipo; `botin`/`equipa` del paso solo listan lo garantizado (cofres y premios, con su rareza mínima), tomando la semilla 1. Se equipa lo mejor por escuela con requisito nivel ≥ nivel de la reliquia (se re-evalúa al dormir); 2.º engarce desde nivel 5 (Pecho incluido).
Tipos de enemigo (`kind`): bebe, monaguillo, monja_cera, exvoto, ojo, cireneo, parroco, smonja, abanderado.

## `tiempos.py`
`estimar(resultado, parametros) -> resultado` (añade, no borra). CLI `python tiempos.py res.json -o res2.json [--parametros p.json]`.
Lee de `datos.py` las cifras del juego (`datos.cifras()`, ver abajo). Añade:
```
resultado["estimacion"] = {
  "rapido"|"normal"|"completista": {           // completista usa rutas.completa; los otros rutas.principal
     "total_s", "andar_s","combate_s","jefes_s","muertes_s","otros_s",
     "por_mision":[{"id","total_s","andar_s","combate_s"}],
     "linea_tiempo":[{"paso":i,"t_s":float al terminar el paso}] }
}
resultado["jefes_analisis"] = {"principal":[ {"id","nombre","nivel","duracion_s","vida_efectiva","golpes_que_aguanta",
     "golpe_limite_s",        // aguantas si te alcanzan, de media, como mucho una vez cada X s
     "golpe_limite_mala_suerte_s", "intentos_fallidos": {"rapido":n,"normal":n,"completista":n},
     "vencible": bool, "muy_duro_a_la_primera": bool, "veredicto": "texto en castellano llano", "detalle":{...}} ], "completa":[...]}
resultado["novedades"] = {"ritmo":"normal","tramos_5min":[n,n,...],"lista":[{"nombre","tipo","t_s","mision"}],"mayor_hueco_s":..}
```

## `datos.py` (lo escribe el simulador)
`cifras() -> dict` con al menos: `vida_enemigo{kind}`, `xp_enemigo{kind}`, `dano_enemigo{kind}`, `xp_especial`, `xp_jefe`, `xp_cofre_base`, `curva_rom[]`, `heroe{vida_base,vida_por_nivel,mana_base,mana_por_nivel,regen_mana_por_s,velocidad_px_s}`, `rayo{dano,mana,alcance_px,carga_s}`, `puno{combo_dano}`, `remate{prob_vida,vida,prob_mana,mana,umbral_tambaleo}`, `monja_cura_pct_s`, `abanderado{vida,fases,invoca_cada_s,monaguillos_por_charco,tope_monaguillos,escolta{kind:n},reaparece_s,dano_contacto}`.
Leer de los fuentes con regex; constante fija comentada con su origen solo si no se puede leer.

## `pinta.py`
`pintar(resultado, ruta="principal", fondo_dir) -> {"completo": PIL.Image, "misiones": {id: PIL.Image recortada}}`.
`fondos/mapa_c.json` = `{"ancho":W,"alto":H,"salas":{"0":{"x0":px,"y0":py,"bloques":n}}}`: el punto de suelo (x,y) de la sala está en el píxel (x0+x, y0−y) de `mapa_c.jpg` (a la escala del jpg).

## `informe.py` / `campana.py`
`python tools/campaign/campana.py propuestas/a.json [propuestas/b.json] --out <dir>` → `<dir>/campana.html` (autocontenido, para móvil, ≤ 12 MB) + `resultado_<id>.json`. La primera propuesta es la principal; con dos, tabla comparativa.

## Botín v2: parámetros y overrides (r4 iter2)
- `parametros.json` -> `botin_v2.valor_legendaria` `{"LANZA":X,"DOBLE_SELLO":Y}`: la Legendaria de 0 líneas vale «+X % de daño» en `Reliquias.nota` (misma escala que una línea de daño, +3 por rareza) y compite en igualdad por cualquier hueco, el primero incluido. Sin la clave: modelo antiguo (45 fijo, 1.er hueco reservado a piezas con líneas).
- `botin_v2.dps_equivalente` (bool, por defecto false): si es true, la Lanza equipada suma además X % de daño de Rayo al equipo del combate (aproxima perforar la escolta). Con false solo hay valoración, y equipar la Lanza resta DPS en el modelo (conservador).
- `botin_v2.campana` `[min,max]` (por defecto `[-2,2]`): desplazamiento de nivel de cada drop de cofre/bolsillo/enemigo = suma de dos dados uniformes que reparten el rango (`lo//2..hi//2` y el resto); `[-2,2]` es el triangular de antes con la misma secuencia de tiradas.
- Propuesta: `jefes.<id>.vida_x` multiplica la vida (también de_la_rom, como el Abanderado) en el combate de `tiempos.py`; `pasivas_nivel_min` `{"PIRA":2}` cambia el nivel mínimo de una pasiva del catálogo; `bolsillos[].escuela` (`rayo`, `glifo`...) fija la escuela de la pieza del bolsillo.
- `botin_v2.campana_pesos` `{"-2":p,"-1":p,"0":p,"+1":p}` (r4 iter3): sustituye al rango; el desplazamiento se saca de una sola tirada con esos pesos (se normalizan). Sin la clave, rango como antes.
- Novedad `momento: "jefe_fase"` (`jefe`, `fase`, `fases`): cambio de fase del jefe, repartido uniformemente a lo largo de su pelea (`linea_tiempo[].jefe_ini_s`/`jefe_s` en `tiempos.py`). Con `entrar` la novedad cae al entrar en la sala (t previo al paso).
