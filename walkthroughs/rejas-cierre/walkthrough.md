# Rejas de cierre y huecos laterales (ARPG)

Rama `feat/rejas-cierre`, base `arpg`. Mini ROM de trabajo: `minirom/rejas-cierre.json`.

## Qué cambia para el jugador
- **Huecos laterales:** ya no son un agujero negro. Del bloque norte se ven la tapa y la cara de corte (más oscura); del sur solo la tapa, que tapa al héroe; el suelo continúa dentro del hueco.
- **Reja de cierre:** mientras quede un grupo vivo en la sala, todas las salidas menos la de entrada se cierran: reja de hierro al rojo en la puerta del fondo y en el borde de abajo, y **cortina de brasas** en los huecos laterales (elegida en A/B/C frente a estacas y cadenas). Aparece el aviso «Limpia la sala». Al caer el último grupo se abren todas a la vez.
- **Nave 1 y 4:** si falta el objeto de la reja negra de llave, esta sigue tras limpiar la sala.

## Evidencia (ROM real)
Huecos, 4x:

![Nave 1, hueco izquierdo: cara de corte y suelo](assets/nave1_hueco_izq_cara_norte_y_suelo.png)
![Héroe tapado por el bloque sur](assets/heroe_tapado_por_bloque_sur_nave1_izq.png)
![Osario oscuro, hueco derecho](assets/osario_oscura_hueco_der_cara_norte_y_suelo.png)

Rejas:

![Reja del fondo cerrada](assets/1_fondo_cerrada_v3.png)
![Cortina de brasas en el hueco izquierdo](assets/1_lateral_izq_cerrada_v3.png)
![Cortina subiendo al limpiar](assets/3_lateral_subiendo_v3.png)
![Nave 1 limpia sin objeto: queda la reja negra](assets/7_nave1_solo_negra_v3.png)

Ciclo completo (fondo y lateral) y subida de la roja en la Nave 1:

![Ciclo fondo y lateral](assets/ciclo_fondo_y_lateral_v3.gif)
![Nave 1: la roja sube](assets/n1_roja_sube_v3.gif)

Alternativa descartada en A/B/C (reja lateral deslizante):

![Reja lateral deslizante](assets/reja_lateral_B_ciclo.gif)

## Verificación
- Escenarios PASS: `arpg_rejas_cierre`, `_fondo`, `_llave`, `arpg_campana_rejas` (ROM por defecto), `zona1_capilla_llave`, `zona1_capilla_reja_abierta`, `arpg_reja_oclusion`, `arpg_reja_sombra`, `arpg_hueco_canto`. Pasada de cierre sobre `arpg-todo` tras el merge: todos PASS salvo `arpg_campana_rejas` (ver Pendiente).
- Mini ROM (versión con reja deslizante) probada en la DS por el usuario.

## Pendiente
- La cortina de brasas no se ha visto en la DS ni se ha medido su rendimiento; el juego completo no se ha subido.
- `arpg_campana_rejas` pasa en la ROM por defecto pero falla en la variante `arpg-todo` (`ARPG_ALL_UNLOCKED`, que da objetos y altera lo que el escenario supone); sin investigar.
- Bajones de FPS previos por picos de la lógica del héroe (tarea aparte).
- `tools/encuentros/gen_salas_rom.py` con franjas reservadas no se ha regenerado entero.
