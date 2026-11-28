# Repaso del flujo de trabajo (2026-11-28)

## Qué se hizo
- Auditoría de 74 sesiones: [Artifact](https://claude.ai/artifact/3BoURXLZ5GL6Zc6aoNSBji).
- Prueba de arranque antes de subir a la DS, también para mini ROMs.
- Etiqueta `rama@commit` en el título del juego (`source/menu.c`).
- Regla de mini ROM para probar.
- AGENTS.md pasa de 4.376 a ~2.000 palabras.
- DESIGN y STATUS por juego: `DESIGN.md`/`STATUS.md` son del ARPG; `DESIGN-ROGUELIKE.md`/`STATUS-ROGUELIKE.md` del roguelike. En `roguelike` solo queda AGENTS.md.
- Memorias de 37 a 8; el resto archivado en `_archivo/`.
- Revisión externa en 3 rondas con Gemini Neon.

## Verificado
- `boot_check` PASS en la ROM de `arpg`, FAIL en la de `roguelike` (como debe).
- Dry-run de subida de la mini ROM Abanderado OK; FAILED sin escenario de arranque.

![Título con etiqueta de versión](assets/titulo_etiqueta.png)

## Pendiente
Repaso de sesiones en 2-3 días para medir si bajan las reglas repetidas y los fallos vistos en la DS.
