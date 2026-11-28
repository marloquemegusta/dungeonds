# AGENTS.md

Reglas vigentes del proyecto dungeonds (juego para Nintendo DS). Solo reglas; el porqué de cada una está en el historial de git y en `DESIGN-ARCHIVE.md`.

**Tope: 2.000 palabras.** Para añadir una regla, quita o funde otra. Un dato vive en un solo sitio: desde aquí se enlaza, no se copia. Lo que un script puede hacer cumplir va en el script, no aquí.

## 1. Hablar con el usuario

- Castellano. Conclusiones escuetas, sin listas largas. Sin estimaciones de horas de desarrollo (sí duraciones de juego).
- El usuario es ingeniero y arquitecto del juego, no programador de DS/C: explica en producto y *tradeoffs* (impacto en juego, riesgo, esfuerzo), sin jerga (git, BlocksDS, registros, funciones C).
- Una sola pregunta por turno, con recomendación clara. Lo que puedas decidir tú, decídelo y explícalo después.
- Elecciones A/B/C: escena montada solo con lo necesario (`tools/abc_scenes.py`), GIF de la ROM real en columnas a 4x NEAREST y ≥15 fps (`tools/abc_gif.py`), una frase por opción, sin ruido de depuración. Cada variante la construye su propio implementador, en paralelo. GIF de animación: aprobar primero 1 unidad antes de multitudes y enseñar el ciclo completo pedido. Se publica como Artifact (lo revisa en el móvil). Lo elegido se apunta en el DESIGN que toque.
- Al terminar una entrega, enlace directo a su walkthrough y ábrelo en el panel.
- Planes incrementales: propón solo el siguiente paso corto.
- Título de la sesión: 3-7 palabras en cuanto se sepa la tarea. Al cerrar, anteponer `CERRADO ` (mergeado y, si toca el juego, visto en la ROM completa; solo en mini ROM = `PENDIENTE`), `PENDIENTE ` (falta algo, dilo en el título) o `ABANDONADO `.

## 2. Ciclo de una entrega

1. **Diseño antes que código.** Ningún comportamiento visual o de juego nuevo sin decisión escrita en el DESIGN correspondiente. Si falta, propón opciones y para; nada de «provisional» en código.
2. **Brief.** Antes, un `lector` localiza lo necesario una sola vez. Formato fijo: **Archivos** (ruta:línea y símbolo) · **Escenario plantilla** (ruta y coordenadas válidas) · **Comandos** · **No tocar** · **Criterios de aceptación** (lo que hará el usuario, en pasos observables: «arranca en X; pego a Y; se ve Z») · **Entrega** (evidencia, informe y «Faltaba en el brief:»).
3. **Implementa** un `implementador` en su worktree. Compila sin warnings nuevos.
4. **Verifica el coordinador en persona.** Un `verificador` puede ejecutar los escenarios y sacar capturas, pero el veredicto es del coordinador: mira las capturas o GIF de la ROM real, en la variante exacta que arrancará el usuario y desde el encendido, recorriendo cada criterio (no solo el arranque) antes de decir «hecho», proponer subir o cerrar. Quien implementa no se pone nota. Lo visual se compara con una referencia: escala junto al héroe, sombra, oclusión, orientación, versión correcta del modelo. Hasta 3 vueltas; si no, se dice al usuario. Un fallo que el usuario encuentre en la DS y que un criterio habría cubierto se apunta en «Faltaba en el brief».
5. **Mini ROM para probar.** Mientras se prueba una mecánica, demo, asset o efecto nuevo, a la DS va una mini ROM con lo mínimo para probar eso (`python tools/minirom.py minirom/<nombre>.json`, `TECHNICAL.md` §3.6c; o `build-partial-rom.ps1`, skill `references/partial-rom.md`), arrancando directamente en la situación a probar. El juego completo se sube al integrar y antes de cerrar.
6. **Subida a la DS** solo con confirmación del usuario para esa subida: primero `upload-rom.ps1 -ProjectPath <worktree> [-RomPath <mini ROM>] -DryRun`, después lo mismo con `-ConfirmUpload`. El script prueba antes el arranque de esa ROM y no sube si falla (mecánica y `-BootScenario`: skill, «DS upload»); el nombre remoto es siempre `dungeonds.nds`, también para mini ROMs. No pasar `-RemoteName` ni `-SkipBootCheck` salvo que el usuario lo pida. Tras subir, di rama, commit, tamaño y el `buildTag` del informe (en el juego completo se ve en la esquina del título). Si el FTP no responde, pide que abra `ftpd.nds`; no reintentes a ciegas.
7. **Rendimiento en la DS, no en el emulador.** Todo cambio que toque render, oclusión, actores o bucles por frame se mide en la consola antes de mergear: variante `perf` (`PERF_PROFILE=1`, partida manual; no el `DS_REPLAY` de la skill) en la catedral normal → subir → el usuario juega → `fetch-device-log.ps1 -RemoteFile /dungeonds_perf.log`. Presupuesto: 560190 ticks de `cpuGetTiming()` por frame. DeSmuME solo sirve para comparar A/B. Si baja de 60 FPS, la tarea queda bloqueada hasta optimizar.
8. **Cierre** (agente `cierre`) cuando el usuario apruebe: merge a su rama base, documentos afectados al día (§4), walkthrough, rescate de assets y borrado del worktree. `cierre` ejecuta la pasada de cierre (abajo).

**Qué se ejecuta y cuándo.** Al iterar: compilar y prueba de aceptación; nada de `pytest` ni escenarios en bucle ni como «línea base». Al cerrar, una sola pasada: escenarios de la feature (`run-scenarios.ps1 -Tag/-Filter`); `run-host-tests.ps1 -Filter <tests afectados>` solo si el cambio toca lo que vigilan los `hostTests` de `project.json` (los fallos conocidos de `STATUS.md` no bloquean); batería completa solo en hitos de versión o si el usuario la pide (esto sustituye al nivel L3 de la skill). En `STATUS` basta «tests y escenarios PASS».

## 3. Agentes y sesiones

- **El coordinador (Opus) piensa y habla:** entiende la petición, decide, escribe briefs, mira la evidencia y el diff final. Delega el resto. Si va a encadenar más de 5 llamadas sin nada que decidir, delega.
- **Subagentes a medida** (`~/.claude/agents/`); todo plan indica el modelo de cada uno: `lector` (Haiku para localizar o resumir; Sonnet si hay que analizar código), `implementador` (Sonnet, esfuerzo `medium`; `high` solo si hay que diseñar), `verificador` (Sonnet), `cierre` (Sonnet). `general-purpose` solo si hace falta navegador o artifacts. Opus como subagente solo para decisiones de diseño que no se puedan partir. Solo subagentes nativos de Claude.
- **Paralelo por defecto.** Parte el trabajo en piezas independientes y lánzalas en el mismo mensaje, cada una con su worktree o archivos disjuntos y su carpeta de salida; dile al usuario qué va en paralelo. Solo va en serie lo que necesita un resultado anterior.
- **Una sesión, una tarea.** Las partes independientes con su propia rama e iteraciones van en subsesiones (`start_session`); la sesión madre las coordina y decide el merge. Al primer resumen de contexto: apunta las decisiones tomadas en el DESIGN o STATUS que toque y propón seguir en una subsesión (o sesión nueva; la saliente queda `PENDIENTE`) con brief: rama, worktree, criterios hechos y pendientes, siguiente paso. Lo que no es del juego (hardware, redes, otros proyectos) no se trabaja en esta carpeta.
- Tareas sin decisión de diseño (render de vídeos, herramientas, toolchain): sesión en Sonnet directamente.

## 4. Ramas, documentos y cierre

- **Ramas principales:** `arpg` (principal, por defecto en GitHub) y `roguelike` (congelado). No hay `main`. Trabajo aislado en `feat/`, `fix/`, `perf/`, `docs/`, `video/` o `proto/<nombre>`, siempre en un worktree propio: `git worktree add .worktrees/<nombre> -b feat/<nombre> <arpg|roguelike>`. La raíz (`roguelike`) y `.worktrees/arpg` solo se usan para leer y para que `cierre` haga el merge; las ROMs de la raíz no son la versión de trabajo.
- **Commits:** `git add <rutas>`, nunca `-A`, `.` ni `commit -a`; revisa `git status --short` antes. Commit, merge y push solo con aprobación del usuario para esa entrega; si pidió cerrar, los documentos y el walkthrough se commitean sin segunda confirmación.
- **Documentos:** viven en `arpg`. `roguelike` solo lleva este `AGENTS.md` (idéntico; si cambia, se copia en el mismo cierre) y una nota que remite a `arpg`; los de una entrega de `roguelike` se actualizan y commitean en `arpg`. Al cerrar, actualiza cada documento afectado según la tabla de §7, sin parches «corrige lo de arriba» ni historia: lo retirado va a `DESIGN-ARCHIVE.md`. `STATUS.md` (ARPG) y `STATUS-ROGUELIKE.md` guardan ~6 entregas (2-4 líneas cada una: qué cambia para el jugador, qué se verificó, qué falta, enlace); la más vieja pasa a `STATUS-ARCHIVE.md`.
- **Walkthrough** por entrega: `walkthroughs/<sesión>/walkthrough.md` con imágenes en `assets/` (rutas relativas comprobadas; nunca mockups como evidencia de juego) y fila en `walkthroughs/README.md`.
- **Antes de borrar un worktree** (lo hace `cierre`, pasos en `~/.claude/agents/cierre.md`): ningún asset sin versionar se pierde (debe existir idéntico en `C:\codexlocal\dungeonds`; si difiere, preguntar).

## 5. Límites del juego

- **Sin FPU:** nada de `float`/`double` en código de juego (punto fijo; detalle en la skill). Lo vigila `tests/test_guardrails.py`.
- **Memoria:** solo el héroe y la interfaz van dentro del programa; todo enemigo o jefe nuevo va a `nitrofiles/chars/`, a un grupo de `source/chars_pool.c` y a la declaración de su sala, y se carga en la pantalla de carga. Sombras a 1 bpp. Cifras: `TECHNICAL.md` §3.3.
- **Efectos:** se prueban en escenas de sandbox (`tools/sandbox_scenes.py`: enemigos quietos, héroe invulnerable). Paletas desaturadas (`FX_SH_*` de `source/weapons.c`), nunca primarios puros ni neón; nacen del mundo y respetan la oclusión. Un efecto en un archivo nuevo se añade a la lista de `test_guardrails.py`.
- **Escenarios:** las coordenadas cruzan de verdad lo que se prueba (muro, oclusión, proyectil), nunca suelo abierto; nombres verídicos. Uno de la batería comprueba estado (`state_changes`); los de solo captura o rendimiento llevan `"suite": false`.
- **Tests:** uno nuevo solo si detecta un fallo real que ni un escenario ni la vista detectarían (lógica pura, presupuestos, datos del pipeline, paridad Python/C). Prohibidos los contratos de texto que abren `source/*.c` y buscan nombres o cifras. Todo test está en `hostTests` de `.ds-game-dev/project.json` y pasa en su rama.
- **Dos fallos visuales seguidos** (render, animación, encaje de mapa): para y haz una prueba mínima (1 modelo, 1 frame o coordenadas impresas) antes de relanzar.
- **Assets 3D:** antes de añadir geometría a un modelo, lista sus piezas o haz un render de 1 frame.
- **Navegador:** solo headless.
- **Python en Windows:** al escribir archivos del repo, `newline=""` (son LF); revisa `git diff --stat` tras cada script.

## 6. Herramientas

- **Toolchain:** skill `ds-game-dev` (`C:\codexlocal\skills\agentic-ds-dev`; no se copia aquí). Sus scripts se invocan con `powershell -NonInteractive -ExecutionPolicy Bypass -File <script> -ProjectPath <worktree>`. Los arreglos genéricos se hacen en el repo de la skill, en su rama. Si Docker no está arrancado, arráncalo y espera con una condición. Antes de escenarios, `wsl true` (el arranque en frío tarda).
- **Tiempos de espera:** nunca cortos para compilar, escenarios, Docker, WSL o subidas (la subida ya usa 1.200 s; no bajarlo). Si algo se atasca, diagnostica antes de reintentar; no relances en tanda.
- **Lab rápido por defecto:** personajes (`tools/lab/fast/export_character_fast.cjs`), escenas (`export_scene_fast.cjs`) y props (`export_prop_fast.cjs`). El lento, solo para lo que el rápido no soporta (`TECHNICAL.md` §3) y los mapas; avisa al usuario si sales del rápido. Los dos labs no se sincronizan: si cambias uno, anota en `TECHNICAL.md` §3 en qué queda desfasado el otro.
- **Assets:** ciclo de vida en `assets/MANIFEST.md` §0. Originales finales en Git LFS; derivados sin versionar; lo descargado cae en `assets/inbox/`.
- **SFX:** `@elevenlabs/cli` con `ELEVENLABS_API_KEY` del entorno (nunca en el repo), duración mínima necesaria, sin silencio inicial, horneado a 16.384 Hz mono 8-bit en `assets/sfx/baked/`.
- **Vídeos de lore:** skill `codice-lore-video` (`.agents/skills/`). **Devlogs:** nunca mencionar la IA.
- **graphify:** para dudas de arquitectura amplias (`graphify query "<pregunta>"`); si ya sabes el símbolo, `rg`. Ejecutable: `$GRAPHIFY_EXE` si existe; si no, `C:/Users/malfonso/AppData/Local/Packages/PythonSoftwareFoundation.Python.3.13_qbz5n2kfra8p0/LocalCache/local-packages/Python313/Scripts/graphify.exe`.

## 7. Dónde está cada cosa

| Documento | Contenido |
| :--- | :--- |
| `DESIGN.md` | Diseño vigente del ARPG (juego principal), con lo común a los dos juegos: mundo, arte, enemigos, efectos. |
| `DESIGN-ROGUELIKE.md` | Lo exclusivo del roguelike (congelado). |
| `DESIGN-ARCHIVE.md` | Diseño retirado; solo para saber el porqué de una decisión pasada. |
| `LORE.md` | Biblia del mundo; todo texto de lore se escribe contra ella. |
| `TECHNICAL.md` | Arquitectura, presupuestos, pipeline de assets y render, deuda técnica (§5: ARPG). |
| `STATUS.md` / `STATUS-ROGUELIKE.md` | Estado para retomar y últimas entregas (ARPG / roguelike); lo viejo en `STATUS-ARCHIVE.md`. |
| `assets/MANIFEST.md` | Qué asset alimenta qué, con qué script se genera y dónde se guarda. |
| `walkthroughs/` | Un walkthrough por entrega; índice en su `README.md`. |
| `ONBOARDING.md` | Montar un PC nuevo para hacer vídeos. |
| Skill `ds-game-dev` | Toolchain NDS: compilar, escenarios, tests, subida, rendimiento. |
