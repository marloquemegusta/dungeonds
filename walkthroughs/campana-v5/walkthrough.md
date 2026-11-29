# Campaña de la demo «Seis penitencias» v5 (Ronda 4)

Entrega de diseño y simulación. No toca la ROM: no hay capturas del juego.

## Qué se decidió

- Pasivas por habilidad y nivel: 10 pasivas de la demo (Vía Crucis sustituye a Cirio roto en el Rayo; Absolución pasa a pasiva; Charco y Cirio roto pasan a Levantar). Una pasiva de premio queda reservada hasta su entrega.
- Premios por misión y botín con campana ±2 confirmada; escalado acotado.
- Jefes con objetivo fijo y vida de partida (`vida_x` por jefe).
- Plan de sesiones en 3 tandas (tanda 1: «Esqueleto de campaña» y «Sistemas del botín v5»).

Detalle en `DESIGN.md` §5, §7 y §18; lo retirado de v4, en `DESIGN-ARCHIVE.md`.

## Cifras finales (simulador)

- Duración: normal 62,6 min · rápido 41,9 · completista 68,6.
- Por misión: M1 6,6 · M2 13,9 · M3 9,2 · M4 12,4 · M5 8,1 · M6 12,3 min.
- 39 % de piezas bloqueadas al caer; Lanza equipada 87 %; huida con 43 s de margen; mayor hueco sin recompensa 8,7 min.

## Cómo reproducirlo

Desde `tools/campaign`:

`python campana.py propuestas/campana-final-v5c.json propuestas/campana-final-v4.json --parametros propuestas/parametros-v2-final.json --out <carpeta>`

Artifact: https://claude.ai/artifact/7dtFoGigBBqMRppP7qewvD

## Riesgos para la DS

Nada medido en la consola (no hay `perf`). Los números de la campaña son del simulador; el botín y las auras de Levantar con muchos levantados deberán medirse al programarse.

## Imágenes

Son salidas del simulador (no capturas de la ROM), reducidas.

![Póster de la campaña](assets/poster_completo.jpg)

![Misión 1](assets/mision_m1.jpg)
![Misión 2](assets/mision_m2.jpg)
![Misión 3](assets/mision_m3.jpg)
![Misión 4](assets/mision_m4.jpg)
![Misión 5](assets/mision_m5.jpg)
![Misión 6](assets/mision_m6.jpg)
