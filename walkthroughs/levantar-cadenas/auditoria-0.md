# Auditoria 0: huecos de Levantar frente a Glifo y Ejecucion

Estado de Levantar hoy: tomo + ficha de escuela + hechizo (allies.c) completos; NO existen reliquias de Levantar (ni definicion, ni botin, ni mecanicas con contenido).

| # | Sitio (ruta:linea, simbolo) | Que hace | Glifo/Ejecucion | Levantar lo tiene | Nota |
|---|---|---|---|---|---|
| 1 | include/arpg_inv.h:16 enum ARPG_SCHOOL_*; ARPG_INV_SCHOOLS l.12 | Ids de escuela = pestanas | Si | si | LEVANTAR=3 ya existe |
| 2 | include/arpg_inv.h:25 enum ARPG_SPELL_* | Hechizos del radial | Glifo=1 | si | Levantar=2 nunca se elige en el radial (fila 65) |
| 3 | include/arpg_inv.h:31-37 ARPG_ITEM_* | Tipos de objeto (reliquia, tomo, rayo) | Si | parcial | Solo tomo; no se genera reliquia de Levantar |
| 4 | include/arpg_inv.h:39-52 ARPG_LINE_* (COUNT 12) | Tipos de linea de estadistica | Glifo: RADIUS/WAIT/COST; Ejec: REMATE_HEAL | no | Ninguna linea propia de Levantar (sequito, duracion, potencia, radio, coste) |
| 5 | include/arpg_inv.h:57-76 ARPG_MECH_* (COUNT 19) | Ids de mecanica | Zarza 7, Redil 17, Doble Sello 18, Pira 15 | parcial | LEVANTAR 10, PROCESION 11, OFRENDA 12 declaradas sin contenido (l.68-70) |
| 6 | include/arpg_inv.h ArpgInvItem, ARPG_ITEM_FIXED 0x80 | Estructura de pieza y bit de premio fijo | Si | si | Generico |
| 7 | source/arpg_inv.c:17 s_rarity_name; :66 s_wax_value | Nombres de rareza y cera al fundir por rareza | Si | si | Generico |
| 8 | source/arpg_inv.c:18 s_school_name | Nombre de escuela | Si | si | "Levantar" |
| 9 | source/arpg_inv.c:20 s_mech_name | Nombre por mecanica (indice = id) | Si (Zarza Ardiente, Redil, Pira...) | parcial | Levantar / Paso de Procesion / Ofrenda tienen nombre pero son placeholders |
| 10 | source/arpg_inv.c:25 s_mech_desc | Descripcion por mecanica | Si | parcial | PROCESION dice "Paso lento mientras cargas" (es del Rayo); OFRENDA dice "Letania sellada"; LEVANTAR dice "Liturgia de los caidos" |
| 11 | source/arpg_inv.c:46-53 s_mech_stat_name y s_mech_stat_fmt | Cifra propia del aura en linea aparte | Pira "Explosion"; Zarza/Redil NULL | no | Indices 10-12 = NULL |
| 12 | source/arpg_inv.c:55 s_line_name | Nombre de cada linea | Si | no | Faltan nombres de lineas de Levantar |
| 13 | source/arpg_inv.c:58 s_legendary_name | Nombre legendario por name_id 1..4 | Pira=2, Doble Sello=4 | no | Sin name_id para Levantar |
| 14 | source/arpg_inv.c:68 MECH_COUNT | Cuenta de mecanicas; valida guardado | Si | si | Crece con mecanicas nuevas |
| 15 | source/arpg_inv.c:70-91 InvModDelta | Campos de modificadores que aportan las lineas | Ejec: damage_ejec, range_ejec, burn_ejec, remate_heal | no | Sin campos de Levantar |
| 16 | source/arpg_inv.c:124 arpg_inv_init (valida l.133) | Sanea inventario | Si | si | Usa MECH_COUNT y ARPG_INV_SCHOOLS |
| 17 | source/arpg_inv.c:155 arpg_inv_new_game | Partida nueva: tomo de Levantar en la bolsa (l.159) | Glifo no (viene de la Parroquia) | si | Tomo ya |
| 18 | source/arpg_inv.c:163 arpg_inv_make_tome | Crea tomo por escuela | Si | si | |
| 19 | source/arpg_inv.c:169 arpg_inv_make_reward | Reliquia fija de penitencia (Llama, Redil, Lanza, Pira) | Redil, Pira | no | |
| 20 | source/arpg_inv.c:195 arpg_inv_make_fixed_prize | Premio fijo de cofre (Cilicio, Zarza, Llaga, Redil) | Zarza, Redil | no | Lo usa prize_mech de salas (fila 31) |
| 21 | source/arpg_inv.c:215 add_sample_bag; :311 arpg_inv_unlock_all | Bolsa y equipo de ejemplo de ARPG_ALL_UNLOCKED | Glifo: tomo en spell[1] y Redil+Zarza engarzadas (l.317,335-336); Ejec: Pira 80 y legendaria (l.338-345) | parcial | Tomo de Levantar llega por new_game pero queda en bolsa sin equipar (spell[2] vacio); ninguna reliquia de Levantar equipada |
| 22 | source/arpg_inv.c:434 arpg_inv_socket_count; :439 unlock_level; :444 socket_open (ALL_UNLOCKED l.446) | Engarces por escuela y apertura por nivel | Si | si | Generico (3 engarces) |
| 23 | source/arpg_inv.c:474 socket_accepts; :479 can_equip; :486-510 equip, swap, unequip | Reliquia solo en su escuela | Si | si | Generico |
| 24 | source/arpg_inv.c:523 arpg_inv_equip_tome; :617 unequip_tome | Equipar tomo en spell[1..2] | Glifo, Levantar | si | |
| 25 | source/arpg_inv.c:544 inv_has_item; :555 arpg_inv_has_tome | Busca pieza en bolsa, engarce o hechizo | Si | si | |
| 26 | source/arpg_inv.c:559 arpg_inv_sanitize | Valida guardado cargado (rareza, lineas, mecanica dentro de MECH_COUNT) | Si | si | |
| 27 | source/arpg_inv.c:590 arpg_inv_migrate_glifo; :610 migrate_levantar | Migracion: anade lo que falta | Glifo: tomo + Redil + Zarza | parcial | Levantar solo tomo; llamadas en arpg_progress.c:235-236 |
| 28 | source/arpg_progress.c:12 ARPG_SAVE_VERSION 8; :208-236 | Version y migracion del guardado | Si | si | Lineas y mecanicas nuevas caben sin subir version si el struct no cambia (tamano exacto no confirmado) |
| 29 | source/arpg_progress.c:15-23, :112 ARPG_ALL_UNLOCKED | Variante todo-desbloqueado: llama arpg_inv_unlock_all; guardado _todo.sav | Si | si | Ver fila 21 |
| 30 | include/arpg_progress.h:39-43 ARPG_TIP_*; source/main.c:2929-2937 arpg_tips_tick | Avisos de primera vez (REMATE, RELIQUIA, GLIFO, DORMIR, INVENTARIO) | Glifo: tip "Manten L y toca el Glifo"; Ejec: TIP_REMATE | parcial | Sin ARPG_TIP_LEVANTAR; main.c:2934 solo cambia el texto del tip de remate si hay tomo; tips es uint16 (bits desde 0x20 libres) |
| 31 | source/encounters_act1.c:92,134-157 RoomDef.prize_mech | Premio fijo por sala | Redil, Zarza | no | |
| 32 | source/encounters_act1.c:215 prize_relic; :1885-1895 cofre | Botin aleatorio o fijo; la Parroquia da el tomo de Glifo (l.1891) | Glifo: tomo en Parroquia | no | Sin fuente de reliquias de Levantar |
| 33 | source/encounters_act1.c:1628 g_relic_drop_debug | Buzon de depuracion: 5 piezas (Pecho, Rayo, Ejec, Glifo, tomo Glifo) | Si | no | |
| 34 | source/arpg_inv.c:1143 roll_line_value; :1170 roll_line_for_school | Pools de lineas por escuela y rangos | Ejec: DAMAGE, RANGE, BURN, REMATE_HEAL; Glifo: DAMAGE, RADIUS, WAIT, COST | no | Levantar cae al pool de Rayo |
| 35 | source/arpg_inv.c:1193 arpg_relic_roll_school | Probabilidades de rareza (98 legendaria, 88 epica, 68 rara, 38 poco comun; l.1204-1207), mecanica por escuela y rareza (l.1214-1227), valor de mecanica (l.1234-1247), numero de lineas (l.1263) | Glifo: rara = Redil o Zarza, legendaria = Doble Sello; Ejec: Pira | no | Escuela Levantar se reescribe a RAYO (l.1196-1198) |
| 36 | source/arpg_inv.c:1275 arpg_relic_roll (active_schools de 4) | Elige escuela al azar para el botin | Rayo, Ejec, Pecho, Glifo | no | Pasar a 5 y ajustar el modulo |
| 37 | source/arpg_inv.c:877 default_mech_val; :892 arpg_inv_mechanic_value | Valor por defecto y maximo de mech_val | Pira 75 | no | Sin entradas de Levantar (default 10) |
| 38 | source/arpg_inv.c:905 mechanic_format; :912 mechanic_stat | Texto y cifra de la ficha de pieza | Si | parcial | Genericas; stat NULL para Levantar |
| 39 | source/arpg_inv.c:920-953 line_name, line_is_pct, line_format, line_format_delta | Formato de lineas (porcentaje o puntos) | Si | no | Lineas nuevas necesitan caso |
| 40 | source/arpg_inv.c:955-1000 line_real, line_format_real | Equivalencia real por escuela y linea | Ejec RANGE/DAMAGE; Glifo RADIUS/DAMAGE | no | Sin rama de Levantar |
| 41 | source/arpg_inv.c:1033-1052 glifo_damage_total y afines | Cifras totales de la ficha de escuela | Glifo, Ejec | parcial | lev_sequito, lev_duracion_frames, lev_potencia_pct (include/allies.h:22-25) son constantes, no leen lineas equipadas |
| 42 | source/arpg_inv.c:1053 arpg_inv_sheet, case LEVANTAR l.1081 | Ficha de escuela (Mana, Sequito, Duracion, Potencia) | Glifo l.1073, Ejec l.1065 | si | Hecha, sin lineas que la muevan |
| 43 | source/arpg_inv.c:688 line_add; :743 compute_delta; :762 apply_delta; :794 recalc | Aplica lineas equipadas a g_mods | Ejec: damage_ejec, range_ejec, burn_ejec; Glifo se excluye (l.689) y se lee con arpg_inv_glifo_line (l.673) | no | Levantar necesita su lector (como glifo_line) |
| 44 | source/arpg_inv.c:665 arpg_inv_has_mechanic | Consulta de mecanica en engarces | glifo.c:325-327,678; remate.c:436 (Pira); weapons.c:1444 | parcial | allies.c:94 (OFRENDA) y encounters_act1.c:1247 (LEVANTAR) ya la consultan |
| 45 | source/arpg_inv.c:716 mech_relic_bit | Mecanica a reliquia del roguelike (RELIC_xxx) | Ejec: VIATICO, FLAGELADO; Zarza, Redil y Pira no pasan por aqui | parcial | Solo PROCESION (l.724); sus usos main.c:3390 y weapons.c:1115 son del Rayo |
| 46 | source/arpg_inv.c:643 arpg_inv_has_spell; :656 equipped_spell | Hechizo disponible / equipado | Glifo l.647, 660 | si | l.651, 661 |
| 47 | source/arpg_inv.c:837 arpg_inv_preview_socket | Comparacion antes/despues al arrastrar a un engarce | Si (por ARPG_LINE_xxx) | parcial | Valido para cualquier escuela; el texto depende de la fila 39 |
| 48 | source/arpg_inv.c:629 arpg_inv_wax_value; :634 arpg_inv_scrap | Venta / Fundir: cera por rareza | Si | si | Generico |
| 49 | source/arpg_inv.c:1103 arpg_inv_item_name | Nombre de pieza: tomo por escuela; reliquia por name_id, mecanica o escuela | Hostia de Glifo, Nudillera Votiva | si | Craneo Votivo (l.1118) por defecto |
| 50 | source/inventory.c:35 s_rar_bdr; :39 s_school_col; :286 s_rar_tint | Colores por rareza y por escuela | Si | si | Indice 3 definido |
| 51 | source/inventory.c:463 draw_item_glyph | Icono 24x24 en bolsa y engarce | Glifo: tome_glifo, relic_hostia; Ejec: relic_nudillera | si | s_tome_levantar_24 y s_relic_calavera_24 existen |
| 52 | source/inventory.c:508 floor_art; :856 item_art_slug | Icono, aura y sombra de suelo; slug para herramientas | Si | si | tome_levantar, relic_calavera |
| 53 | source/inventory.c:533 school_defined | Escuela con contenido (si no, "Sin definir") | Si | si | Ya incluye LEVANTAR |
| 54 | source/inventory.c:1212 render_tabs; :1636 s_hdr_icon[4] | Pestanas e iconos de cabecera | "Ejecuc.", "Glifo" | si | "Levant." y g_hud_viril_levantar |
| 55 | source/inventory.c:1302 | Estado del tomo ("Tomo puesto" / "Sin tomo") en Glifo y Levantar | Glifo | si | |
| 56 | source/inventory.c:1585-1600 | Vista de piezas equipadas: auras activas por reliquia con mecanica | Si | parcial | Generica; sin reliquias de Levantar no muestra nada |
| 57 | source/inventory.c:1408-1430; :1707-1745 | Ficha de pieza (nombre, rareza, mecanica, lineas) y texto del tomo (l.1732 "Encadena exvotos tambaleantes") | Glifo: "Engarzala para invocarla con el lapiz" | si | Reliquia de Levantar usa la rama generica |
| 58 | source/inventory.c:1613-1616 in_cmp / ficha | Comparacion de pieza al arrastrar | Si | parcial | Ver fila 47 |
| 59 | source/inventory.c:1802-1805 | Texto de ayuda "Las reliquias se engarzan en un hechizo (Rayo, Ejecucion, Glifo) o en el Pecho" | Si | no | No nombra Levantar |
| 60 | source/inventory.c:766 act_scrap_idx; :1319 "Fundir"; :1555 hint | Boton y flujo de Fundir (Crisol) | Si | si | Generico |
| 61 | source/arpg_campaign.c:24-34, :127-136 | Premios de penitencia (reward_mech) y perdida al morir (no FIXED) | Pira (Denuncia de Sor Leonor) | no | Tomos y FIXED no se pierden |
| 62 | source/pickups.c:132-150 pickups_bank_relics / _death | Recogida y perdida al morir | Si | si | Generico |
| 63 | source/main.c:2381; :3520-3532; source/gameplay.c:115 | Icono del hechizo activo, lanzamiento con lapiz, L largo alterna Rayo/Glifo | Glifo | parcial | Levantar actua con toque (allies_cast, main.c:3520) sin ser hechizo activo |
| 64 | source/main.c:1013-1043 draw_pray; source/glifo.c | Animacion y FX propios de la escuela | Glifo | parcial | Levantar usa exvoto_melt.c, chains.c y main.c:1186 sprite_wax_dead |
| 65 | source/radial.c:32 build_entries | Menu radial: Levantar excluido a proposito | Glifo entra | si (excluido) | |
| 66 | source/upgrades.c:40 s_relic_defs; :129 upgrades_queue_levelup | Cartas de subida de nivel (reliquias del roguelike cada 4 niveles) | No hay carta por escuela | n/a | Las cartas no distinguen escuela; solo RELIC_PROCESION existe (upgrades.h:25) |
| 67 | source/bestiary.c; include/bestiary_exvoto.h | Codice / bestiario | No hay entradas de escuelas | n/a | Codice = enemigos; no confirmado si nitrofiles/bestiary tiene texto de escuelas |
| 68 | tests/test_guardrails.py:10 VFX_FILES | Archivos de efecto vigilados por paleta | glifo.c, exvoto_melt.c | parcial | Efecto nuevo en archivo nuevo debe anadirse (AGENTS.md 5) |
| 69 | scenarios/glifo_*.json, arpg_inv_ficha.json, inventario.json; tools/glifo_rune/gen_scenarios.py | Escenarios de la escuela | Glifo | parcial | scenarios/levantar_{base,boot,boot_mini,completo,oclusion,tomo}.json cubren tomo y hechizo; ninguno cubre reliquias |
| 70 | source/encounters_act1.c:1247 room_art_prepare_current | Carga de arte al tener tomo o mecanica Levantar (CG_EXVOTO) | Glifo no lo necesita | si | |
