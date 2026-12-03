# Reglas de carga ROM→RAM

Entrega solo de documentos (sin imágenes ni cambios de código).

## Qué cambia

- [`TECHNICAL.md` §3.3.1](../../TECHNICAL.md): reglas de memoria y carga R1-R5 para todo contenido nuevo.
- [`TECHNICAL.md` §4.5 y §5.8](../../TECHNICAL.md): lista de incumplimientos actuales de esas reglas.
- `AGENTS.md` §2.7 y §5 (viñeta «Memoria»): presupuesto de frame ≈547 ticks de `cpuGetTiming()`, no 560.190, y remisión a las reglas.
- `BENCHMARK.md` y `walkthroughs/distribucion-catedral/BRIEFING-SIGUIENTE.md`: corrección del cronómetro.

## Verificación

- Mini ROM `bench-carga` medida en DSi real y en emulador.
- Revisión de Neón en 3 rondas.

## Pendiente

- La implementación va en la subsesión, rama `claude/reglas-carga-eb4d89`.
- La DS Lite no se ha medido.
