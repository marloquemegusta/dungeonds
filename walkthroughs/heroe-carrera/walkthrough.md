# Carrera del héroe

Rama `feat/heroe-carrera`, 2026-12-02. El héroe deja de andar y corre en todo el juego.

## Qué cambia para el jugador

- Al moverse, el héroe corre (también en el campamento y en la embestida del remate). Parado vuelve a la pose de pie del andar antiguo.
- Cargar el Rayo (Vía Crucis), agacharse junto a un banco y golpear mantienen sus animaciones.
- Parte 1: paso de andar a carrera con Mixamo «Running», cadencia ligada al avance. Parte 2: cambio al clip «Running (1)» (menos encogido), 20 fotogramas por dirección y zancada un 22 % más larga (`HERO_RUN_STEP_256` 741). Ancla de suelo 33 a 32.
- Rehorneado: sprites del héroe, `source/player_sprite.c`, 12 paquetes de luz de sala y el héroe del campamento.

## Elección A/B de la carrera

Resumen de las 8 direcciones, primera carrera frente a «Running (1)» (elegida por el usuario):

![A/B carrera](assets/ab_carrera_resumen.gif)

## Evidencia (ROM real, parte 2)

Las 8 direcciones: ![E](assets/carrera2_E_4x.gif) ![O](assets/carrera2_O_4x.gif) ![N](assets/carrera2_N_4x.gif) ![S](assets/carrera2_S_4x.gif) ![NE](assets/carrera2_diag_NE_4x.gif) ![SO](assets/carrera2_diag_SO_4x.gif)

En juego: campamento ![campamento](assets/carrera2_full_camp.gif) Nave 1 ![nave 1](assets/carrera2_full_nave1.gif) Enfermería ![enfermería](assets/carrera2_full_enfermeria.gif) Osario ![osario](assets/carrera2_full_osario.gif)

Parte 1 (primer clip): ![campamento](assets/carrera_campamento.gif) ![nave 1](assets/carrera_nave1.gif) ![enfermería](assets/carrera_enfermeria.gif) ![osario](assets/carrera_osario.gif)

Reposo y situaciones con otro clip: ![reposo](assets/reposo_8_direcciones.png) ![cargando y agachado](assets/andar_cargando_y_agachado.gif)

## Verificación

- Compila sin avisos nuevos; arranque del juego completo (`boot_check`) PASS.
- `test_sprite_ground_anchor`, `test_guardrails`, `test_strip`, `test_strip_kit`, `test_strip_layout_parity` PASS.
- Escenarios `heroe_carrera_*` (suite:false, solo evidencia) y mini ROM: PASS en la ronda de verificación; el usuario la probó en la DS: «está perfe».
- Falta: DS con juego completo y `perf`.
