# Escolta del Monaguillo

Rama `claude/quizzical-kalam-5c9491`, mergeada en `arpg` el 2026-11-30. Diseño en `DESIGN.md` (viñeta *Monaguillo*).

## Qué se ve

- El Monaguillo escolta siempre, cargue el héroe el Rayo o no: elige el protegido despierto más cercano (Monja de cera, Súper Monja, Ojo, Cireneo), lo mantiene hasta que muere y anda hacia el héroe por la línea héroe-protegido a paso normal, mordiendo al llegar. Sin carreras de 6x.
- Reparto: 2 escoltas con la Monja y 2 con el Ojo.
  ![Reparto](assets/escolta_p1_090.png)
- Si un banco corta el camino, rodean.
  ![Rodean el banco](assets/escolta_p1_198.png)
- Al matar a la Monja, sus escoltas pasan al Ojo sin carrera.
  ![Muerte de la Monja](assets/escolta_p3_024.png) ![Pasan al Ojo](assets/escolta_p5_000.png)
  ![Ciclo completo](assets/escolta_mata_monja.gif)
- Vuelven de lado a 1,5x su paso (`ARPG_ESCORT_SIDE_PCT`, tunable), en fila si son varios. El Párroco no cambia.

## Verificación

- Escenario `monaguillo_escolta_mata_monja` (`suite: false`) y `minirom_monaguillos-escolta` PASS en la mini ROM; `test_guardrails` PASS.
- El usuario lo probó en la DS con la mini ROM y lo aprobó.

## Pendiente

Verlo en la ROM completa y medir `perf` en la DS.
