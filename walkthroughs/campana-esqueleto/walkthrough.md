# Esqueleto de campaña «Seis penitencias» v5

Rama `feat/campana-esqueleto` (sin merge). La campaña de 4 penitencias pasa a las 6 misiones de DESIGN.md §7, sin los encuentros nuevos (tanda 2). Capturas de la ROM real (DeSmuME), revisadas en dos rondas por el coordinador y Neon.

## Criterios

**1. Nueva partida: la hoguera da M1, el mapa marca la Galería del secreto, no hay Ojos ni Cireneos.**

![aviso M1](assets/v5/arpg_campana_v5_hoguera/a2_m1_aviso1.png) ![mapa M1](assets/v5/arpg_campana_v5_hoguera/a7_mapa_m1.png) ![sin Ojos](assets/v5/arpg_campana_v5_enemigos/d0_sin_nada.png)

**2. Sin el Sello no se pasa al Hospital; con el Sello en la mano, sí.** La reja va dentro de la Enfermería, como la de la Capilla con llave.

![sin sello](assets/v5r2/arpg_campana_v5_rejas/hos_sin_aviso.png) ![con sello](assets/v5/arpg_campana_v5_rejas/hos_con.png) ![choca con la cama](assets/v5r2/arpg_campana_v5_rejas/col_enf_choca.png)

Las otras cinco rejas (Nave 1 fondo, Misa, Capilla, Nave 3 fondo, Nave 4 fondo):

![n1](assets/v5/arpg_campana_v5_rejas/n1_solo_sello_aviso.png) ![misa](assets/v5r2/arpg_campana_v5_rejas/misa_sin_aviso.png) ![capilla](assets/v5/arpg_campana_v5_rejas/cap_aviso.png) ![n3](assets/v5/arpg_campana_v5_rejas/n3_nada_aviso.png) ![n4](assets/v5/arpg_campana_v5_rejas/n4_solo_llave_aviso.png)

**3. Cierre por tramo y bolsillo ★.** En el Claustro bajo: entrada abierta y salidas del tramo cerradas; al limpiar el tramo 0 se abre la del cofre, la alta sigue cerrada; el bolsillo dormido no cierra nada.

![cerrada](assets/v5/arpg_campana_v5_cierre/c2_cofre_cerrada.png) ![tramo limpio](assets/v5/arpg_campana_v5_cierre/c5_tramo0_limpio.png) ![alta sigue](assets/v5/arpg_campana_v5_cierre/c6_alto_sigue_cerrada.png) ![bolsillo](assets/v5/arpg_campana_v5_cierre/c8_bolsillo_dormido.png)

**4. Ojos tras M1, Cireneos tras M3.**

![tras M1](assets/v5/arpg_campana_v5_enemigos/d1_tras_m1.png) ![tras M3](assets/v5/arpg_campana_v5_enemigos/d2_tras_m3.png)

**5. Altar alto de Nave 4 ante la reja de la Cripta.**

![lista](assets/v5/arpg_campana_v5_altar_alto/e1_lista_viaje.png) ![altar alto](assets/v5/arpg_campana_v5_altar_alto/e2_altar_alto.png)

**6. Cadena de las 6 misiones hasta El Abanderado.** Escenario `arpg_campana_v5_cadena`: 92 comprobaciones sin fallo (registro, experiencia 120/180/440/720/1100, Redil tras M2, Lanza tras M5) y tarjeta de fin.

![lanza](assets/v5/arpg_campana_v5_cadena/c5_denuncia_entregada.png) ![fin](assets/v5r2_cadena/c9_tarjeta_fin.png)

Muerte con el Sello en la mano: se pierde y la reja vuelve a cerrar.

![muerte](assets/v5r2_muerte/m4_campamento.png) ![reja cerrada](assets/v5r2_muerte/m5_aviso.png)

## Mini ROM

`minirom/campana_v5.json`: arranca en el campamento con un selector M1…M6 que pone el progreso anterior a esa misión.

![selector](assets/minirom/00_selector.png)

## Pendiente

- Bot de campaña: llega al Sello pero se atasca en el Claustro bajo al volver; la cadena se prueba por pasos.
- Basura en la pantalla de arriba unos frames tras caer el Abanderado: ya pasa en `arpg`, no es de esta rama.
- Ampolla del Santo Óleo (no existe aún) y premios de entrega de M1, M3 y M4: sesión «Sistemas del botín v5».
- Umbral visual frío de los bolsillos ★: sin decidir en DESIGN.
