# Sor Leonor, miniboss de la Galería de la monjaraña

Rama `feat/escena-leonor`, fusionada en `arpg` el 2026-11-29. Diseño en `DESIGN.md` (Galería de la monjaraña, miniboss Sor Leonor; luz «Verde enfermizo»).

## Qué cambia para el jugador

- Al subir por el pie de la sala (ahora abierto) y acercarse a las monjas que rezan, se congela el combate y rezan en voz alta; apagón; aparece Leonor detrás del cascarón de la monja del centro y habla.
- Al cerrar el último texto: flecha arriba parpadeando, la cámara se desliza hasta Leonor, ella late dos veces y se arquea despacio en puente (16 fotogramas, siempre de frente); empieza el combate.
- Luz de la sala más verde e intensa; el Ojo, el Párroco, el Bebé y las formas araña llevan la luz de la sala.
- Las Monjas de cera despiertan al empezar el combate y Monjas y Monaguillos se poseen junto a Leonor.

## Evidencia (ROM completa, escenarios)

Apagón y entrada de Leonor:

![apagon](assets/apagon_escena.gif)

Puente lento (fotogramas ampliados):

![puente](assets/puente_lento_zoom.png)

Luz antes y después:

![luz](assets/luz_antes_despues.png)

Paso al pie de la sala:

![pie](assets/pie_sala.png)

Posesión (formas araña de Monjas y Monaguillos):

![posesion](assets/posesion_v2_hoja.png)

Comprobación de la luz del héroe en la ROM completa tras la escena (andar arriba, `punch_a` y `punch_b` abajo): el héroe lleva el mismo verde oliva al andar y al dar puñetazos.

![heroe](assets/puno_luz_heroe_zoom.png)

## Verificación

- Build sin warnings nuevos tras fusionar con `arpg` (clips de Leonor renumerados a 25-26 porque Tomás ocupa 21-24; `monjarana` y `sala_14.rmk` rehorneados).
- Escenarios `arpg_leonor_apagon`, `arpg_leonor_posesion` y `arpg_leonor_pie` PASS (el de `pie` espera un segundo más: el héroe llega algo después con la carga actual).
- Sin medición `perf` en la DS.
