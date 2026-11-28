# STATUS.md - Estado del ARPG (juego principal)

Estado para retomar el ARPG (rama `arpg`) y sus entregas recientes (más nueva primero). Los enlaces a walkthroughs solo resuelven en `arpg`. Diseño en `DESIGN.md`; detalle técnico en `TECHNICAL.md` §5. El estado del juego de `roguelike` (Acto I por encuentros) está en `STATUS-ROGUELIKE.md`.

## Estado actual (2026-11-24)

- **Hecho e integrado:** bucle campamento ↔ catedral, XP directa al matar y subida de nivel al dormir, inventario táctil estilo *Diablo II / Sacred* con giros 3D desde NitroFS, reliquias de la protodemo (2 auras de Rayo, 1 de Ejecución reservando la 2.ª para Levantar, 2 de Pecho y 3 Legendarias) conectadas con su `mech_val` y unidades explícitas al combate real, escalado Nivel vs. Rareza con bloqueo `Req. Nv. X` al equipar y drops de nivel fijo por ala/escalón, y dirección de arte documentada para los 3 escalones del Exvoto como etapas de corrupción biológica (`DESIGN.md` §5).
- **Pendiente para cerrar la protodemo:**
  1. **Glifo:** hecho y probado en la DS (`glifo-diseno/`, `glifo-pulido/`). Falta el log `perf` con 3 glifos y salas llenas; enemigos apilados en el Redil aceptados.
  2. **Zona 1:** jugable de principio a fin (16 salas, llave y reja, premios, viaje entre altares, fin de la demo; `arpg-zona1-jugable/`). Falta la partida completa del usuario con feedback y el `perf` en la DS. Fuera de la demo: dificultades, atajos y santuarios.
  3. **Campamento nocturno:** hecho (ver entrega). Queda decidir en qué se gasta la cera (hoy solo se acumula) y medir `perf` en la DS.
  4. **Interfaz:** nombre definitivo del juego (el título dice EXVOTION, provisional).
  5. **Sonidos definitivos:** sustituidos los que chirriaban (entrega «Sonidos definitivos»). Queda por hacer un sonido de premio propio para recoger una reliquia: hoy comparte el sonido del orbe (`pickup_orb`). Decisión por escribir en `DESIGN.md`.
  6. **Campanero (zona 2):** equilibrar el encuentro y rediseñar su sala (`DESIGN.md` §9).
  7. **Validación en DS:** medición `perf` en hardware (campamento nocturno y salas con ~24 enemigos) y prueba de guardado en tarjeta real (`dungeonds_arpg.sav`).

- **Campaña de la demo (en pulido):** la campaña B está aprobada y en `arpg`; se sigue puliendo con arreglos concretos, cada uno en su sesión y rama desde `arpg`. Sus cambios no reabren la campaña: se suman a ella.

- **Siguiente paso:** medir en la DS las salas con luz y encuentros (FPS, carga, montón) y que el usuario pruebe el juego completo. La luz de velas por paleta queda como concepto aprobado y la luz dinámica descartada (`DESIGN.md` §11).

**Fallos conocidos propios de la rama** (los del roguelike, en `STATUS-ROGUELIKE.md`):
- `test_cathedral_kit` falla en `arpg` (23 piezas en el baker frente a 19 en el enum del header; sin diagnosticar, no lo toca el campamento).

### Trabajo en ramas sin mergear
- **Luz por modos** (`feat/lighting-modes`): **no se mergea**. Es la referencia técnica para los ambientes de luz por sala de `DESIGN.md` §11 (pre-renderizar los props con varias iluminaciones y elegir una según la sala), que siguen **pendientes**. El cambio con SELECT entre día, tarde y noche era solo una demo.
- **Luz de velas** (`claude/luz-velas-caf7f2`): **pendiente**. Concepto aprobado, falta elegir 2-3 salas.
- **Luz dinámica** (`claude/luz-dinamica-b793e3`): **abandonada**.
- **Restos de `feat/arpg-remate-cura`, `feat/arpg-bot` y `proto/test-ejecuciones`**: **descartados**. La mecánica principal ya está en `arpg`; quedan guardados en su rama solo como referencia.

## Entregas recientes (más nueva primero)

- **Repaso del flujo de trabajo (`feat/boot-check`, `docs/compactar-md`, 2026-11-28, en `arpg`):** antes de subir una ROM (también mini ROMs) se arranca y se comprueba el título, que ahora lleva `rama@commit`; AGENTS.md baja a ~2.000 palabras, DESIGN y STATUS pasan a ser del ARPG y el roguelike tiene `DESIGN-ROGUELIKE.md` y `STATUS-ROGUELIKE.md`. Verificado: boot_check PASS en arpg y FAIL en roguelike; dry-run de mini ROM OK. Falta medir en 2-3 días si bajan las reglas repetidas. [walkthrough](walkthroughs/repaso-flujo-trabajo/walkthrough.md)
- **Rayo cargado nuevo (`proto/laser-test`, 2026-11-27, en `arpg`):** la carga se señala con un halo sobre la cabeza que se dibuja como un reloj y, al estar cargado, suelta una gloria de rayos (sustituye al anillo de suelo); el disparo es «Gloria», haz ancho de rayos con lenguas de fuego, fogonazo e impacto, hecho por capas para que una pasiva cambie solo una. Saeta y Grieta quedan solo en la mini ROM `rayos-test`. Compila sin warnings nuevos, `test_guardrails` PASS y escenarios del sniper PASS salvo `sniper_hit_sweep_east/west`, que ya fallaban en la base (aserciones de vida desfasadas, deuda). **Pendiente: 60 FPS en la DS sin medir** (ROM `perf` compilada, no subida) y la mini ROM `rayos-test` sale sola del campamento porque `arpg-boxeo` arranca en un campamento negro. [Walkthrough](walkthroughs/laser-gloria/walkthrough.md).
- **Mini ROM genérica desde JSON (`feat/mini-rom-json`, 2026-11-27, en `arpg`):** `python tools/minirom.py minirom/<nombre>.json` compila y verifica una ROM con solo un encuentro (sala, enemigos, equipo, pruebas) sin título ni campamento; reinicia al morir héroe o jefe. Ejemplos `abanderado` (6,8 MB) y `pruebas-ojo` (4,8 MB) frente a ~56 MB de la completa. Probada en la DS (Abanderado, aprobada); falta probar en DS el reinicio tras matar al jefe y Padre Tomás como miniboss. [Walkthrough](walkthroughs/mini-rom/walkthrough.md).
- **Monaguillo guardaespaldas avanza (`feat/monaguillo-avanza`, 2026-11-27, en `arpg`):** mientras el héroe carga el Rayo, el Monaguillo corre a la línea héroe-aliado y desde ella avanza andando hacia el héroe (a su paso normal; la mitad con quemadura de Llama Votiva); al alcanzarlo avisa y muerde. El Párroco no cambia. Verificado con verificador aparte en la ROM (6/6 PASS: corre, avanza, aviso y mordisco, se come el Rayo y la Monja 0 daño, sin carga igual que antes, Párroco quieto). Pendiente: probar sensación y FPS en la DS (no medido). [walkthrough](walkthroughs/monaguillo-avanza/walkthrough.md)
- **El Rayo ya no daña en área (`fix/rayo-perfora`, 2026-11-27, en `arpg` y `roguelike`):** sin la Lanza de Longinos, el Rayo solo daña al enemigo tocado más cercano en cada paso; antes, con enemigos pegados, sus zonas de impacto se solapaban y parecía daño en área. Matar sigue atravesando y la Lanza no cambia. Escenarios `sniper_packed_*` nuevos y `enemy_sniper_row_skeleton_dies_in_one_shot` reparado, PASS; no medido en la DS. [Walkthrough](walkthroughs/rayo-perfora/walkthrough.md).
- **Aviso de grupos a 200 px (`feat/aviso-grupos`, 2026-11-27, en `arpg`):** todos los grupos de enemigos despiertan cuando el héroe está a ≤200 px de suelo de cualquier miembro (antes 96 px, casi encima); las emboscadas siguen a 48 px y el Campanero conserva su activación. Decisión del usuario (200 px). Verificador aparte: criterios 1, 2, 3 y 5 PASS (`arpg_aviso_grupos`); el jefe NO está cubierto en el emulador porque `arpg_campanero_toques` ya fallaba en la base. Pendiente: mirar en la DS que el Campanero no arranca antes de entrar en su sala. [Walkthrough](walkthroughs/arpg-aviso-grupos/walkthrough.md).
