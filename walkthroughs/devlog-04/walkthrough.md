# Devlog 4: ¿cuándo está cargado el rayo?

Entrega de vídeo para redes. Sin cambios en el juego. Versión final en español e inglés, publicada en Instagram el 2026-11-28.

## Qué se hizo

Vídeo vertical (1080x1920; 42 s en español, 39 s en inglés), formato «Elegid vosotros»: el problema (no se sabía cuándo estaba cargado y parecía un láser de ciencia ficción), las señales A «Llama», B «Latido» y C «Aureola», por qué C y la pregunta al público. El disparo de las tres variantes no se enseña porque se está rediseñando.

- Planos: fotogramas de la ROM de la ronda A/B/C (`proto/laser-a`, 275d4897), 4x, a cámara lenta. El tramo del instante de cargado va el doble de lento que el resto.
- Montaje en Remotion fuera del repo (`C:\codexlocal\devlog`): composición `Devlog4`, `src/episodes/ep04.ts`, clips con `scripts/ep04_clips.py` (lee `review/frames/`).
- Guion, textos para redes y vista previa: [`guion.html`](guion.html).
- `review/` (no versionar): fotogramas copiados, borrador `ep04_borrador.mp4`, vista previa y `abc_vertical.mp4`.

## Versiones finales

`assets/videos/devlog/ep04.mp4` y `ep04_en.mp4` (composiciones `Devlog4` y `Devlog4EN`). Voz y subtítulos: `scripts/ep04_voz.py` (en el audio en inglés se corta la primera toma de «I pick C»). Gancho, plano de la C y cierre salen de la grabación de la DS (`scripts/ep04_ds.py`), hecha con la mini ROM de la rama `proto/laser-demo` (SELECT cambia la señal; sin commit).

## Publicado

Reels en Instagram: inglés en thecodexnds y español en elcodicends. YouTube lo sube el usuario.

## Evidencia

![Hoja de contacto de la versión en español](assets/ep04_hoja.png)

Rayo anterior en movimiento: [`assets/antes.gif`](assets/antes.gif).

## MDs

Sin cambios en los documentos del juego.
