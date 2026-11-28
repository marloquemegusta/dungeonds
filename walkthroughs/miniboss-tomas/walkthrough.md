# Miniboss don Tomás (Capilla del párroco, ARPG)

Rama `feat/miniboss-tomas`, base `arpg`. Mini ROM de trabajo: variante `arpg-tomas`.

## Qué cambia para el jugador
- **Diálogo con texto a máquina** y «pip» grave (`dialog.c`): congela el combate y dibuja una caja con la frase.
- **Encuentro:** grupo de la Capilla del párroco con 4 monjas de cera, 4 monaguillos y el Párroco (don Tomás). Escena de entrada con dos líneas; los monaguillos salen y se refugian en fila junto al altar.
- **Combate:** doble escudo, guardia con los brazos cruzados, aviso, mazazo y ventana de castigo. Al caer al 25 % se arrodilla suplicando (no recibe daño), recobra la lucidez con dos líneas, se levanta tambaleante y se remata.
- **Animaciones propias:** guardia, mazazo, de rodillas, levantándose; re-iluminadas con la luz de velas en los 12 paquetes de luz.
- **Arreglo de paso:** el índice del paquete de luz no encontraba los nombres de 24 caracteres (caían al arte de día).
- **Guardado:** se abre en `r+b` con 90 frames de retraso.

## Verificación
- Build 0 avisos. Escenarios `miniboss_tomas_*` (6) y `verif_tomas_duelo` PASS; `miniboss_tomas_escondidos_mov` PASS; `test_guardrails` PASS. Verificador aparte en la ROM.
- Sin medir en la DS (variante `perf`): FPS y tiempo de guardado.

## Evidencia
Frases de los diálogos: ![frases](assets/v2_frases_hoja.png)

Arrodillado, fotogramas: ![kneel](assets/v3c_kneel_frames.png)

Ciclo de animación: ![ciclo](assets/v3_tomas_ciclo.gif)

Arco de la súplica y diálogo: ![arco](assets/v7_arco.png) ![dialogo](assets/v7_dialogo_arrodillado.png)

Luz de velas frente a la de día: ![luz](assets/v11_dia_vs_velas.png) ![zoom](assets/v12_zoom_arrodillado.png)

Duelo completo (aviso, mazazo, arrodillado): ![duelo](assets/verif5_duelo_arrodillado.png) ![rayo](assets/verif5_duelo_rayo3.png)

Los GIFs de comparación v8 y v9 (10-16 MB cada uno) no se versionan por tamaño.

## Pendiente
- Medir FPS y guardado en la DS con la variante `perf`.
- Los monaguillos tardan unos segundos en llegar andando al altar.
- La guardia de brazos cruzados se lee poco a escala DS.

## Documentos
`DESIGN-ARPG.md` (sección don Tomás), `TECHNICAL.md` (§3.3.1, §3.6c, §5.7, línea de Don Tomás), `assets/MANIFEST.md`, `STATUS-ARPG.md`, `STATUS-ARCHIVE.md`.
