# Lote 02 de lore: vídeos y montaje definitivo en Remotion

Sesiones del 2026-11-26 (01 Los Bebés), 2026-11-27 (02 Gaspar) y 2026-11-28 (03 Don Tomás). Guiones, textos de los posts y tabla de lo publicado en `assets/videos/guiones/lote-02.md`.

## 03 · Don Tomás (`CÓDICE · II`)

- **Vídeo:** `assets/videos/lore02_03_don_tomas_remotion.mp4` (66,6 s, con voz). Sale el Párroco (guardia con los brazos en X, rezar de pie, de rodillas) y los monaguillos en formación 3×3 cuando se habla de ellos. Enlaza con el 09 del lote 01 (monaguillos) y con el 02 (Gaspar firma su condena).
- **Animaciones nuevas del Párroco** para vídeo (`tools/characters/build_exvoto_parroco_video.py`, escala del juego: fitZoom 0,93 frente a 0,86 de la monja). La guardia no cabe en 160 px con los brazos en alto: va en lienzo 192 con `pixelCell: 160` en su `settings.json`, campo nuevo de `render_guiones.py` que mantiene el tamaño de píxel. Sin el campo el generador hace lo mismo que antes (razonado sobre el código; no se re-renderizó un vídeo anterior).
- **Voz de Tomás:** muestra 2 de 3, recortada a `assets/videos/voces/tomas_cita.mp3`. Feedback del usuario: las muestras de diseño, solo la cita y el mínimo de la API (apuntado en la skill).
- **Pregunta:** «¿Habrías abierto la puerta?». Título: «Por esta puerta no pasáis · Códice».

![Fotogramas del montaje en Remotion](assets/lore02_03_don_tomas_remotion_tira.png)

## 02 · Gaspar (`CÓDICE · IV`)

- **Vídeo:** `assets/videos/lore02_02_gaspar_remotion.mp4` (69,3 s, con voz). Sale solo el Ojo (`ojo_look`, `ojo_walk`, `ojo_sentence`), la vela apagada a sus pies cuando se nombra a Remedios y un plano en negro para el momento de los ojos.
- **Lore nuevo** (`LORE.md`, el Ojo del Tribunal): la primera condena de Gaspar fue la de Remedios. La miró, vio a quien repartía el pan de los diezmos, dudó, firmó igual y esa noche se arrancó los ojos; sus inquisidores hicieron lo mismo. Elegido por el usuario frente a «un monaguillo», que se pisaba con el vídeo de don Tomás.
- **Pregunta:** «¿Juzgar sin mirar es justicia?». Título: «Se arrancó los ojos para no perdonar · Códice».

![Fotogramas del montaje en Remotion](assets/lore02_02_gaspar_remotion_tira.png)

## Remotion + la plantilla, estilo definitivo

Decisión del usuario (2026-11-27): lo que se publica es el montaje de Remotion con la plantilla del tema (`GameBox`). El render clásico pasa a ser un paso intermedio.

- `render_guiones.py` escribe el plan de montaje (`scratch/codice-video/<prefijo>/remotion.json`: planos, tramos, cabecera, pregunta).
- En `C:\codexlocal\devlog` (fuera del repo): `src/lore/prepare_lore.py` lo convierte en `public/<id>/` y `src/lore/<id>.json`, y la composición genérica `src/lore/LoreVideo.tsx` monta cualquier vídeo. Cada vídeo nuevo es una línea en `src/Root.tsx`.
- Flujo de tres comandos en la skill `codice-lore-video` (regla 11 y «Flujo recomendado»).

MDs: el 02 cambia `LORE.md` (sincronizado con `arpg`); el 03 no cambia ningún MD de la taxonomía.
