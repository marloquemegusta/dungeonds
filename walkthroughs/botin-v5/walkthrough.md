# Sistemas del botín v5 (tanda 1)

Rama `feat/botin-v5`, mergeada en `arpg` el 2026-11-30. Diseño en `DESIGN.md` §5.

## Qué se ve

- **Absolución:** la aureola aparece sobre la cabeza ya cargada al porcentaje devuelto.
  ![Aureola tras el remate](assets/aureola_tras_remate.png)
  ![Ciclo remate, toque, disparo](assets/ciclo_remate_toque_disparo.gif)
- **Fichas de reliquia** con nivel que escala las cifras y `Req. Nv.` en rojo cuando no se alcanza:
  ![Absolución Nv 1](assets/01_absolucion_nv1.png) ![Absolución Nv 5](assets/02_absolucion_nv5.png)
  ![Vía Crucis Nv 4](assets/03_via_crucis_nv4.png) ![Juicio Nv 25](assets/05_juicio_nv25.png)
  ![Lanza](assets/04_lanza.png) ![Ampolla](assets/08_ampolla.png) ![Común Nv 6](assets/10_comun_nv6.png)
- **Vía Crucis, andar cargado:** se anda cargando el Rayo, mirando al lápiz, hacia atrás al alejarse, con los pies sincronizados.
  ![Adelante](assets/rom_adelante_E.gif) ![Giro al lápiz](assets/rom_giro_lapiz.gif) ![Dispara andando](assets/rom_dispara_andando.gif)
  ![Cambio de sala](assets/cambio_sala_4.png)

## Verificación

- El usuario lo probó en la DS con la mini ROM: todo funciona.
- Juego completo compilado (65.267.712 B) y arrancado en el emulador; escenarios `botin_v5` PASS; `test_guardrails` PASS.
- `test_cathedral_kit` falla igual en `arpg` (fallo conocido).
- Sin ver el juego completo en la DS ni medir 60 FPS.

## Pendiente

Tanda 2 (premios de misión, peldaño del grupo, ids de misión, `tools/campaign/datos.py`); el andar normal desliza los pies; mirando al norte la cabeza queda algo tapada con el andar cargado.
