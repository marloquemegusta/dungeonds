# Rarezas por líneas y cifras en campana

Rama `feat/rarezas-campana` (incluye `fix/llama-votiva`), mergeada en `arpg` el 2026-11-30. Diseño en `DESIGN.md` §5, «Rarezas y cifras».

## Qué se ve

- **Fichas por rareza:** Común 1 línea, Rara 2, Épica 3; la pasiva solo aparece en Rara y Épica. Cada cifra varía entre piezas del mismo nivel (campana).
  ![Fichas de rareza y Cilicio](assets/fichas_rarezas_y_cilicio_sheet.png)
- **Aro del Cilicio fijo:** su tamaño es una cifra de la pieza (14 a 87 px) y ya no crece al cargar el Rayo.
  ![Aro 14 frente a 87 con el Rayo cargado](assets/r2_aro14_vs_87_rayo_cargado.png)
- **Comparativa del Cilicio:** con dos Cilicios equipados cada cifra toma la mayor.
  ![Comparativa Cilicio](assets/r2_comparativa_cilicio.png)

## Verificación

- Emulador: compilación sin warnings; escenarios `botin_v5` (suite) y los de mini ROM `botin_v5_mini_cilicio`, `_cilicio_aro`, `_llama_fuego`, `rayo_tambalea` PASS; `test_guardrails` y `test_sniper_hit_volume` PASS; `loot_sim` reparte y centra bien.
- Revisión cruzada en tres vueltas.

## Pendiente

- Verlo en la DS con el juego completo.
- Rendimiento con aro grande sin medir.
- Carga real de una partida vieja (Poco común pasa a Rara) sin probar.
