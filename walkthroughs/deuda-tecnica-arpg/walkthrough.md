# Deuda técnica ARPG (2 dic 2026)

Rama `fix/deuda-integracion` (local, sin subir ni mergear en `arpg`). Junta cinco ramas `fix/deuda-*`: tests, salas, balance, enemigos y batería. Pendiente de que el usuario la juegue en la DS.

## Build de integración

El título lleva el `buildTag` en la esquina inferior izquierda (`fix/deuda-integracion@fab1863`).

![Título con buildTag](assets/titulo_buildtag.png)

## Qué se arregló, qué se apuntó, qué se descartó

| Qué | Estado | Detalle |
| :--- | :--- | :--- |
| Ficha de Ejecución | Arreglado | Muestra el daño real del combo: 38. |
| Piezas pegadas al hueco lateral | Arreglado | Apartadas en las salas 2, 4, 8, 9, 11 y 12. La 13 estaba bien. `gen_salas_rom.py` avisa ya si vuelve a pasar. |
| Monja de cera | Documentado | `DESIGN.md` recoge solo lo medido: 60 de vida / 10 de daño. |
| Bebés | Arreglado | Sin pérdida de vida propia; escenarios con el tipo comprobado. |
| Leonor | Arreglado | Posesión en el flujo de M5. |
| Host tests | 17/17 | Fuente del Exvoto versionada, fichas LZ10, puerta fuera del kit, UTF-8 en `main.c`. |
| Simulador de campaña | Arreglado | Port exacto del reparto de `arpg_inv.c` (`tools/campaign/comparar_c.py`, 600/600). |
| Batería | Arreglado | `tools/bateria.py` corre cada escenario en la ROM de su variante: de 27 a 79 PASS (23 FAIL y 1 ERROR conocidos). |
| 23 FAIL y 1 ERROR | Apuntado | Lista y clase en `TECHNICAL.md` §5.8: posibles fallos del juego, falta decisión o desfasados. |
| Variante `stress` | Apuntado | No enlaza (ITCM desbordada ~1200 B). |
| Muros laterales y luz del héroe del campamento | Apuntado | Decisión de arte; sesión propia. |
| `integracion_jefe_stage5` | Descartado | Es del roguelike; fuera de la suite. |
| `sala_limite_sur`, `demo_hud_hearts` | Descartado | Obsoletos. |

## Evidencia

Ficha de Ejecución, ROM de integración y la misma con la reliquia equipada (`arpg_inv_ficha_ejecucion`):

![Ficha de Ejecución (integración)](assets/ficha_ejecucion_integracion.png)
![Ficha de Ejecución con reliquia](assets/ficha_ejecucion_reliquia.png)

Salas antes (izquierda) y después (derecha) de apartar las piezas del hueco lateral:

![Sala 4](assets/s4L_antes_despues.png)
![Sala 12](assets/s12R_antes_despues.png)
![Sala 8](assets/s8R_antes_despues.png)

Bebés con vida estable, Bebés con el Cilicio de la bolsa de prueba y posesión de Leonor (GIF de la rama de enemigos):

- [Bebés estables en la ROM normal](../deuda-enemigos/assets/bebe_vida_estable_rom_normal.gif)
- [Bebés y Cilicio en el kit de `arpg-todo`](../deuda-enemigos/assets/bebe_cilicio_kit_arpg_todo.gif)
- [Leonor, posesión en la sala 14](../deuda-enemigos/assets/leonor_posesion_sala14_p3_p4.gif)

## Cómo correr la batería

```
python tools/bateria.py
```

Elige la ROM de cada escenario y escribe `bateria.json` con PASS/FAIL/ERROR por escenario. Sin escenarios ejecutados o con JSON malformado sale con error. Requiere las ROMs compiladas de cada variante (sin `dungeonds-stress.nds`, `strip_hw_shadows_stress` da ERROR).

## Qué falta

Que el usuario la juegue en la DS y la lista de FAIL de `TECHNICAL.md` §5.8.
