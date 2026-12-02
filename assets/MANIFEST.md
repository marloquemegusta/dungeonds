# Catálogo de assets

Registro único de **todos los assets del juego**: de dónde sale cada uno, qué script lo convierte, qué usa la ROM y dónde se guarda. Cómo entra, cambia y sale un asset: §0 «Ciclo de vida». Las reglas de proceso que lo rodean (worktrees, rescate de assets al cerrar): `AGENTS.md`. Parámetros de render (resoluciones, clips, velocidades): `assets/sprites/characters/characters.json` y `TECHNICAL.md` §3; aquí no se duplican.

**Almacén:** `LFS` (en git, contenido guardado aparte por Git LFS; lo decide `.gitattributes`), `git` (normal), `derivado` (no se versiona; se regenera con el script) o `local` (solo en este disco; es una anomalía y debe resolverse).

Estado a 2026-11-19.

## 0. Ciclo de vida

Todo asset que use el juego está en este catálogo y versionado. Lo que no está aquí no existe para el proyecto.

**Dónde se guarda cada cosa:**
- **Originales** (modelos 3D de Tripo o Mixamo con sus texturas, vídeos finales): git con **Git LFS**. `.gitattributes` decide qué va a LFS (`*.fbx`, `*.glb`, `*.obj`, `*.blend`, `*.mp4` y las texturas de `assets/models/` y de las losas); basta con `git add` y `git push`. Detalle técnico: `TECHNICAL.md`, «Assets pesados: Git LFS».
- **Derivados** (FBX animados, GLB intermedios, renders del lab que se rehacen con un comando): no se versionan; los ignora `.gitignore` y se regeneran con el script que indica este catálogo.
- **Lo que lee la ROM** (`source/*.c` generados, `nitrofiles/`, paquetes de sprites, paletas): git normal, para compilar sin regenerar.
- **Lo que entra en LFS ocupa cupo para siempre** (10 GiB en la cuenta gratuita de GitHub), aunque se borre después. Por eso solo se adopta lo final.

**Etapas:**
1. **Entrada.** Todo lo descargado (zips de Tripo, packs, audio en bruto) cae en `assets/inbox/`, que git ignora. Ningún script lee de `inbox/`.
2. **Evaluación.** Las alternativas se comparan desde `inbox/` o el scratchpad (renders, rondas A/B/C). Nada de esto se versiona; la comparación queda en el walkthrough de la sesión.
3. **Adopción.** Solo cuando el usuario elige la versión que va al juego: se extrae a `assets/models/<tipo>/<pieza>/source/` (nombre de pieza y UUID de Tripo), se añade su fila a este catálogo y se commitea. Personajes y animaciones van separados: en `source/`, solo el modelo con esqueleto (accesorios en subcarpetas); en `assets/models/animations/<grupo>/<clip>.fbx`, solo esqueleto y movimiento, sin malla (de Mixamo se baja «sin piel»). El `build_<personaje>.py` los junta. El zip pasa a `assets/inbox/processed/`.
4. **Derivados.** Se generan con el script de este catálogo. Un retoque a mano de un derivado (por ejemplo, un banco roto editado en Blender) lo convierte en original: se guarda en `source/` y se registra. Así no vuelve a perderse.
5. **Sustitución.** Cuando una versión nueva sustituye a otra, la vieja se borra de la carpeta activa (sigue en el historial de git) y se apunta en §5 «Descartado» con su UUID. No se guardan variantes «por si acaso».
6. **Retirada.** Lo que sale del juego se borra y se apunta en este catálogo (qué era y su UUID). No hay carpeta de archivo: lo borrado se recupera del historial de git o de la copia completa del repo que se guarda antes de cada reescritura del historial.
7. **Limpieza del inbox.** Al cerrar la sesión que adoptó algo, y después del `git push`, se borran sus zips de `inbox/processed/`. Lo que quede suelto en `inbox/` se lista al usuario, que decide qué se borra.

**Al cerrar una sesión que toca assets:** este catálogo está al día, `git lfs ls-files` incluye los originales nuevos, `git push` sube también los datos de LFS y no quedan originales en uso solo en la carpeta principal (regla de rescate de `AGENTS.md` §4).

## 1. Mapa general

| Familia | Original (fuente) | Cómo se genera | Lo que usa la ROM | Almacén del original |
| :--- | :--- | :--- | :--- | :--- |
| Personajes | modelos 3D en `assets/models/characters/` (§2) | `tools/characters/build_*.py` (Blender) → lab con `characters.json` → `tools/generate_player_sprites_c.py` (paso `characters` y `bake` de `tools/rebuild_all.py`) | `source/player_sprite.c` | LFS (paquetes del lab en `assets/sprites/characters/`: git) |
| Retratos del bestiario | animaciones exportadas en `assets/sprites/bestiary/<anim>/` | `tools/gen_bestiary_portraits.py` (comprime cada dirección con `tools/lz10.py`) | `nitrofiles/bestiary/*.bin` (LZ10 por dirección) | git (ver §7, deuda de los `.h`) |
| Props de la catedral | `assets/models/environment/cathedral/props/` (§3) | `tools/props/prep_props.py` → `prerender_props.py` (lab rápido, `export_prop_fast.cjs`) → `bake_cathedral_kit.py` | `source/strip_kit.c` | LFS (renders en `assets/environment/cathedral/props/render/`: git) |
| Suelo de la catedral | cinco losas en `assets/environment/cathedral/floor_tiles/` (§4) | `tools/floor/rombos_tripo.py` | `floor/rombos_tripo/` → `strip_kit.c` | LFS |
| Lápidas | lápidas Tripo en `props/` (§3) | `tools/catedral_editor/gen/*` (cadena en su `README.md`) | `assets/environment/cathedral/lapidas/` → `strip_kit.c` | LFS |
| Muro izquierdo | arco gótico `f450c095` en `props/` | `tools/catedral_editor/gen/wall_row_glb.py` | `muros/muro_izq_128.png` → `strip_kit.c` | LFS |
| Muro de fondo de sala (ARPG) | mismo arco gótico `f450c095`; variante pasante con intradós de piedra | `tools/catedral_editor/gen/{arco_pasante,wall_end_glb,wall_end_compose}.py` (lab lento, ancho 928) | `muros/muro_fondo_ciego.png`, `muro_fondo_pasante.png` → `strip_kit.c` | git |
| Hueco lateral de dos módulos (ARPG) | muro lateral fino con dos módulos quitados: tapa y cara de corte del módulo norte, solo tapa del sur, suelo dentro del hueco | `tools/catedral_editor/gen/{wall_gap_glb,wall_gap_compose,ghost}.py` (lab lento, ancho 1586; `ghost.py` fija el encuadre) | `muros/hueco_izq.png` (24x264) → `strip_kit.c` | git |
| Paleta de la catedral | renders actuales | `tools/palette/extract_palette.py` | `assets/environment/cathedral/palette/palette.json` | git (derivado versionado) |
| Reclinatorio recoloreado (ARPG) | render del reclinatorio (`props/render/reclinatorio/`) | `tools/props/recolor_reclinatorio.py` (madera oscura, cruz plateada, cojín carmesí; +4 rojos a la paleta, 175/256) | `assets/environment/cathedral/props/render/reclinatorio/` y `palette.json` | git |
| Arenas (mazmorra) | `assets/arenas/arenas.json` | `tools/export_arenas.py` → `bake_arena.py` | `source/arena_dungeon_01.c` | git |
| HUD | corazón sagrado 3D `assets/models/hud/sacred_heart/` | `tools/hud/prerender_hud_heart.py` → `tools/generate_hud_icons_c.py` | `source/hud_icons_gfx.c` | LFS (PNG: git) |
| Iconos de objetos de misión (Sello, Lista, Clavo, Llave, Denuncia; 16×16, HUD y avisos) | dibujados en código | `tools/gen_quest_icons.py` → `assets/sprites/hud/quest_*.png` | `source/arpg_quest_icons.c` + `include/arpg_quest_icons.h` (dentro del programa) | git (PNG y C) |
| Reliquias y tomos del inventario | modelos 3D en `assets/models/items/` (§6) y `assets/models/hud/sacred_heart/`; la hostia del Glifo no tiene modelo: la genera `tools/make_relic_hostia.py` | giros 56×56 con `tools/render_item_spin.py`; icono de 24 px con `render_item_spin.py --icon24` + `tools/bake_item_icon24.py <slug>` (los seis primeros salieron del lab, con `generate_item_icons_c.py`, que ya no está en el repo) | `include/inv_item_art.h` + `nitrofiles/items/*.bin` | LFS (bins en git) |
| Reliquias y tomos en el suelo (ARPG) | los iconos de 24 px de `include/inv_item_art.h` | `tools/bake_inv_floor_art.py` (contraste, halo y sombra proyectada) | `include/inv_item_floor_art.h` | git |
| Rayos de luz | pintados a mano, `assets/sprites/godrays/` | `source/godrays_gfx.c` (notas en `tools/godrays/README.md`) | `source/godrays_gfx.c` | git |
| Cartas de mejora | escenas reales de la ROM (`cathedral-sandbox`) | `tools/levelup_cards/capture_cards.py` (píxeles comprimidos con `tools/lz10.py`) | `nitrofiles/levelup/*.bin` (LZ10) | derivado (capturas intermedias en `assets/sprites/levelup/`, ignoradas) |
| Clips de la intro | partida real en DeSmuME (`roguelike`: 6 del roguelike; `arpg`: `pelear`, `lapiz`, `campamento` de la ROM ARPG) | `tools/gen_intro_clips.py` (distinto en cada rama) | `nitrofiles/intro/*.bin` | derivado |
| Remates (ejecuciones) | clips Mixamo del inbox (patada y muerte) + modelos de los personajes | `tools/characters/ds_remate_ojo.py` (escena + GLB horneados) → `tools/lab/fast/export_scene_fast.cjs` (lab rápido) → `tools/generate_remate_sprites.py` | `nitrofiles/remate/<tipo>_d<dir>.bin` + `source/remate_sprites.c` | derivado (los FBX del inbox son dato de pose; los GLB del lab no se versionan) |
| Efectos de sonido | ElevenLabs → `assets/sfx/raw/` | recorte a mano → `assets/sfx/baked/` → `tools/bake_sfx.py` | arrays en C (`source/sfx.c`) | git |
| SFX del Glifo | `SND_GLIFO_CRACK` = `assets/sfx/baked/glifo_grieta.wav` y `SND_GLIFO_DETONATE` = `glifo_detonacion.wav` (ElevenLabs; fuentes en `assets/sfx/raw/*.mp3`) | recorte a mano → `tools/bake_sfx.py` | `source/sfx.c` | git |
| SFX de remates y mezcla (ARPG) | ElevenLabs: `remate_cera`, `remate_tiron`, `remate_caida`, `remate_viga`, `remate_forcejeo`, `remate_ojo`, `remate_mano`, `remate_derretir` (uno por ejecución, tabla en `source/remate.c`); sustituidos `pickup_orb`, `monaguillo_emerge`, `cireneo_wall`. Baja: `remate_exec`. Candidatos descartados en `assets/sfx/raw/cand/` (no versionado) | ídem | `source/sfx.c`, `source/remate.c` | git (fuentes mp3 en `raw/`) |
| SFX del diálogo (pip) | `assets/sfx/baked/dialog_pip.wav`: campanita de misa amortiguada, solo tono grave ~280 Hz (sin parciales agudos, nada por encima de ~550 Hz), ataque rápido, caída exponencial y eco corto, ~170 ms, 16.384 Hz mono 16 bits, sintetizada con Python (sin ElevenLabs); `SND_DIALOG_PIP`, un pip cada tres letras sin contar espacios | script de una vez (`wave` + síntesis aditiva) | `source/dialog.c`, `source/sfx.c` | git |
| Póster del mapa del ARPG | nada propio: se lee de `source/` (salas, grupos de enemigos, jefe, verja, sprites) y `nitrofiles/chars/*.bin` | `python tools/poster/rebuild_poster_arpg.py` (genera v1 = ROM tal cual, v2 = ambientes por sala y v3 = seis ambientes con `props_ambiente.py`; `--ref` recompila `arpg-todo` y recaptura la referencia de Select; ver `TECHNICAL.md` §5.6) | no va en la ROM | git en `walkthroughs/poster-mapa/` (PNG, HTML y `assets/select_ref_arpg.png`) |
| Música | `assets/music/*.wav` | conversión a `nitrofiles/bgm.raw` | `nitrofiles/bgm.raw` | git |
| Icono de la ROM | `assets/icon.png` | toolchain | banner de la ROM | git |
| Vídeos de redes | skill `codice-lore-video` | `render_guiones.py` | no van en la ROM | LFS (`assets/videos/*.mp4`) |
| Kit del tema visual de los vídeos (piedra roja, marco dorado, atlas de glifos) | `include/inv_art.h` de `arpg` | `tools/video_theme/build_kit.py` → `tools/video_theme/kit/` | no va en la ROM | git normal |
| Sonidos y citas grabadas de los vídeos | ElevenLabs (efectos y tomas elegidas por el usuario) | a mano; ver la skill | no van en la ROM | git normal (`assets/videos/sfx/`, `assets/videos/voces/`) |

## 2. Personajes: de qué sale cada sprite

Esta tabla es la única fuente de verdad de qué modelo y qué animación producen cada sprite del juego. Las rutas de modelos son relativas a `assets/models/characters/`, las de animaciones a `assets/models/animations/` y los scripts están en `tools/characters/`. La celda es el tamaño en píxeles del recuadro (`resolution`). Los parámetros de render están en `assets/sprites/characters/characters.json`.

| Sprite del juego | Entrada de `characters.json` (celda) | Modelo (UUID Tripo) | Animación | Script |
| :--- | :--- | :--- | :--- | :--- |
| `CHAR_HERO`: moverse (la carrera, fotogramas 1..7; el 0 es la pose de pie del andar antiguo, `walk.fbx` primer fotograma, que se muestra parado) | `corazon` (40; escala fijada con `fitExtent`/`normScale` de `characters.json`, las del andar anterior) | `corazon/source/corazon.fbx` (`f25681c0`) | `corazon/run.fbx` (Mixamo «Running (1)», LFS; 20 fotogramas, cierra en el 20 = 1; un ciclo remuestreado a 7 poses, avance de raíz anulado) y `corazon/walk.fbx` (pose de pie) | `build_corazon.py` (`run`); con luz de sala, `tools/arpg_light_hero_walk.py` (ranuras `g_player_*` de cada `arpg_luz/<luz>.bin`); en el campamento, `tools/camp/bake_camp_hero.py` (`nitrofiles/camp/hero_a*.bin`) |
| `CHAR_HERO`: cargar y disparar | `corazon_disparo` (48) | el mismo | `corazon/disparo.fbx` | `build_corazon.py` |
| `CHAR_HERO_CROUCH_WALK`: andar agachado y, en un fotograma fijo (4), agachado quieto | `corazon_agachado_andar` (40) | el mismo | `corazon/agachado_andar.fbx` (Mixamo «Crouched Walking», avance de raíz anulado y retoque procedural A2 en `build_corazon.py`: pelvis 15 u más baja, torso inclinado, 20,8 px de alto frente a 32,3 de pie) | `build_corazon.py` |
| `CHAR_HERO_CARGADO_ANDAR`: andar del héroe cargando el Rayo con Vía Crucis (piernas y cadera del andar; columna, cuello, cabeza y brazos fijos en la pose de «cargado del todo» = fotograma 0 del disparo). Fuera del programa: `nitrofiles/chars/hero_cargado_andar.bin` (grupo `CG_HERO_CARGADO`, se carga al final de la pantalla de carga solo con Vía Crucis engarzada; ~141 KB) y, con luz de sala, en cada `arpg_luz/<luz>.bin` (entrada CHR1 + 5 ranuras; `tools/arpg_light_hero_clip.py`) | `corazon_cargado_andar` (48) | el mismo | `corazon/{walk,disparo}.fbx` mezclados en `build_corazon.py` (`cargado_andar`, huesos en mundo) | `build_corazon.py` |
| `CHAR_CHARGER`: andar | `cireneo` (60) | `cireneo/source/…cd715dbe` + cruz `source/cruz/…ed8f6d13` | `walk/walk_normal.fbx` y `cireneo/v1_clips.fbx` | `build_cireneo_v2.py` |
| `CHAR_CHARGER`: carga | `cireneo_charge` (60) | el mismo | `cireneo/v1_clips.fbx` | `build_cireneo_v2.py` |
| `CHAR_CHARGER`: telegrafía | `cireneo_telegraph` (60) | el mismo | pose generada en el script | `build_cireneo_v2.py` |
| `CHAR_OJO`: andar | `ojo` (56) | cuerpo `ojo/source/…ed4d249d`, cabeza `ojo/source/cabeza/…5f17753f` | `walk/walk_normal.fbx` | `build_ojo.py` |
| `CHAR_OJO`: mirar y sentenciar | `ojo_look`, `ojo_sentence` (56) | el mismo | poses generadas en el script | `build_ojo.py` |
| `CHAR_EXVOTO`: andar | `exvoto` (40) | `exvoto/source/…45adc30a` | `walk/walk_normal.fbx` | `build_exvoto.py` |
| `CHAR_EXVOTO_PRAY_STAND` | `exvoto_pray_stand` (40) | el mismo | `pray/pray_standing.fbx` | `build_exvoto.py` |
| `CHAR_EXVOTO_PRAY_KNEEL` | `exvoto_pray_kneel` (40) | el mismo | `pray/pray_kneeling.fbx` | `build_exvoto.py` |
| `CHAR_EXVOTO_STAND_UP` | `exvoto_stand_up` (40) | el mismo | `pray/pray_kneel_to_stand.fbx` | `build_exvoto.py` |
| Tiers de Exvoto (rama ARPG): `exvoto_bebe`, `exvoto_parroco`, `exvoto_monja` y sus `_pray_stand`, `_pray_kneel`, `_stand_up` (40; `exvoto_parroco_stand_up` 48) | ídem | `exvoto_bebe/source/…79cc0a74`, `exvoto_parroco/source/…6fbad9bb`, `exvoto_monja/source/…269f9186` | las del Exvoto | `build_exvoto_tier.py` (brazos por dirección + giro de palma; la cabeza del Párroco sale girada, pendiente). `exvoto_parroco` es el *Párroco*, de escalón 3 (`DESIGN.md` §5). **`exvoto_monja` (modelo 269f9186) y sus clips: retirados**, la ROM ya no los usa; los sustituye la fila de la Súper Monja  **Andar del Bebé en la ROM (2026-11-27): `exvoto_bebe` se renderiza desde `exvoto_bebe_crawl.fbx` (gateo, 8 fotogramas), no desde `_walk`;** se fijó la escala del andar anterior (`fitExtent` 2.0894995175539717, `normScale` 0.019551313397205554: `rebuild_all.py` la mediría distinta con el gateo, así que re-hornearlo con esos dos argumentos o el Bebé crece un 22 %), y se re-empaquetaron las 12 luces (`arpg_light_pack.py <luz> --render`).|
| Súper Monja (rama ARPG): `exvoto_super_monja` (andar), `_pray_stand`, `_pray_kneel`, `_stand_up` (slots `CHAR_SMONJA_WALK`..`STAND_UP`, 56; 8 fotogramas por dirección, 22 ticks cada uno). Reza de pie (`CHAR_SMONJA_PRAY_STAND`) y, herida o con el héroe encima, pelea con el fotograma 0 del andar; arrodillada y levantarse están hechos pero el código no los usa todavía | `nitrofiles/chars/` (grupo `CG_SMONJA`, se carga por sala: `TECHNICAL.md` §3.3.1) | `assets/models/characters/exvoto_super_monja/source/` (Tripo 9713149f, original a LFS) | `exvoto_super_monja_{walk,pray_stand,pray_kneel,stand_up}.fbx` (derivados) | `tools/characters/build_exvoto_super_monja.py` + `bake_exvoto_super_monja.py` (entorno `SM_HEAD_ROLL=25 SM_STOOP=13 SM_RES=56 SM_FIXED_NORM=1.8464e-4`; no pasan por el lab) y `generate_player_sprites_c.py`. Paquetes de sprites en `assets/sprites/characters/exvoto_super_monja*/` |
| Carrera del Párroco (rama ARPG): `exvoto_parroco_run` (slot `CHAR_EXVOTO_PARROCO_RUN`, 48; 8 fotogramas por dirección, 10 ticks cada uno) | `nitrofiles/chars/` (grupo `CG_PARROCO`, se carga por sala: `TECHNICAL.md` §3.3.1) | `exvoto_parroco/source/…6fbad9bb` + Mixamo *Running* (`assets/models/animations/walk/running.fbx`, LFS) | `exvoto_parroco_run.fbx` (derivado) | `build_exvoto_tier.py … exvoto_parroco --run-only`, lab rápido (`rebuild_all.py`) y `generate_player_sprites_c.py`. El Párroco corre con su modelo; levantarse y rezar siguen con los slots del Exvoto. Cabeza pequeña y encorvada, a confirmar en la DS |
| Demo de 50 pantallas (`roguelike`, `DEMO_ROGUE`): reutiliza `exvoto_bebe`, `exvoto_parroco_run`, `exvoto_super_monja*`, los remates `exvoto_bebe_d*`, `parroco_d*`, `smonja_d*` (`nitrofiles/remate/`), `campanero.bin` y los WAV del Campanero y de los remates | `nitrofiles/chars/`, `nitrofiles/remate/` | los de las filas del ARPG | los de las filas del ARPG | los de las filas del ARPG; cargados por pantalla con `demo_art_prepare_stage` |
| Don Tomás, miniboss de la Capilla del párroco (rama ARPG): `exvoto_parroco_guardia` (andar con los antebrazos cruzados delante de la cara, 48, 8 fotogramas, 12 ticks), `exvoto_parroco_mazazo` (56, 8 poses: 0-3 aviso con los dos brazos en alto, 4-5 golpe, 6-7 abierto y jadeando) `exvoto_parroco_pray_kneel` (48; de rodillas con su propio modelo, antes la pose de la Monja de cera) y `exvoto_parroco_stand_up` (48, 8 fotogramas, 9 ticks; se levanta tras la lucidez, mismo `--fitExtent` que la de rodillas) (slots `CHAR_PARROCO_GUARDIA`, `CHAR_PARROCO_MAZAZO`, `CHAR_PARROCO_KNEEL`, `CHAR_PARROCO_STAND_UP`) | `nitrofiles/chars/` (grupo `CG_TOMAS`, solo se carga en la Capilla del párroco: `TECHNICAL.md` §3.3.1) | `exvoto_parroco/source/…6fbad9bb` + Mixamo *Standing Melee Attack Downward* (`assets/models/animations/campanero/melee_downward.fbx`, solo el cuerpo: ese clip alza un solo brazo) | `exvoto_parroco_{guardia,mazazo,pray_kneel,stand_up}.fbx` (derivados) | `build_exvoto_tier.py … exvoto_parroco --tomas-only` (Blender; los brazos de la guardia y del mazazo se fijan por direcciones de mundo, `GUARD_ARMS` / `MAZAZO_POSES`), lab rápido (`export_character_fast.cjs` con `--fitExtent 2.4138 --normScale 0.01915`, el mazazo con `--resolution 56 --fitExtent 2.8161` para no recortar los brazos en alto) y `generate_player_sprites_c.py`. **No están en los 12 paquetes de luz** (`tools/room_light_slots.py` `NO_PACK`): se ven con el arte de día, algo más pálidos que el resto de la Capilla; re-iluminarlos exige regenerar los paquetes |
| Héroe, combo de puñetazos (rama ARPG): `corazon_punch_a`, `corazon_punch_b`, `corazon_gancho` (48) | ídem | `corazon/source/corazon.fbx` | `corazon/{punch_a,punch_b,gancho}.fbx` (Mixamo «Punching», «Punching (1)», «Hook Punch»; recorte `TRIM` en `build_corazon.py`) | `build_corazon.py`; a NitroFS con `tools/generate_punch_sprites.py` |
| Héroe, gesto de Levantar (rama ARPG): `corazon_levantar` (48, 8 direcciones, 28 fotos × 3 ticks, formato LVNT) | `nitrofiles/punch/levantar_d0..7.bin` | `corazon/source/corazon.fbx` | `animations/levantar/levantar_gesto.fbx` (Mixamo «Standing 1H Magic Attack 03», original en LFS; llegó por `assets/inbox/`) | `build_corazon.py` (clip `levantar`); a NitroFS con `tools/generate_punch_sprites.py` (`build_levantar`) |
| Héroe, rezo del Glifo (rama ARPG): `corazon_pray` (48, 8 direcciones) | ídem | `corazon/source/corazon.fbx` | `animations/pray/pray_standing.fbx` (Mixamo «pray standing», `assets/models/animations/pray/pray_standing.fbx` del repo principal; gesto de manos que se juntan) | `build_corazon.py` (clip `pray`); a NitroFS (`nitrofiles/punch/pray_d0..d7.bin`) con `tools/generate_punch_sprites.py` |
| `CHAR_ABANDERADO`: andar | `abanderado` (60) | cuerpo `abanderado/source/…6e3a96b5`, estandarte `source/estandarte/…989b9291` | `walk/sad_walk.fbx` | `build_abanderado.py` |
| `CHAR_ABANDERADO`: señalar | `abanderado_point` (60) | el mismo | pose generada en el script | `build_abanderado.py` |
| Vídeo de lore 07 (Lope): `abanderado_derrota` (sprite 320, `assets/sprites/bestiary/abanderado_derrota/`) | el mismo cuerpo y estandarte | `animations/derrota/plant_a_plant.fbx` (Mixamo «Plant A Plant», espejado; golpes procedurales) | `build_abanderado_derrota.py` |
| Vídeo de lore 04 (Liebre): `cireneo_sincruz_triste` y `cireneo_sincruz_run` (160, `assets/sprites/bestiary/`) | Cireneo sin cruz (`cireneo/source/…cd715dbe`) | `idle/sad_idle.fbx` y `walk/fast_run.fbx` (Mixamo tal cual) | `build_cireneo_clips.py` |
| Vídeo de lore 11 (Campanero): `campanero_idle`, `campanero_walk`, `campanero_toque`, `campanero_tanido` (320, `assets/sprites/bestiary/`) y `campana_lengua` (la campana con su badajo, plano de objeto) | Campanero y campana de `assets/models/characters/campanero/source/` | `tools/props/build_campana_lengua.py` (campana); animaciones por el lab rápido | solo vídeo | git normal |
| Vídeos de lore (Los Bebés): `exvoto_bebe_walk`, `exvoto_bebe_rezar` y `exvoto_bebe_gatear` (160, 8/16/32 fotogramas, `assets/sprites/bestiary/`) | Bebé de cera, tamaño relativo del juego (0,56 del Exvoto) | `exvoto_bebe/source/…79cc0a74` y `animations/crawl/crawling.fbx` (Mixamo «Crawling») | las del Exvoto | `build_exvoto_tier.py … exvoto_bebe` (con `--crawl-only` para el gateo: baja el pecho para apoyar las manos y alza la cabeza) y `build_exvoto_bebe_video.py`. No van a la ROM |
| Voz y SFX del vídeo 11 | `assets/videos/voces/simon_cita.mp3` (cita de Simón, toma elegida `simon_muestra3.mp3`) y `assets/videos/sfx/campana_tanido.wav` (tomas en `assets/sfx/raw/campana_tanido_{1,2}.wav`, no versionadas) | ElevenLabs, recorte a mano | no van en la ROM | git normal |
| `CHAR_MONAGUILLO` | `monaguillo` (40) | `monaguillo/source/…9a55a12b` | `monaguillo/walk_pray.fbx` (andar rezando, extraído del esqueleto retirado) | `build_monaguillo.py` |
| Retratos del bestiario (rezo) | no aplica (160 px) | Corazón y Exvoto | `pray/*` | `build_corazon_pray.py`, `build_exvoto_pray.py` |
| `CHAR_CAMPANERO`: idle, andar (fase III), toque, tañido, muerte | `campanero`, `campanero_walk`, `campanero_toque`, `campanero_tanido`, `campanero_death` (60, mismo `scaleRef`; un solo `campanero.bin` de 1,1 MB en NitroFS, sombras 1 bpp: `nitrofiles/campanero/`, entero en el depósito de sala si cabe o leído por ciclos: `TECHNICAL.md` §3.3.1) | cuerpo `campanero/source/…0865ecc9`, campana `campanero/source/campana/…af5a0caa` (colgada de la mano derecha por un hueso auxiliar, boca abajo, ~47 cm) | `animations/campanero/{sad_idle,injured_walk,melee_downward,falling_back_death}.fbx` (Mixamo; el tañido es procedural) | `tools/characters/build_campanero.py` (FBX), `tools/generate_campanero_bin.py` (bin + `include/campanero_sprite_dims.h`), `tools/characters/campanero_sheet.py` (hoja de contacto) |

**Rigs de los originales:** todos los cuerpos van con rig de Mixamo (Tripo → Mixamo). Sin rig, como piezas sueltas: estandarte del Abanderado, campana del Campanero y cabeza del Ojo. El Monaguillo es una variante del Exvoto (monje zombi) que invoca el Abanderado. Los zips de Tripo están en `assets/inbox/processed/` del repo principal. Los FBX conservan el nombre de Tripo porque las texturas `.fbm` se buscan por él.

**Plantillas de render:** `assets/sprites/characters/skeleton/settings.json` no es un personaje del juego: lo usan como plantilla (`template`) varias entradas de `characters.json`; no se borra.

**Convención:**
- En `characters/<personaje>/source/` va solo el modelo con esqueleto, con los accesorios en subcarpetas.
- En `animations/<grupo>/<clip>.fbx` va solo esqueleto y movimiento, sin malla; de Mixamo se descarga «sin piel».
- El script `build_<personaje>.py` los junta y exporta un FBX animado por clip, `characters/<personaje>/<entrada>.fbx`. Son derivados: no se versionan.

**Escala fija por personaje (2026-11-17):**
- Cada personaje se renderiza a la escala de su animación de referencia, la de andar. El resto de sus animaciones llevan `"scaleRef": "<referencia>"` en `characters.json` y heredan dos cosas de ella:
  - El reescalado del modelo (`normScale`). El render normaliza cada FBX según la postura con que empieza la animación; sin heredarlo, una animación que empieza de rodillas sale más grande.
  - Los píxeles por metro de la cámara (`fitExtent` y `fitZoom`).
- Así el personaje mide lo mismo en todas sus animaciones y las alturas en píxeles siguen a las del modelo 3D. No se compensa nada con `fitZoom` por animación.
- El tamaño del personaje en pantalla se ajusta solo con el `fitZoom` de la referencia.
- Si una pose no cabe en la celda, el render avisa con `CROPPED`. La salida es dar a esa animación una celda mayor (`resolution`), que mantiene la escala. Así está `corazon_disparo`, a 48 px. No se encoge el personaje. El motor toma el tamaño de cada celda de su `settings.json`; el disparo del héroe tiene además su propia fila de pies (`HERO_SHOT_SPRITE_W/H` y `g_player_shot_ground_anchors` en `player_sprite.h`). Por encima de 60 px se recortaría la sombra, que en el motor mide 80×80.

### Cómo regenerar los sprites de personajes

1. **FBX animados** (solo si cambia un modelo o una animación, o faltan):
   ```
   "C:/Program Files/Blender Foundation/Blender 5.2/blender.exe" -b -P tools/characters/build_<personaje>.py -- <raíz del repo>
   ```
2. **Sprites y código C:** `python tools/rebuild_all.py --only characters,bake --char <entradas>`. Si la referencia no entra en la lista, se lee su escala de su `settings.json`. Sin `--char` se renderizan todos.
3. **ROM:** `python tools/rebuild_all.py --only rom`, o `build-project.ps1`.

Todo de una vez: `python tools/rebuild_all.py`. Pasos y opciones: `TECHNICAL.md` §3.

## 3. Props de la catedral (originales 3D)

Ajustes de render por pieza: `tools/props/props.json`. Cada original está extraído en `assets/models/environment/cathedral/props/<objeto>_<uuid>/` (~30 MB cada uno).

| Carpeta | Pieza del juego | Nota |
| :--- | :--- | :--- |
| `relicario_7db9333c` | `relicario` | |
| `estatua_caballero_c83faa86` | `santo` | |
| `vela_derretida_cb025b38` | `vela` | |
| `sacos_barrera_fa59a3ab` | `sacos` | |
| `columna_antigua_7b241e8d` | `columna_entera` | `columna` (base rota) salió de otro modelo Tripo del 8-nov cuyo original se perdió; queda su render. |
| `banco_gotico_c2b65edd` | `banco_entero` | Original válido. `banco_volcado` sale de `banco_entero.fbx` (pitch -50, yaw 135, `props.json`); `banco_roto`: original perdido, queda el render (si hace falta, se regenera en Tripo con `assets/environment/cathedral/prompts.md`). |
| `arco_gotico_f450c095` | muro izquierdo (`gothic_arch`, 5 módulos) | |
| `lapida_tumba_abc4677e` (cruz), `lapida_medieval_ceaaedd5` (caballero) | cuatro estampas de lápida | Los `.glb` v2 se regeneran con `tomb_glb.py` + `lapida_ao.py`. |
| `puerta_f4a93d19`, `cofre_cerrado_efcc7983`, `cofre_abierto_dcd534cc`, `altar_cfd253e4` | `puerta`, `cofre_cerrado`, `cofre_abierto`, `altar` (rama ARPG, horneados en el kit) | Prototipo ARPG, 2026-11-20. |
| `candelabro_pie_02d6ee0e`, `huesos_monton_0612cdde`, `catre_0a064bef`, `calaveras_pila_10ec024b`, `sarcofago_1d8d5cf1`, `capullo_28e00986`, `exvoto_6994bd3e`, `biombo_7cd78467`, `osario_estante_814fa953`, `palangana_8434b898`, `brasero_c2e7d332`, `cepo_c6ca8709`, `lapida_pie_d7bf8479`, `reclinatorio_fa9d1256` | props temáticos de sala (Osario, Enfermería, Capillas, Cripta, Galerías); piezas del mismo nombre sin el uuid | `STRIP_PIECE_*` 20-33 reservados en el kit (`PIECE_IDS`); se hornean solo cuando una planta de `acto1_v2.json` los coloca (2026-11-24, DESIGN §11). Imágenes de origen (Gemini) en `assets/inbox/props_tematicos/` (no versionadas). |
| `camp_mesa_49adda99`, `camp_jergon_8cc28e31`, `camp_atril_b2e93f3e`, `camp_hoguera_701a10ac` | props del campamento (rama ARPG) | No van al kit: `tools/camp/generate_camp_gfx.py` los dibuja por software (`source/camp_props_gfx.c`), con la paleta de props y su sombra. |
| Kit de muros del campamento (`assets/environment/camp/muros_src/`: `panel_liso`, `panel_porton`, `contrafuerte`) | imágenes generadas por el usuario (2026-11-21), prompts en `assets/environment/camp/prompts_muros.md` | `python tools/camp/marco_build.py` → `nitrofiles/camp/marco_{norte,izq,der}.bin` | sprites RGB15 en NitroFS; el modo por defecto usa los muros de la catedral (`assets/environment/cathedral/muros/`), el kit solo alimenta las variantes antiguas |
| Héroe con luz de hoguera, fuego, suelo y props nocturnos del campamento | lab rápido (`--light camp-fire`), lab de props, scripts propios | `tools/camp/bake_camp_hero.py`, `fuego_frames.py`, `bake_camp_arena.py`, `tools/props/props_camp_night.py` + `generate_camp_gfx.py` | `nitrofiles/camp/{hero_a0..7,hoguera_fuego,floor_tiles,*}.bin` |

## 4. Suelo de la catedral

El suelo del juego (`assets/environment/cathedral/floor/rombos_tripo/`) sale de `python tools/floor/rombos_tripo.py` con **las cinco losas** de `floor_tiles/`: `losa_a` (lisa), `losa_grieta`, `losa_rota`, `losa_cera` y `losa_sangre`. Zips de origen: `d9f88a50`, `ea230fcd`, `3f00608c`, `799f9815`, `d2e57143`. Las lápidas se encastran en ese suelo con el mismo damero.

## 5. Descartado, archivado y borrado

**Descartado** (2026-11-16, solo se guardan finales y usadas; quedan en el historial de git o en su zip): Ojo cuerpo `d54eb2c5`, cabeza `140d65e3`, `source_capucha` y `source_delgado`; Campanero sin barba; Cireneo encapuchado `b85b520c`; Cireneo v1 (`cireneo/source/`, zips `172f5fef` y `aa6eb455`; sus clips viven en `animations/cireneo/v1_clips.fbx`, verificados con diferencias < 3e-5); esqueleto zombi `9b09f817`; encapuchado blanco `f8f4ac05`; columna B `6c5015e8`; banco B `fcc73c36`. **Descartado** (2026-11-17): Mixamo «Male Crouch Pose» como pose de agachado quieto (brazos abiertos en cruz en el clip original; el quieto usa ahora un fotograma fijo del andar agachado), `animations/corazon/agachado.fbx`. **Descartado** (2026-11-18): variantes del andar agachado `a1` (torso del clip) y `a3` (más inclinado), la ronda anterior `a` y el andar sin retocar (85 % de la altura de pie, no se leía agachado); se eligió A2.

**Borrado del legado** (2026-11-17, decisión del usuario): necrón, marine espacial, cargador antiguo (también sus sprites renderizados en `assets/sprites/characters/{marine,necron,charger}`, borrados 2026-11-19), esqueleto sin textura, animaciones y armas del lab (`assets/models/archive/legacy/`), el blockout del shooter isométrico, el par de ventanas ojivales (`lancet_pair`) y el monstruo (solo local). La geometría de arenas (`assets/models/environment/arenas/`) deja de versionarse: la regeneran `make_arena_glb.py` y `export_arenas.py`. Todo lo que estaba en git sigue en el historial hasta su reescritura (pendiente); el monstruo se pierde.

**Borrado sin copia en git** (2026-11-17, decisión del usuario): maquetas A/B/C de las cartas de mejora y su `bake_cards.py`, y los corazones girando de `hud/pickup/`. Ninguno lo usaba el juego. También los restos del legado que quedaban en el disco de la carpeta principal; esos siguen en el historial.

**Borrado** (2026-11-16): `environment/dreadhollow/GLB` y `Previews` (306 MB; pack «Dreadhollow — The Cursed Kingdom» de Kareel Games, se vuelve a bajar del proveedor; en la carpeta quedan `README.md`, `ASSET_INDEX.txt`, `LICENSE.txt` y `Textures/`); `animations/rifle/aim.fbx`, `walk/walk_renqueante.fbx`, `weapons/sword/sword.glb` (sin referencias); `environment/scifi_dungeon` (68 MB, pipeline legado; los scripts `bake_scifi_dungeon.py` y afines ya no se pueden ejecutar). Todo sigue en el historial de git salvo dreadhollow.

## 6. Reliquias y Tomos (ARPG)

Modelos 3D descargados de Tripo y adoptados para el inventario ARPG (2026-11-22). Sus fuentes viven en `assets/models/items/<item>/` (LFS) y se hornean en sprites de 24×24 RGB15 con legibilidad C2 para la ROM (`include/inv_item_art.h`).

| Pieza | UUID de Tripo | Escuela / Uso | Render 24×24 | Estado |
| :--- | :--- | :--- | :--- | :--- |
| `relic_lanza` | `0d52d8fc-15de-4d38-96f4-428d929ce548` | Rayo (Reliquia base / Punta de lanza) | `s_relic_lanza_24` | Integrado en ROM |
| `relic_nudillera` | `bbb28601-f245-42a7-93b7-c5cc8f5208a7` | Ejecución (Reliquia base / Nudillera) | `s_relic_nudillera_24` | Integrado en ROM |
| `relic_calavera` | `c1f10f3e-f623-4806-9d9f-e33bd68769f8` | Levantar (Reliquia base / Cráneo votivo) | `s_relic_calavera_24` | Integrado en ROM |
| `relic_hostia` | — (geometría por script: `tools/make_relic_hostia.py`; dibujo de referencia `assets/inbox/hostia_24px_8x_ref1.png`) | Glifo (Hostia consagrada con el anillo y el crismón hendidos) | `s_relic_hostia_24` | Integrado en ROM |
| `tome_glifo` | `d5266d16-afb4-4b41-b70f-4489e4284835` | Glifo (Tomo verde) | `s_tome_glifo_24` | Integrado en ROM |
| `tome_levantar` | `6d103588-8b90-49d8-a6a3-c08fe9093cd3` | Levantar (Tomo negro) | `s_tome_levantar_24` | Integrado en ROM |
| `tome_rayo` | `3c8af05f-e6d7-48a1-bb2f-018926b464f0` | Rayo (Tomo amarillo con cruz) | `s_tome_rayo_24` | Horneado; sin uso inicial (el héroe empieza con Rayo) |

## 7. Sin registrar

En Descargas, fuera del repo: `tripo_convert_8c5b4a72` (esqueleto soldado) y `tripo_convert_f65595e4` (esqueleto con máscara antigás), del 2026-11-07. Probables conceptos del esqueleto anterior; decidir si se borran.

## 8. Anomalías abiertas

- **`.h` del bestiario versionados:** `assets/sprites/bestiary/*/nds_shadow_anchor.h` ocupan ~270 MB en git y son derivados (`TECHNICAL.md` §4.4).
- **Sin versionar, solo en la carpeta principal:** vídeos `assets/videos/lore01_{05,06,09,10}*.mp4` (el 04 final ya está en LFS), `lore01_02_…_sinvoz.mp4` y avatares `avatar_{corazon,ojo}.png`. Si son finales, se adoptan en LFS.
- **Modelos de prueba del usuario** (`archive/legacy/custom/` en la carpeta principal: mago, esqueleto muriendo y dos personajes): sin decidir; no se versionan.
- **Originales perdidos:** `columna` (base rota), `banco_roto` (ver §3).
