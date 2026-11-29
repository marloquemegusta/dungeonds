# Auditoría 1: Levantar frente a las otras escuelas

Alcance: source/, include/, tools/, scenarios/, .ds-game-dev/project.json, rama feat/levantar-cadenas. Solo lectura. Rutas relativas a la raíz del worktree. «Demás» = Rayo, Ejecución, Glifo, Pecho.

| # | Sitio (ruta:línea, símbolo) | Qué hace | ¿Las demás escuelas? | ¿Levantar? | Nota |
|---|---|---|---|---|---|
| 1 | include/arpg_inv.h:17-21 ARPG_SCHOOL_* | Enum de escuelas (= pestañas) | 5 ids | sí | Orden estable desde el primer commit del inventario: no hay migración de guardado |
| 2 | include/arpg_inv.h:12-13 ARPG_INV_SCHOOLS, ARPG_INV_SOCKETS | Tamaño de socket[5][3] | sí | sí | |
| 3 | include/arpg_inv.h:25 ARPG_SPELL_* | Ids de milagro del radial | Rayo, Glifo | sí (id 2) | Ejecución y Pecho no tienen milagro (n-a) |
| 4 | include/arpg_inv.h:40-56 ARPG_LINE_* | Líneas de estadística | 12 líneas | sí (4 nuevas, ids 12-15) | Añadidas al final: guardados viejos válidos. Comentarios de las líneas 52 y 54 con bytes Latin-1: el .h ya no es UTF-8 válido (solo comentario) |
| 5 | include/arpg_inv.h:61-85 ARPG_MECH_*, ARPG_MECH_COUNT | Ids de mecánica | sí | sí (11, 12, 19-22) | ARPG_MECH_COUNT no lo usa nadie; el límite real es MECH_COUNT (arpg_inv.c:57) derivado de s_mech_name |
| 6 | include/arpg_inv.h:72 ARPG_MECH_LEVANTAR, :62 ARPG_MECH_GLIFO | Ids «sin contenido» | nodo 0 Glifo | parcial | MECH_LEVANTAR solo se lee en encounters_act1.c:1247 y nunca se genera: rama muerta (el tomo ya cubre la condición) |
| 7 | source/arpg_inv.c:17 s_rarity_name | Nombres de rareza | n-a (agnóstico) | n-a | |
| 8 | source/arpg_inv.c:18 s_school_name | Nombre de escuela | 5 | sí | |
| 9 | source/arpg_inv.c:20 s_mech_name | Nombre de mecánica por id | 23 | sí (19-22, 11, 12) | |
| 10 | source/arpg_inv.c:26 s_mech_desc | Texto de ayuda de mecánica | 23 | sí | Sin static_assert que ate su longitud a MECH_COUNT: si una tabla queda corta, lectura fuera de rango |
| 11 | source/arpg_inv.c:~50-58 s_mech_stat_name, s_mech_stat_fmt | Cifra propia del aura | 23 | sí | Levantar solo muestra cifra en Cadena (19) y Reventado (12); Velatorio, Desacato, Procesión, Sacrificio, sin cifra |
| 12 | source/arpg_inv.c:60 s_line_name[ARPG_LINE_COUNT] | Nombre de línea | 16 | sí | «Séquito», «Radio», «Duración», «Potencia». «Radio» repetido con Glifo (mismo nombre, otra unidad) |
| 13 | source/arpg_inv.c:64 s_legendary_name | Nombres propios (name_id) 1-6 | 1-4 | sí (5 Cirio de la Procesión, 6 Sello del Desacato) | inventory.c:585 card_item_name solo abrevia name_id==1; los nombres nuevos largos dependen de text_wrapped |
| 14 | source/arpg_inv.c:73 s_wax_value | Cera por rareza | agnóstico | n-a | |
| 15 | source/arpg_inv.c:~76 InvModDelta | Delta de g_mods | Rayo, Ejec, Pecho | n-a | Glifo y Levantar no pasan por g_mods (se leen con arpg_inv_glifo_line / lev_line) |
| 16 | source/arpg_inv.c:697 line_add | Aplica línea a g_mods | Rayo, Ejec, Pecho | n-a | school==GLIFO o LEVANTAR salen antes: Levantar tratado igual que Glifo |
| 17 | source/arpg_inv.c:725 mech_relic_bit | Mecánica a RELIC_* del roguelike | Rayo, Ejec, Pecho (9 casos) | no (por diseño) | Glifo tampoco. Los Levantar se consultan con arpg_inv_has_mechanic/mechanic_value (lev_auras.c:193-227, lev_tier3.c:38,203). UPG_RELIC_COUNT = 10, no se ve afectado |
| 18 | source/arpg_inv.c:883 default_mech_val | Cifra por defecto de la mecánica | Lanza, Llama, Auto de Fe, Cilicio, Pira, Llaga | parcial | Cadena (20) y Reventado (120) sí; Procesión, Velatorio, Desacato, Sacrificio caen en 10 (no se muestra ni se usa) |
| 19 | source/arpg_inv.c:~898 arpg_inv_mechanic_value | Máximo de cifra entre engarces | todas | sí | Recorre las 5 escuelas; Sacrificio vive en Ejecución |
| 20 | source/arpg_inv.c:933 arpg_inv_line_is_pct | Qué líneas llevan «%» | 9 | parcial | Falta LEV_POTENCIA: la ficha la muestra en % (arpg_inv.c:1103) pero la reliquia y la comparación la muestran como «pts» (line_suffix, :952) |
| 21 | source/arpg_inv.c:952 line_suffix | Sufijo de unidad | sí | sí | Séquito sin unidad, Radio «px», Duración «%» |
| 22 | source/arpg_inv.c:970 line_real | Valor real entre paréntesis | Rayo, Ejec, Glifo | parcial | Solo LEV_DURACION. Séquito, Radio y Potencia sin valor real (la ficha ya da base y total) |
| 23 | source/arpg_inv.c:1084 arpg_inv_sheet | Ficha de escuela (pantalla superior) | Rayo, Ejec, Glifo, Pecho | sí | Maná, Séquito, Duración, Potencia, Radio |
| 24 | source/arpg_inv.c:1119 arpg_inv_item_name | Nombre del objeto (tomo, legendaria, genérico) | tomo Glifo; genéricos por escuela | sí | «Tomo de Levantar», «Cráneo Votivo». Ejecución y Pecho no tienen tomo (n-a) |
| 25 | source/arpg_inv.c:1164 s_line_range | Rango base por línea | 12 | sí (4 filas) | Tamaño por ARPG_LINE_COUNT: correcto |
| 26 | source/arpg_inv.c:1168 roll_line_value | Valor de línea por nivel y rareza | sí | sí (rama propia, sin escalar por nivel) | |
| 27 | source/arpg_inv.c:1185 roll_line_for_school | Pool de 4 líneas por escuela | 4 pools | sí (lev_lines) | |
| 28 | source/arpg_inv.c:1210 arpg_relic_roll_school (rarezas y umbrales) | Rareza por tirada y profundidad | agnóstico | n-a | |
| 29 | source/arpg_inv.c:1228-1250 arpg_relic_roll_school (mecánica por rareza) | Legendaria / Épica / Rara | sí | sí | Rara: Cadena o Velatorio; Épica: Reventado; Legendaria: Procesión o Desacato. Sacrificio solo sale en Ejecución Rara |
| 30 | source/arpg_inv.c:1255 arpg_relic_roll_school (rango de mech_val) | switch por mecánica | 8 casos | parcial | Cadena (15-30) y Reventado (90-150) sí; resto cae en base 10, escalado por nivel y tope 5-250 (sin efecto: nadie lee el valor) |
| 31 | source/arpg_inv.c:1300 arpg_relic_roll | Elige escuela al azar para botín | active_schools[5] | sí | 20 % cada escuela: Levantar entra en todo el botín normal, cofres y jefes |
| 32 | source/pickups.c:176-199 pickups_drop_enemy_loot | Probabilidad y rareza mínima por enemigo | agnóstico | n-a | Usa arpg_relic_roll |
| 33 | source/encounters_act1.c:216 prize_relic | Premio de élite/jefe por tirada | agnóstico | n-a | Legendaria directa a bolsa/alijo |
| 34 | source/encounters_act1.c:1899-1900 cofres de sala | Premio de cofre: fijo o tirada | tirada | sí | Levantar entra por la tirada |
| 35 | source/arpg_inv.c:201 arpg_inv_make_fixed_prize | Premio fijo de sala (Cilicio, Zarza, Llaga, Redil) | Pecho, Glifo | no | Ninguna sala da una pieza fija de Levantar; encounters_act1.c:134-157 usan solo CILICIO, REDIL, ZARZA, LLAGA |
| 36 | source/arpg_inv.c:177 arpg_inv_make_reward + source/arpg_campaign.c:24-36 s_quest | Premio fijo de penitencia | Rayo (Llama, Lanza), Ejec (Pira) | no | Las 4 penitencias dan Llama, Lanza, Pira y nada; ninguna da Levantar. make_reward tampoco tiene rama Levantar (ni Sacrificio) |
| 37 | source/encounters_act1.c:1902-1905 | Tomo de Glifo en el cofre de la capilla | Glifo | no | El tomo de Levantar se da en partida nueva (arpg_inv.c:163-168) y por migración, no en una sala. Decisión de diseño pendiente de confirmar |
| 38 | source/arpg_inv.c:163 arpg_inv_new_game | Partida nueva | Rayo equipado | sí | Tomo de Levantar en la bolsa («de momento» según el comentario) |
| 39 | source/arpg_inv.c:171 arpg_inv_make_tome | Crea tomo de una escuela | genérico | sí | El comentario de arpg_inv.h:119 solo cita Glifo |
| 40 | source/arpg_inv.c:314-360 arpg_inv_unlock_all (ARPG_ALL_UNLOCKED) | Variante de prueba todo desbloqueado | engarza Rayo, Glifo, Ejec, Pecho; tomo Glifo equipado | parcial | Tomo y reliquias de Levantar solo en la bolsa (a propósito, comentario :233-236). Comentario de :313 aún dice «Rayo/Ejecución/Pecho». Bolsa llena (16/16) |
| 41 | source/arpg_inv.c:232-311 add_sample_bag | Bolsa de ejemplo | Rayo, Ejec, Pecho | sí | Una pieza por línea y por aura Levantar |
| 42 | source/arpg_inv.c:444 arpg_inv_socket_count, :454 arpg_inv_socket_open | Engarces abiertos por nivel; Pecho 2 | sí | sí | Levantar 3 engarces, nivel como el resto |
| 43 | source/arpg_inv.c:478 socket_accepts y equip/swap/unequip | Una reliquia solo en su escuela | sí | sí | |
| 44 | source/arpg_inv.c:508-560 arpg_inv_equip_tome / arpg_inv_unequip_tome / arpg_inv_has_tome | Tomos en huecos 1-2 | Glifo | sí | Sin distinguir escuela |
| 45 | source/arpg_inv.c:650 arpg_inv_has_spell y :666 arpg_inv_equipped_spell | Milagro activo por tomo | Glifo | sí | Un if copiado por escuela, no tabla: una escuela nueva exige tocar ambos |
| 46 | source/arpg_inv.c:672 arpg_inv_has_mechanic | Aura equipada en cualquier escuela | todas | sí | |
| 47 | source/arpg_inv.c:680 arpg_inv_glifo_line / :1311 lev_line | Suma de líneas de la escuela | Glifo | sí | Dos copias casi idénticas, no una función genérica |
| 48 | source/arpg_inv.c:1322-1334 lev_potencia_pct, lev_sequito, lev_duracion_frames, lev_radio_px | Valores con tope | n-a | sí | Topes LEV_MAX, 100 %, 64 px (allies.h) |
| 49 | source/arpg_inv.c:846 arpg_inv_preview_socket (ArpgInvPreview) | Antes/después al engarzar | todas | sí | Arrays por ARPG_LINE_COUNT |
| 50 | source/arpg_inv.c:567 arpg_inv_sanitize y :140 arpg_inv_init | Limpia objetos con school, rareza, mech o línea fuera de rango | todas | sí | Valida contra MECH_COUNT y ARPG_LINE_COUNT, así que acepta los ids nuevos; no valida mech contra escuela |
| 51 | source/arpg_inv.c:598 arpg_inv_migrate_glifo, :618 arpg_inv_migrate_levantar | Reparan guardado viejo | Glifo (tomo + Redil + Zarza, solo v3) | sí | Levantar: solo el tomo; no se reparte ninguna reliquia |
| 52 | source/arpg_progress.c:12 ARPG_SAVE_VERSION, :228-236 arpg_progress_load | Versión y carga | n-a | sí | Sin subir versión: ids nuevos añadidos al final, sanitize + migrate_levantar en la carga |
| 53 | source/arpg_progress.c:15-25, :111-115 ARPG_ALL_UNLOCKED | Guardado de prueba separado | n-a | sí | Mismo guardado dungeonds_arpg_todo.sav |
| 54 | include/arpg_progress.h:39-44 ARPG_TIP_* | Avisos de primera vez | REMATE, RELIQUIA, GLIFO, DORMIR, INVENTARIO | sí (ARPG_TIP_LEVANTAR) | Solo un aviso (primer tambaleante con el tomo) en main.c:2936-2950; no hay aviso de primera pieza/aura de Levantar |
| 55 | source/inventory.c:35-42 s_rar_bdr, s_school_col | Color por rareza y por escuela | 5 | sí | s_school_col de Levantar solo se usa si no hay sprite |
| 56 | source/inventory.c:286 s_rar_tint (y :1516) | Tinte por rareza | agnóstico | n-a | |
| 57 | source/inventory.c:459 draw_item_glyph | Icono 24x24 en bolsa y engarce | todas las escuelas, tomos Rayo/Glifo/Levantar | sí | s_tome_levantar_24, s_relic_calavera_24 |
| 58 | source/inventory.c:508 floor_art | Icono, aura y sombra en el suelo | idem | sí | tome_levantar_*, relic_calavera_* en inv_item_floor_art.h:227-433 |
| 59 | source/inventory.c:853 item_spin_slug + nitrofiles/items/*.bin | Modelo giratorio | idem | sí | Existen tome_levantar.bin y relic_calavera.bin |
| 60 | source/inventory.c:533 school_defined | Pestañas definidas | 5 | sí | |
| 61 | source/inventory.c:1213 render_tabs (s_tab_lbl) | Rótulos de pestañas «Levant.» | 5 | sí | Marca dorada de «tomo puesto» (tome_equipped) vale para Levantar |
| 62 | source/inventory.c:1635 inventory_render_top (s_hdr_icon[4], s_hdr_names) | Icono y nombre de la cabecera | 4 iconos; Pecho con rombo | sí | g_hud_viril_levantar existe (arpg_hud_gfx.c:204) |
| 63 | source/inventory.c:1303-1306 | Rótulo «Tomo puesto / Sin tomo» | Glifo | sí | |
| 64 | source/inventory.c:1544 draw_hint | Ayuda de botones | agnóstica | n-a | |
| 65 | source/inventory.c:1732-1733 | Texto del tomo «Plegaria grabada» | Glifo: «Engárzala para invocarla con el lápiz» | sí | Texto propio de Levantar; el de Glifo es el genérico |
| 66 | source/inventory.c:1423-1445 render_card_header_and_mech, :1737-1765 ficha de pieza | Aura, descripción, cifra, líneas | todas | sí | Reutiliza s_mech_desc y line_format_real |
| 67 | source/inventory.c:1456-1500 render_top_comparison | Comparación en mano vs engarce | todas | sí | Recorre ARPG_LINE_COUNT; con más de 2 diferencias lista compacta |
| 68 | source/inventory.c:1583-1603 vista de piezas equipadas («Auras activas») | Nombres de piezas con mecánica | todas | sí | |
| 69 | source/inventory.c:1195 s_tip_card y :1798 texto «Reliquias» | Ficha de primera vez del inventario | cita Rayo, Ejecución, Glifo, Levantar | sí | Menciona Levantar |
| 70 | source/inventory.c:766 act_scrap_idx, :1319 «Fundir», source/arpg_inv.c arpg_inv_scrap | Fundir por rareza | agnóstico | n-a | No hay venta en el juego |
| 71 | source/arpg_inv.c:~395-440 arpg_inv_stash_* (alijo) | Alijo del arcón | agnóstico (solo reliquias) | n-a | El tomo no entra |
| 72 | source/pickups.c:393 rar_col y :400 | Color de la gema por rareza | agnóstico | n-a | |
| 73 | source/pickups.c:282, :315 toast de engarzar | Aviso tras la primera pieza | agnóstico | n-a | |
| 74 | source/encounters_act1.c:1247 | Carga de CG_EXVOTO si hay tomo Levantar | Glifo: no hay equivalente | sí | Depende de arpg_inv_has_spell, no de MECH_LEVANTAR (ver fila 6) |
| 75 | source/encounters_act1.c:1630-1650 buzón de depuración g_relic_drop_debug | 5 piezas en fila + 1 épica de Levantar | Pecho, Rayo, Ejec, Glifo reliquia, tomo Glifo | parcial | Solo una épica de Levantar; sin tomo de Levantar ni otras rarezas de Levantar |
| 76 | source/radial.c:32, :44 spell_icon | Radial de milagros | Rayo, Glifo | n-a (por diseño) | Levantar excluido del radial (DESIGN-ARPG sección 13) |
| 77 | source/gameplay.c:117 arpg_on_l_hold, main.c:2386 | L largo cambia Rayo/Glifo; icono HUD | Glifo | n-a (por diseño) | Levantar actúa con el lápiz, no es hechizo activo |
| 78 | source/arpg_hud_gfx.c:204 g_hud_viril_levantar | Icono de cabecera | sí | sí | Solo inventario; el HUD y el radial usan viril_rayo o viril_glifo |
| 79 | source/levelup_cards.c, include/levelup_cards.h | Cartas de nivel | n-a | n-a | Sin referencias a escuelas, solo 3 imágenes |
| 80 | source/bestiary.c:41-90 | Códice / bestiario | por enemigo | n-a | Entradas de enemigos, ninguna de escuelas. La del Exvoto no menciona que se alza como aliado |
| 81 | source/remate_test.c:164-167 estado de depuración (bag_mech 24, bag_line 16, eq_*) | Telemetría de escenarios | n-a | parcial | 24 >= MECH_COUNT 23 y 16 = LINE_COUNT 16: sin margen en líneas, una línea nueva se ignora sin avisar (comparación con 16 en :256) |
| 82 | source/remate_test.c:195-237 comandos 1-6 | Equipar/vaciar/hueco 0 por mecánica y línea | n-a | sí | Cubre ARPG_SCHOOL_LEVANTAR y Ejecución |
| 83 | .ds-game-dev/project.json:57, :99-109 variantes arpg-todo, levantar-prueba | Variantes con ARPG_ALL_UNLOCKED | n-a | sí | |
| 84 | scenarios/arpg_inv_*.json, inventario.json | Escenarios de inventario | Rayo, Ejec, Pecho (arpg_inv_ui_check, arpg_inv_ficha), Glifo (arpg_inv_ficha :156) | parcial | Solo levantar2_inventario.json y levantar_tomo.json miran Levantar; arpg_inv_ficha no incluye su ficha |
| 85 | scenarios/glifo_*.json, scenarios/levantar*.json | Escenarios por escuela | Glifo (13) | sí | Uno por aura (cadena, velatorio, desacato, sacrificio, procesión, reventado) y por línea |
| 86 | tools/inventory_mockups.py:9 SCH | Mockups de inventario | rayo, fuego, veneno, levantar, pecho | parcial | Mockup antiguo (escuelas fuego y veneno, sin Glifo ni Ejecución); no es evidencia |
| 87 | tools/render_item_spin.py:65-80 | Genera los .bin de giro | Glifo (hostia, tomo) | sí | Tomo de Levantar sí; la calavera no la he visto en este script |
| 88 | tests/ (hostTests) | Pruebas de lógica del inventario | ninguna importa arpg_inv | no | Ningún test de host comprueba reliquia a mecánica ni tablas (las demás escuelas tampoco) |

## No verificado
- Si relic_calavera.bin se genera en render_item_spin.py (solo confirmo que el .bin existe).
- Lore y ayuda de las piezas Levantar en LORE.md (fuera del alcance de código).
- Filas 18 y 30: «sin efecto» asume que nadie lee mech_val de Procesión, Velatorio, Desacato y Sacrificio (comprobado solo con rg de arpg_inv_mechanic_value).
- Los números de línea marcados con ~ son aproximados.
