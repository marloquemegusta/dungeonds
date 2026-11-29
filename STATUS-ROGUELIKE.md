# STATUS-ROGUELIKE.md - Estado del roguelike (congelado)

Primero el estado necesario para retomar el trabajo sin depender del chat; después, las entregas recientes verificadas (más nueva primero, como mucho ~6; las anteriores pasan a `STATUS-ARCHIVE.md`). Es el estado del juego de `roguelike` (Acto I por encuentros); el ARPG tiene el suyo en `STATUS.md`.


## Estado actual (2026-11-29)

**Qué es hoy el juego** (detalle en `DESIGN-ROGUELIKE.md`, «Estado vigente»): la ROM por defecto es el Acto I por encuentros: 15 stages en 3 actos (4 encuentros + 1 jefe), salas hechas a mano de 2 pantallas con barrera que se abre al limpiarlas, 14 pasillos con relicario normal (1 Don por pasillo), El Abanderado como jefe (stages 5, 10 y 15) con relicario dorado en su sala al vencerlo (1 Reliquia) y Altar en el pasillo final («Fin de la demo»). Sin marea, sin horda continua, sin gemas ni experiencia. El héroe carga el rayo y, al volver a pulsar, la carga empieza al instante (no hay recuperación tras disparar).

**En qué punto está:**
- **Demo de 50 pantallas:** la ROM de la variante `demo-rogue` en `roguelike` es la demo (`DESIGN-ROGUELIKE.md` §6.14); el usuario la jugó en la DS («bastante bien»). Siguiente sesión: seguir trayendo cosas del ARPG. Pendientes: la Monja de cera curando sin verse en la ROM (pantalla 10); «Tiempo» del HUD fijo en 0:00 y texto inferior tapado por la reja (ya pasaba antes); pantallas largas (~50 s con el bot); dureza real de los jefes por ver; rendimiento en la DS sin medir y heap libre ~72 KB; el tutorial muestra la imagen antigua «ENC 1 DE 14»; `tools/generate_player_sprites_c.py` desfasado respecto al `player_sprite.c` copiado; carga de arte al nacer cada pantalla (posible hipo, sin medir). Lección: el primer intento se hizo por error sobre el ARPG (`feat/demo-roguelike`, abandonada, referencia de bot y balance) porque las pruebas saltaban el menú y nadie lo comparó con el roguelike.
- Método de diseño sala a sala (`DESIGN-ROGUELIKE.md` §6.13.10): hecha la primera vuelta del Ojo táctico y la guarnición; siguen la procesión ligera, el balcón y la primera sala media.
- Stats del rayo (`feat/stats-rayo`, 2026-11-19, a probar en la DS): carga base 0,8 s, alcance base 110, Prisa −6 frames por rango hasta carga 8 (`DESIGN-ROGUELIKE.md` §6.12.10); retirada la recuperación muerta del código.
- Sin programar: atrio, flanqueo coordinado de los Exvotos, invocador, catálogo v3, Campanero, El Paso y los actos II y III.
- Sin medición `perf` en la DS del último ciclo (intro, coberturas, Ojo táctico).
- Remate (`L`): la embestida previa y la cámara pegada al héroe se probaron a mano con buena pinta (`feat/remate-tuning`, 2026-11-18); falta un testeo más a fondo del balance de alcance, tambaleo, feedback y recarga, sin pasada de escenarios ni medición `perf` en la DS.

**Fallos y deuda conocidos** (una sola lista; detalle técnico en `TECHNICAL.md` §4):
- `test_bestiary_assets_contract` falla: `tools/gen_bestiary_exvoto.py:23` apunta a un worktree borrado (`exvoto-anim`).
- 4 escenarios `enemy_ojo_*` fallan por expectativas desfasadas (heredado de `roguelike`): `esquiva_saliendo_de_la_linea` y `heroe_entra_en_la_llamarada` piden `nav_y` con 0,5 px de diferencia; las dos `llamarada_pasa_*` piden estado del cargador 12 y sale 14.
- `encuentros_smoke` falla en el relicario (sin diagnosticar; no se sabe si ya fallaba antes).
- `scenarios/intro_tarjetas.json` (5 tarjetas) desfasado frente a las 6 de la ROM; no verificado.
- La rotura del relicario se ve poco porque la oferta de Don la tapa.
- Ganchos de prueba por retirar cuando la variante de encuentros sea el único juego: `g_enc_debug`, bot de encuentros, `g_abc_debug`, `g_upg_debug`.
- Data abort intermitente en hardware, sin causa conocida (`TECHNICAL.md` §4.4).

### Entregas recientes (más nueva primero)

- **Demo de 50 pantallas (`feat/demo-rogue2`, 2026-11-29, en `roguelike`):** variante `demo-rogue`: Subida de 50 pantallas con Campanero (25) y Abanderado (50), cartas cada dos pantallas y enemigos portados del ARPG (Bebé, Párroco, Súper Monja, Monja de cera). Jugada por el usuario en la DS: «bastante bien». Verificado: capturas de la ROM por criterio y bot de pantallas; sin `perf` en la DS. Falta: ver la cura de la Monja de cera en la ROM. [`walkthrough`](walkthroughs/demo-rogue2/walkthrough.md).
- **Los Bebés gatean en los vídeos de lore (2026-11-26, en `roguelike`):** clips nuevos `exvoto_bebe_gatear` (cabeza alzada, se les ve la cara), `exvoto_bebe_rezar` y `exvoto_bebe_walk` en el generador; aprobado el gateo por el usuario. No cambia la ROM. Verificado: GIF y carga en 8 direcciones. Falta renderizar el vídeo 01. [`walkthrough`](walkthroughs/bebe-gatear/walkthrough.md).
- **Vídeo de lore 06 Inés (2026-11-25, en `roguelike`):** vídeo CÓDICE · II listo y sin publicar (56,9 s, con voz, estilo A), con la pregunta «¿Encubridora… o madre?». Defecto aceptado: la cita sale en 3 líneas; el solape del cierre se arregló en el generador clásico. Verificado: fotogramas; nadie ha escuchado el audio final. [`walkthrough`](walkthroughs/lore-lote-01/walkthrough.md).
- **Props por el lab rápido (`feat/props-lab-rapido`, 2026-11-24, en `roguelike`):** los props de la catedral se renderizan sin navegador (`export_prop_fast.cjs`, ≈14× más rápido); 15 piezas con GLB regeneradas (santo, santo_der espejado con la luz correcta, vela, banco_entero, banco_volcado con pose nueva, etc.) y aceptadas por el usuario. Build 0 avisos; host tests del kit, guardrails y strip PASS; captura de la catedral revisada; sin medición en la DS (cambio de herramienta). Falta: las 8 lápidas `_h/_v` siguen sin GLB. **Pendiente de limpieza:** borrar el worktree `.worktrees/props-lab-rapido` y la rama `feat/props-lab-rapido` (ya mergeada; sus assets ignorados ya están en el repo principal salvo los PNG de depuración de paleta, que regenera el bake). [`walkthrough`](walkthroughs/props-lab-rapido/walkthrough.md).
- **Vídeo de lore 11 El Campanero de Ánimas (2026-11-24, en `roguelike`):** dos montajes listos y sin publicar (clásico y Remotion `Lore11`), con la voz de Simón (CÓDICE · VI) y el tañido; la campana sale como plano de objeto con su badajo. `LORE.md` incorpora al Campanero (Simón Requena). Verificado: fotogramas revisados; nadie ha escuchado el audio final. Detalle: [`walkthroughs/lore-lote-01/`](walkthroughs/lore-lote-01/walkthrough.md).
- **Vídeos de lore y devlog: tema visual propio (`feat/video-tema`, 2026-11-24, en `roguelike`):** todos los vídeos usan el mismo estilo de arte del juego: fondo negro, cajas con la piedra del inventario ARPG teñida de rojo y marco dorado, letra Palatino a 1 bit del juego, marfil/oro/ceniza (antes parecían genéricos de IA). Kit en `tools/video_theme/`; `render_guiones.py` y `render_codice_video.py` pintan los textos con él. Verificado con fotogramas y GIF de Lore11 y Devlog1; `render_codice_video.py` solo con sintaxis (necesita ElevenLabs); el proyecto Remotion (fuera del repo) lleva el tema copiado sin commit. [`walkthrough`](walkthroughs/video-tema/walkthrough.md).


### Notas técnicas
- Arquitectura, presupuestos y mediciones vigentes (CPU 1,58 ms de media en la DS, tiles 948/1024, EWRAM 3,38 de 3,5 MiB): `TECHNICAL.md` §3.3. Diagnóstico en la DS: `PERF_PROFILE` (`include/perfprof.h`, `fat:/dungeonds_perf.log`) y `crashlog` (`CRASHLOG_ENABLED`); ambas apagadas por defecto, se leen con `fetch-device-log.ps1`.

### Siguientes pasos
1. **Probar los stats del rayo en la DS** (`feat/stats-rayo`) y ajustar carga base, alcance y Prisa.
2. **Seguir el método sala a sala** (`DESIGN-ROGUELIKE.md` §6.13.10): partida de referencia, después la procesión ligera, el balcón y la primera sala media.
3. **Contenido que falta para una partida completa:** actos II y III, Campanero y El Paso, escenario que cambia tras cada jefe (`DESIGN-ROGUELIKE.md` §6.13).
4. **Retirar ganchos de prueba** cuando la variante de encuentros sea el único juego.

Deuda del motor sin prioridad: timestep y lo anotado en `TECHNICAL.md` §4.5.

### Trabajo en ramas sin mergear
- **Verja semitransparente** (`feat/verja-semitransparente`): **necesaria, mergear más adelante**. La verja de entrada se levanta al acercarse; la trasera queda a ~37 % de opacidad tras cruzarla.
- **Muerte por rotura** (`feat/muerte-rotura`): **exploración pendiente**. El enemigo se rompe en 10-16 trozos con rebote.

### Ramas aparcadas
- Solo existe `origin/feat/v03-mazmorra` (WIP de 2026-11-04/05, sin probar en la DS). Borrar el 2026-12-06 si no se ha usado.
