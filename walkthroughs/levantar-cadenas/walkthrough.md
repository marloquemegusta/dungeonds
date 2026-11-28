# Levantar completa (ARPG)

Rama `feat/levantar-cadenas`, base `arpg`. Cifras y decisiones: `DESIGN.md`, sección «18. Levantar».

## 1. Qué es Levantar
Con el tomo de Levantar puesto en cualquier hueco, tocar con el lápiz a un enemigo de cera **tambaleante** (a punto de remate) lo **encadena a Elías**: pelea a su lado. Cada tambaleo es una elección: `L` remata, el lápiz encadena y cuesta 15 de maná. Sin maná, el cáliz parpadea y suena un «no».

- **Gesto de cuerpo entero** de 1,4 s en 8 direcciones. Andar lo corta en cualquier momento.
- **Cadenas de fuego:** línea fina al rojo con onda de brillo y brasas. Cuelgan flojas y se tensan al alejarse; tensas, tiran del levantado por el cuello. Collar propio por tipo y dirección. Se ocultan tras muros y columnas.
- **Aspecto:** el levantado se vuelve cera muerta, gris verdosa.
- **Duración y fin:** dura unos 20 s o hasta perder la vida. Al acabar se funde entero en un charco de cera; tocar el charco lo levanta otra vez, sin límite.
- **Solo la familia de cera:** Exvoto, Bebé, Monaguillo y Monja; con Desacato, también Párroco y Súper Monja. Séquito de base: 3. Potencia de base: 20 % de las cifras del enemigo original.
- Solo cuenta dónde **empieza** el toque: un trazo de Rayo o Glifo que cruza un tambaleante no lo encadena.

El gesto en la ROM, y la prueba de que andar lo corta:

![gesto](assets/gesto_rom.gif)

![gesto y andar](assets/R5_gesto_y_andar.gif)

Escala junto al héroe, quieto frente a gesto: ![escala](assets/gesto_escala_vs_quieto.png)

Cadenas tensas: ![tensas](assets/R5_cadenas_tensas.png)

Qué hace cada levantado (el mismo papel que tenía de enemigo, a favor de Elías): el Bebé muerde; el Monaguillo hace de guardaespaldas; la Monja cura a Elías y a los levantados. Los de escalón 3 están en la sección 4.

## 2. Las cuatro líneas
| Línea | Efecto |
| :--- | :--- |
| Séquito | +1 o +2 levantados |
| Radio | 16-40 px alrededor del toque (de base 0). Encadena a todos los tambaleantes y charcos del círculo mientras haya maná y hueco; el tocado va primero y es el único que releva al más viejo |
| Duración | +10-40 % sobre 20 s |
| Potencia | +5-20 puntos sobre el 20 % base; tope 100 % |

Séquito: ![ficha](assets/F2_2a_ficha_sequito.png) ![cuatro](assets/F2_2a_cuatro_levantados.png)

Radio: ![radio](assets/F2_2b_radio.gif) ![despues](assets/F2_2b_radio_despues.png)

Duración, sin y con pieza: ![duracion](assets/F2_2c_duracion_sin_vs_con.png)

Potencia, sin y con pieza: ![potencia](assets/F2_2d_potencia_sin_vs_con.png)

Potencia en la reliquia y su comparación: ![comparacion](assets/R3_potencia_comparacion.png) ![ficha escuela](assets/R3_potencia_ficha_escuela.png)

## 3. Las tres auras
- **Cadena de penitente** (Rara): el tramo tenso hace 20 de daño (pieza: 15-30) al enemigo que lo cruza, como mucho una vez cada 30 frames por enemigo. Chispa al cortar.
- **Exvoto reventado** (Épica): al morir o fundirse, el levantado revienta en cera hirviendo: 120 de daño (pieza: 90-150) y 2 capas de Quemado en 40 px. Tocar a un levantado propio lo revienta a voluntad, sin coste. Sin el aura, tocarlo no hace nada.
- **Velatorio** (Rara): un enemigo a menos de 64 px de un levantado va a por él en vez de a por Elías. Párroco y Monaguillo enemigos no caen en él.

Cadena de penitente, con y sin pieza: ![cadena](assets/F2_3a_cadena_tensa_con_vs_sin_pieza.gif) ![chispa](assets/F2_3a_chispa_tira.png) ![control](assets/R3_cadena_control_sin_pieza.png)

Reventado al fundirse y al tocar: ![fundirse](assets/F2_3b_reventado_fundirse.gif) ![toque](assets/F2_3b_reventado_toque.gif)

Velatorio, con y sin: ![con](assets/F2_3c_velatorio_con.gif) ![sin](assets/F2_3c_velatorio_sin.gif)

## 4. Las legendarias
- **Procesión:** dobla el séquito (tras sumar las líneas), con tope de 8 levantados en la DS.
- **Sello del Desacato:** deja levantar al escalón 3. Sin él, tocar un Párroco o una Súper Monja tambaleantes no encadena.
  - *Párroco:* escudo. Los enemigos a 64 px van a por él, se pone delante de disparos y láser, y ningún milagro enemigo lo atraviesa. Las ondas de campana son de área y no se cortan.
  - *Súper Monja:* embiste al enemigo más cercano. Su aura (64 px) acelera un 50 % a Monjas y Monaguillos levantados; el Monaguillo pasa a su forma araña. La Monja no tiene arte de araña: se marca con velocidad y tinte más oscuro.
- **Don Tomás** (minijefe) no se puede encadenar: su final es su remate.

Procesión, ocho levantados: ![procesion](assets/F2_4a_procesion_ocho.png)

Sin Desacato, el Rayo sale como siempre: ![sin desacato](assets/F2_4c_sin_desacato_rayo.png)

Con Desacato: ![desacato](assets/R5_desacato.gif)

Radio sin y con Desacato: ![radio desacato](assets/R5_4a_radio_charcos_sin_vs_con_desacato.png)

Párroco: ![corta laser](assets/F2_4b_parroco_corta_laser.gif) ![encadenados](assets/F2_4b_parroco_smonja_encadenados.gif)

Súper Monja: ![embiste](assets/F2_4b_smonja_embiste.gif) ![arana](assets/F2_4b_monaguillo_arana_con_vs_sin_smonja.png)

## 5. Sacrificio (2.ª aura de Ejecución, Rara)
`L` sobre un levantado propio a alcance de remate lo despedaza (sin charco) y da un remate ×1,5: 60 % de 30 de vida y 75 % de 37 de maná, más los bonos de remate ×1,5. Si hay un tambaleante a alcance, `L` lo remata a él: tener aliados cerca nunca quita un remate. Sin el aura, `L` no elige levantados.

![sacrificio](assets/F2_5_sacrificio.gif) ![despues](assets/F2_5_despues_con_vs_sin_pieza.png)

## 6. Inventario
Levantar aparece en todos los sitios donde aparecen las otras escuelas, según las dos auditorías: [`auditoria-0.md`](auditoria-0.md) (frente a Glifo y Ejecución) y [`auditoria-1.md`](auditoria-1.md) (frente a todas las demás). Cubre: ficha de cada línea y aura, comparación al arrastrar, Fundir (cera por rareza), botín aleatorio y bolsa con todo desbloqueado.

Fichas de las líneas, las auras y las legendarias:

![sequito](assets/F2_7_linea_sequito.png) ![radio](assets/F2_7_linea_radio.png) ![duracion](assets/F2_7_linea_duracion.png) ![potencia](assets/F2_7_linea_potencia.png)

![penitente](assets/F2_7_aura_cadena_penitente.png) ![velatorio](assets/F2_7_aura_velatorio.png) ![reventado](assets/F2_7_aura_reventado_y_comparacion_al_arrastrar.png) ![sacrificio](assets/F2_7_sacrificio.png)

![procesion](assets/F2_7_legendaria_procesion.png) ![desacato](assets/F2_7_legendaria_desacato.png)

Fundir: ![confirmacion](assets/F2_7_fundir_confirmacion.png) ![cera](assets/F2_7_fundido_cera_32.png)

Reliquia de Potencia y reventado en ficha: ![reliquia](assets/R3_potencia_reliquia.png) ![ficha reventado](assets/R3_reventado_ficha.png)

## 7. Qué se verificó
- Escenarios `levantar2_*`, `levantar3_*`, `levantar5_*` y `levantar_*` en la ROM real, con las capturas y GIF de arriba.
- Tope de la DS (8 levantados): ![tope](assets/F2_6_tope_nueve.png)
- Recarga sin levantar: ![recarga](assets/R5_4c_recarga_sin_levantar.png)
- Tomo puesto desde el arranque y encadenado: ![tomo](assets/F2_9_levantar_tomo_default_encadenado.png) ![sala](assets/F2_9_levantar_tomo_default_sala_con_exvotos.png)
- Hojas de contacto de la ROM completa, la mini ROM y la oclusión: ![completo](assets/F2_9_levantar_completo_hoja.png) ![mini](assets/F2_9_levantar_boot_y_mini_hoja.png) ![oclusion](assets/F2_9_base_oclusion_rayo_hoja.png)
- **Revisión externa de código:** 11 arreglos aplicados y 3 puntos decididos por diseño.

## 8. Qué falta
- Sonido del alzamiento.
- De qué sala sale el tomo (hoy está en la bolsa al empezar).
- Medir el rendimiento en la DS con 8 levantados.
- El tirón de un frame al encadenar con el pad pulsado: hay que sentirlo en la DS.
