# Demo de 50 pantallas del roguelike (`feat/demo-rogue2`, en `roguelike`)

Variante de build `demo-rogue`: una Subida de 50 pantallas con el Campanero en la 25 y el Abanderado en la 50, cartas tras las pantallas pares y enemigos portados del ARPG. Diseño vigente en `DESIGN-ROGUELIKE.md` §6.14. Capturas de la ROM real (escenarios `scenarios/verif_dr2_*.json`, `suite: false`).

## Evidencia

1. Menú, intro y pantalla 1.
![menú e intro](assets/verif_c1_menu_intro_pantalla1.png)
2. Rayo en la pantalla 1.
![rayo](assets/verif_c2_rayo_pantalla1.png)
3. Daño, limpiar la pantalla y reja abierta.
![limpiar y reja](assets/verif_c3_dano_limpiar_verja.png)
4. Relicario con 3 cartas.
![relicario](assets/verif_c4_relicario_cartas.png)
5. Remate con `L`.
![remate](assets/verif_c5_remate_L.png)
6. Párroco (pantalla 16).
![parroco](assets/verif_c6_s16_parroco.png)
7. Súper Monja (pantalla 26).
![super monja](assets/verif_c6_s26_super_monja.png)
8. Campanero (pantalla 25).
![campanero](assets/verif_c6_s25_campanero.png)
9. Abanderado (pantalla 50, partida manual).
![abanderado](assets/verif_c6_s50_manual_abanderado.png)
10. Muerte y «A o toca: empezar de nuevo».
![muerte](assets/verif_c7_muerte_A_reinicio.png)

## Estado
Jugada por el usuario en la DS: «bastante bien». Sin medición `perf` en la DS. Pendientes en `STATUS-ROGUELIKE.md`.
