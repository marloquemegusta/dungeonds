# Handoff: balance «arrasar con picos» tras el playtest de la demo v6

Sesión en la nube del 2-3 dic 2026 («Hola»). Recoge el feedback del playthrough completo de la demo v6 y las decisiones de diseño que salieron de él. **Todo el diseño está decidido y escrito; falta implementarlo y jugarlo.**

## Dónde está

- **Rama:** `claude/hola-xepog3` (en GitHub). Son 4 commits sobre `arpg` (`05832374`) y **solo tocan `DESIGN.md`** (y este archivo). Hay que llevarlos a `arpg` (merge de la rama o cherry-pick) antes de implementar, o crear el worktree desde esta rama.
- **Comparación visual de grupos (ahora vs propuesta, con sprites de la ROM):** https://claude.ai/artifact/Etqsxip6A2xSGk68j33ccF

## Feedback del usuario (playthrough completo de la demo v6)

- Desde la misión de la monjaraña el juego ya es divertido; la velocidad de movimiento x2 le ha venido genial.
- La composición de grupos se siente bien pero se vuelve fácil.
- El Rayo eclipsa todo lo demás: las monjas curan, pero los Monaguillos llegan tarde a protegerlas y el Rayo lo revienta todo. El coste de maná no sube. El Glifo casi no se usa si no lo obliga un encuentro.
- Las llaves no quedan claras y no hay aliciente para explorar fuera de la ruta del mapa. **(Sin tratar todavía.)**
- El tamaño del Glifo y el alcance del Rayo crecen demasiado rápido y no dejan margen de mejora.
- Las ejecuciones molan, pero con tanto daño los enemigos mueren sin pasar por el 25 % de vida.
- Al final las monjas son demasiado blandas.
- Mucha regeneración de maná con reliquias de Pecho.
- La *Llaga Abierta* es de sus reliquias favoritas: juega cerca de morir y se recupera rematando, y quiere que todo el juego se sienta así (Doom).
- Pendiente aparte: la lentitud del Glifo grande en la Galería de la Misa tiene su propia sesión («Lentitud con Glifo grande en Galería de la Misa», rama `claude/glifo-grande-9b8b8e`). Esa sesión aparecía desconectada a mitad de trabajo.

## Decisiones (todas en `DESIGN.md`; manda lo escrito allí)

1. **Sensación buscada: «arrasar con picos».** El relleno cae en masa con el Rayo; los grupos fuertes y los minijefes obligan a combinar Rayo, Glifo y remate. Está en §7, «Enemigos por parte de la catedral».
2. **Curva de enemigos.** Hoy el peldaño se planta en 4 desde M3 y de M3 a M6 salen siempre Guardia, Cortejo y Asalto: esa es la causa de que se vuelva fácil. La propuesta:
   - M1-M2 igual.
   - Al vencer a don Tomás (M2) se desbloquea el Párroco para los grupos normales.
   - **M3:** «Guardia del párroco» (Párroco, 2 Monjas de cera, Ojo, Monaguillo, 2 Bebés), más Cortejo y Asalto.
   - **M4-M5:** Vigilia (Párroco, 3 Monjas repartidas, Ojo, 2 Cireneos, 2 Bebés), «Cortejo del párroco» (Párroco, 2 Monjas, 2 Ojos, Monaguillo, 2 Bebés) y Asalto de relleno.
   - **M6:** entra la Súper Monja. Cabildo (Súper Monja, Párroco, 3 Monjas repartidas, 2 Ojos, Cireneo, Bebé), Clausura (Súper Monja, 2 Monjas, 2 Ojos, 2 Monaguillos, 2 Bebés) y Vigilia.
   - En cada tramo queda al menos un grupo de relleno.
   - **Ojos en casi todos los grupos desde M2.**
   - Partes 2 y 3 y el bioma siguiente: en `DESIGN.md`.
3. **El Párroco protege a la Monja de cera más cercana al héroe** (antes, a los Monaguillos). Don Tomás conserva lo de proteger «a sus muchachos». Está en §7, *Párroco*.
4. **Súper Monja separada de las monjas que curan**, porque su aura las posee y dejan de curar.
5. **Sentencia del Ojo = 20 % de la vida máxima del héroe** (antes 30 fijos: 5 sentencias te matan a cualquier nivel). Es una excepción explícita a «los enemigos no escalan» (§10).
6. **Tamaño a un tercio del ritmo:** `Radio` del Glifo y `Alcance` del Rayo a unos +3 % por nivel de reliquia, con el tope hacia el nivel 15 con dos buenas reliquias (final del primer bioma, supuesto). `Regen. maná` del Pecho a un tercio de su ritmo. El daño no cambia. (§5, «Escalado y botín»)
7. **Coste de maná por potencia:** cada reliquia de Rayo o Glifo muestra una línea de coste, +1 de maná por cada 20 puntos de % que sumen sus líneas, sobre la base del hechizo (Rayo 15, Glifo 30). La línea `Coste (-%)` vale para los dos hechizos. Objetivo: build normal unos 4 Rayos seguidos, build rota unos 3.
8. **Remate tipo Doom:**
   - **El tambaleo no se salta:** desde el Monaguillo para arriba (no Bebé ni Monja de cera), un golpe que lo mataría estando por encima del 25 % lo deja tambaleándose. Otro golpe lo mata sin premio.
   - **El remate da siempre +12 % de la vida máxima y +25 % del maná máximo**, sin sorteo. «Cura de remate» suma encima.
   - Está en §2 y en «Disparador» (§17.4).
9. **Validar con un playthrough completo** como el del 2 de diciembre antes de dar las cifras por buenas.

## Brief para la implementación (una sola rama: todo toca balance)

**Archivos** (localizados en la nube; confirmar líneas):
- Grupos: `source/encounters_act1.c` `s_groups` (~l.1460: Cabildo, Clausura y Vigilia ya existen en el peldaño 5, apagados) y `kind_unlocked()` (~l.1677: añadir el Párroco tras `QUEST_LISTA`, la Súper Monja tras M5).
- Peldaño: `tier_step()` (~l.1500, hoy tope 4) y `arpg_quest_world_tier()` en `source/arpg_quest.c`. El peldaño debe llegar a 6 por misión. Ojo: hoy es nave + misiones entregadas, y con tope 6 la Nave 3 se adelantaría; conviene que dependa sobre todo de la misión.
- Protegido del Párroco: IA en `source/enemy_ai.c`.
- Ojo: daño en `arpg_enemy_damage_of()`, usado en `source/enemy_ai.c` (~l.1211).
- Líneas y cifras: `source/arpg_inv.c` `s_line_range` (~l.1247), `line_mean_x100()` (~l.1270) y los topes. Constantes en `include/arpg.h` (`ARPG_RAY_COST`, `ARPG_GLIFO_COST`, `ARPG_GLIFO_RADIUS_MAX`, `ARPG_REMATE_*`, `ARPG_MANA_REGEN_FRAMES`).
- Tambaleo: `source/gameplay.c` (`REEL_PCT_DEFAULT`, ~l.285-400).
- Premio del remate: `source/pickups.c` (~l.262-364).
- Si cambian cifras que simula `tools/campaign/`, actualizarlo.

**Escenario plantilla:** mini ROM `minirom/campana_v5.json` (selector M1-M6) para los grupos de cada tramo. Para la prueba final, el juego completo desde partida nueva.

**Comandos:** los de la skill `ds-game-dev` (compilar, `tools/minirom.py`, `upload-rom.ps1 -DryRun` y después `-ConfirmUpload` con confirmación del usuario).

**No tocar:** encuentros de misión (Tribunal, Tomás, Bartolomé, Anselmo, Leonor, Abanderado), salvo que el Párroco de don Tomás siga protegiendo a sus Monaguillos. Tampoco la rama del Glifo grande.

**Criterios de aceptación** (lo que hará el usuario):
1. Arranca la mini ROM en M3: un grupo trae Párroco, y al cargar el Rayo corre a ponerse delante de una monja; el Rayo se para en él.
2. En M6 sale el Cabildo con Súper Monja, Párroco, monjas repartidas y dos Ojos.
3. Una sentencia del Ojo quita 1/5 de la vida, tanto a nivel 1 como a nivel 6.
4. Con reliquias de nivel 5-6, a un Ojo o Monaguillo con el Rayo fuerte se le ve tambalearse en vez de morir. Rematarlo da +12 % de vida y +25 % de maná, con los números `+N` visibles.
5. La ficha de una reliquia de Rayo o Glifo enseña su coste de maná, y el Rayo gasta lo que dice la ficha.
6. Con dos reliquias de nivel 6, el Glifo y el Rayo quedan lejos del tope (unos 56 px y 154 px de media).
7. Playthrough completo en la DS: el relleno se arrasa y los grupos con Párroco o Súper Monja obligan a usar Glifo o remate.

**Entrega:** walkthrough con capturas de la ROM, informe y «Faltaba en el brief:».

## Siguiente paso

Traer la rama a `arpg` (o crear el worktree desde ella), lanzar el `lector` y el `implementador` con el brief de arriba, verificar en la mini ROM y subir a la DS con confirmación del usuario.

Queda abierto para después: **llaves poco claras y aliciente para explorar**.
