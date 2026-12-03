# Lote 02 de lore: gente nueva

Escritos contra `LORE.md`. Entrada directa del generador (`codice-lore-video`, `render_guiones.py`), con el mismo formato que `lote-01.md` (sección «Cómo se lee cada guion»; no se repite aquí).

> **Guiones preliminares.** Salvo los marcados como cerrados, son una primera idea. Cada uno se reescribe en detalle el día que le toca y, al publicarlo, queda aquí tal cual se renderizó.
>
> **Cerrados:** 01 (Los Bebés), 02 (Gaspar), 03 (Don Tomás), 04 (Martín Arce), 05 (La Columna de Lázaro) y 06 (Tadeo, el herrero), publicados abajo tal cual se renderizaron.

**Lo que trae este lote:** personas que el lore ya nombraba sin vídeo propio (Martín, Gaspar, Tadeo, la Columna) y las dos figuras nuevas de `LORE.md` (los Bebés y don Tomás, el Párroco). Anselmo queda fuera hasta decidir qué fue de él (`LORE.md` §9).

## Calendario

Regla del lote 01: nunca el mismo personaje en pantalla dos días seguidos.

| Día | Vídeo | En pantalla | Pregunta final | Pendiente |
| :--- | :--- | :--- | :--- | :--- |
| 1 | 01 Los Bebés | Bebés y Remedios | ¿Merecía un nombre quien no llegó a bautizarse? | — |
| 2 | 02 Gaspar | El Ojo | ¿Juzgar sin mirar es justicia? | — |
| 3 | 03 Don Tomás | Párroco y monaguillos | ¿Habrías abierto la puerta? | — |
| 4 | 04 Martín Arce | Corazón Abierto | ¿Fue el más afortunado de la Columna… o el más castigado? | — |
| 5 | 05 La Columna de Lázaro | Abanderado, el Ojo, procesión de exvotos | ¿Cruzados… o verdugos? | — |
| 6 | 06 Tadeo, el herrero | Cireneo | ¿Es culpable el que clava por orden? | — |
| 7 | 07 Íñigo y Tomás | Abanderado, Párroco y monaguillos | ¿Se puede perdonar al que calló? | — |
| 8 | 08 Elías y las bodas de la capilla | Corazón Abierto; Jimena y Aldonza | ¿Mal sacerdote… o el único bueno? | — |
| 9 | 09 Sor Leonor, la Súper Monja | Súper Monja; monjas de cera y monaguillos poseídos a su alrededor | ¿Poseída… o libre? | — |
| 10 | 10 Inés y Bartolomé | Cireneo y la monja de cera (Inés) | ¿Habrías escondido al hombre por el que murió tu hijo? | — |

**Material nuevo:** `exvoto_bebe` y `exvoto_parroco` (andar, rezar de pie, rezar de rodillas, levantarse; el Párroco también corre) en `assets/models/characters/`. Ninguno tiene la zancada medida: con ellos, planos quietos o andando en el sitio; los trayectos, solo con el exvoto.

## Voces
- Narrador: 5egO01tkUjEzu7xSSE8M
- Elías: AZSMzFaZsuZZS1Qsqytv
- Remedios: BFUc9BU4Tlk58ZBkwuS3
- Bartolomé: archivo:assets/videos/voces/bartolome_tadeo_cita.mp3
- Íñigo: iHCoxvyy4J2mUw5uRJED
- Gaspar: rC1yBQViNSR6g3kqT94H
- Monaguillos: PJca6lR0NZwKiJY56HrR
- Martín: b3pxCaASmiYnfI28HI7s
- Tomás: archivo:assets/videos/voces/tomas_cita.mp3
- Inés: archivo:assets/videos/voces/ines_esconder_cita.mp3
- Leonor: pCiVQwaEUl8YwVxKhOCd


---

## 01 · CÓDICE · II — LOS BEBÉS
Estilo: A
### Parte 1 · exvoto_bebe_rezar · cortes
- [cerca · S · vela delante] En Valdenoche hubo niños que nunca tuvieron nombre.
- [S · vela izq · vela der] Fueron los años del hambre. Muchos murieron antes de llegar a la pila.
- [cerca · S · vela apagada delante] Sin bautismo, la Iglesia no les dio nombre (pausa 0.6) ni tierra sagrada. Los enterraron fuera del camposanto, junto al camino.
### Parte 2 · exvoto_rezar · cortes
- [SE · vela delante] Sus madres fueron a ver a Remedios, la cerera.
- [cerca · S · vela izq · vela der] Y Remedios les hizo uno de cera por cada niño. Para que tuvieran un sitio en la iglesia.
### Parte 3 · exvoto_levantarse · cortes · una vez
- [S · vela izq · vela der] Cuando el Tribunal la condenó, Remedios se volvió cera. Y se levantó.
### Parte 4 · exvoto_walk + exvoto_bebe_gatear · cortes
- [S] Y los niños de cera fueron tras ella.
- [S · multitud 9 · solemne] Desde entonces suben nave arriba, en su procesión. Ella no ha vuelto a quedarse sola. Ellos tampoco.
### Parte 5 · exvoto_bebe_gatear · cortes
> [S · vela delante] Remedios: «No les dieron nombre. (pausa 0.6) Yo les di cera.»
> Pregunta: «¿Merecía un nombre quien no llegó a bautizarse?»

**Notas del 01:**
- Enlaza con el 02 del lote 01 (Remedios): explica qué eran «las figuras que había hecho».
- Los Bebés gatean (`exvoto_bebe_gatear`, `walkthroughs/bebe-gatear/`), nunca andan erguidos. Falta comprobar en el render que `multitud` mezcla bien el exvoto con el Bebé, que es más pequeño.

## 02 · CÓDICE · IV — GASPAR
### Parte 1 · ojo_look · cortes · lento 2
- [cerca · entero · S] Gaspar Valcárcel se arrancó los ojos para no volver a perdonar.
- [SE] Era el Gran Inquisidor del Tribunal de la Luz. Juzgaba en la Sacristía de los Faroles.
- [S · vela apagada delante] La primera a la que juzgó fue Remedios, la cerera.
- [cerca · S] La miró a la cara. Vio a quien repartía el pan de los diezmos entre los pobres. (pausa 0.6) Y dudó.
### Parte 2 · ojo_walk · cortes · lento 2
- [negro] Firmó la condena igual. Esa noche se arrancó los ojos, para que no volviera a pasar.
- [cerca · entero · S] Decidió que la mirada humana era propensa al perdón. Y alzó un farol en su lugar.
- [SW] Sus inquisidores hicieron lo mismo.
### Parte 3 · ojo_sentence · S · lento 1.5
- Desde entonces firmó todas las condenas: Lope, Leonor, Simón, los monaguillos. El farol no ha absuelto a nadie.
### Parte 4 · ojo_look · cortes · lento 2
> [cerca · entero · S] Gaspar: «Los ojos se apiadan. (pausa 0.8) La luz, no.»
> Pregunta: «¿Juzgar sin mirar es justicia?»

## 03 · CÓDICE · II — DON TOMÁS
### Parte 1 · exvoto_parroco_guardia · cortes
- [cerca · entero · S] Don Tomás Ayuso se plantó en la puerta de su iglesia. (pausa 0.5) Todavía no se ha apartado.
### Parte 2 · exvoto_parroco_rezar · cortes
- [SE · vela izq · vela der] Era el cura de Valdenoche desde antes de la Catedral. Bautizó a medio pueblo.
- [S] Los monaguillos del coro eran muchachos de su parroquia. Los vio crecer.
### Parte 3 · monaguillo_walk · cortes
- [S · multitud 9 · solemne] Los que se negaron al padre Anselmo contaron lo que les hacía.
- [N · multitud 9 · solemne] El Tribunal no fue a por él. (pausa 0.4) Fue a por ellos.
### Parte 4 · exvoto_parroco_guardia · cortes
- [cerca · entero · S] Don Tomás cerró la puerta, se puso delante, y no los entregó.
- [SW] Lo sacaron a rastras. Gaspar firmó su condena por desacato.
### Parte 5 · exvoto_parroco_rodillas · cortes
- [cerca · S · vela delante] En la Catedral pidió una sola cosa: que nada pudiera alcanzar a sus muchachos a través de él.
- [S · vela izq · vela der] Le fue concedido. (pausa 0.5) Ningún milagro le atraviesa.
### Parte 6 · exvoto_parroco_guardia · cortes
> [cerca · entero · S] Tomás: «Por esta puerta no pasáis.»
> Pregunta: «¿Habrías abierto la puerta?»

**Notas del 03:**
- Enlaza con el 09 del lote 01 (Los Monaguillos) y con el 02 de este lote (Gaspar firmó todas las condenas). Prepara el 07 (Tomás frente a Íñigo).
- Planos quietos o en el sitio: el Párroco no tiene la zancada medida. Animaciones: `exvoto_parroco_guardia`, `_rezar`, `_rodillas` (de `tools/characters/build_exvoto_parroco_video.py`) y `monaguillo_walk`.
- Voz de Tomás: muestras en `assets/videos/voces/tomas_muestra{1,2,3}.mp3` (ids en `tomas_design_ids.json`); elegida la 2 (2026-11-28), recortada a `tomas_cita.mp3` (1,6 s) y usada con `archivo:`.

## 04 · CÓDICE · I — MARTÍN ARCE
### Parte 1 · corazon_walk · cortes
- [cerca · S] De toda la Columna de Lázaro, solo un hombre pudo morir.
- [SE] Se llamaba Martín Arce. Hijo de Inés, soldado, y el hombre al que amaba Bartolomé, el Liebre.
- [S] La noche de la Quiebra se quedó atrás para cubrir su huida. Murió en brazos del capellán Elías.
- [SW] Y Dios le dio a Elías su corazón.
- [N] Los caídos de la Columna se levantaron y siguieron marchando. Martín no: lo que le habría levantado late en otro pecho.
- [cerca · entero · S] No tiene exvoto ni sepultura. En el estandarte de Íñigo, su mortaja va cosida, vacía.
- [S] Lo que queda de él se reparte entre los que le quisieron. Su madre sigue su latido. Bartolomé carga una cruz. Elías lleva su corazón.
- [cerca · S] De todos ellos, es el único que descansa.
> [cerca · S] Martín: «Morir fue lo fácil. (pausa 0.5) Lo difícil os lo dejé a vosotros.»
> Pregunta: «¿Fue el más afortunado de la Columna… o el más castigado?»

## 05 · CÓDICE · V — LA COLUMNA DE LÁZARO
Estilo: A
### Parte 1 · abanderado_solo · cortes · lento 1.5
- [cerca · S] A los hombres de Valdenoche los mandaron a la Catedral a matar a sus propios vecinos.
- [SE · altar lejos · medio] La Iglesia lo llamó cruzada. Y a ellos, la Columna de Lázaro, con el capitán Íñigo Albar al frente.
### Parte 2 · ojo_look · cortes
- [cerca · S] Con ellos subían los inquisidores del Tribunal, para que ninguno dudara.
### Parte 3 · exvoto_walk + exvoto_walk_b · cortes
- [S · multitud 9 · solemne] Entre ellos y el Altar estaban los condenados: la cerera, los monaguillos, las madres que rezaban por sus hijos.
- [S · multitud 9 · solemne · sigue] Eran sus hermanas, sus vecinos. El Tribunal los llamó herejes. Y la Columna disparó.
### Parte 4 · abanderado_solo · cortes · lento 1.5
- [SW] Una noche les ordenaron abrir fuego sobre una procesión. Bartolomé bajó el fusil, y el frente se rompió.
- [S] Los que cayeron dentro no murieron. Se levantaron, y siguieron marchando.
### Parte 5 · abanderado_solo + monaguillo_walk · cortes · lento 1.5
- [N · multitud 9 · solemne] Nadie ha dado la cruzada por terminada. Así que nadie puede parar.
### Parte 6 · abanderado_solo · cortes · lento 1.5
- [cerca · S] Llevan el nombre del que resucitó. Todavía no saben si fue una promesa… o una sentencia.
> [cerca · S] Íñigo: «Nadie se retira. (pausa 0.5) Nadie puede.»
> Pregunta: «¿Cruzados… o verdugos?»

## 06 · CÓDICE · III — TADEO, EL HERRERO
### Parte 1 · cireneo_walk · cortes
- [cerca · entero · S] La cruz que Bartolomé lleva a la espalda se la clavó un amigo.
- [cerca · entero · SE] Tadeo, el herrero de la Columna de Lázaro. Le conocía desde que era un crío.
### Parte 2 · cireneo_sincruz_triste · cortes
- [cerca · entero · SW] Cuando sacaron al Liebre de casa de Inés, Gaspar Valcárcel firmó la orden. Y mandó llamar al herrero.
- [cerca · entero · S] Bartolomé no le suplicó. Solo le pidió que no le temblara el pulso.
### Parte 3 · cireneo_walk · cortes
- [negro · sfx assets/videos/sfx/martillo_clavo.wav fin] No le tembló.
- [cerca · entero · N] A Bartolomé le condenaron a la Catedral. A Tadeo, no. Había obedecido.
- [cerca · entero · S] Es el único de esta historia que sigue fuera. En Valdenoche, su fragua está fría desde aquella noche.
- [cerca · entero · SW] No ha vuelto a tocar un clavo.
> [cerca · entero · S] Bartolomé: «Yo le perdoné. Él no se perdona.»
> Pregunta: «¿Es culpable el que clava por orden?»

## 07 · CÓDICE · V — ÍÑIGO Y TOMÁS
Estilo: A
### Parte 1 · abanderado_solo · cortes · lento 1.5
- [cerca · S] El mismo Tribunal llamó a dos puertas de Valdenoche. Un hombre calló. El otro se plantó.
- [SE · altar lejos · medio] Íñigo Albar era capitán de la Columna de Lázaro. Cuando vinieron a por Lope, el hombre al que amaba, tenía rango para plantarles cara.
- [SW] No se atrevió. Calló para conservar el mando, y Lope ardió en la plaza.
### Parte 2 · exvoto_parroco_guardia · cortes
- [cerca · entero · S] Don Tomás Ayuso no tenía mando. Solo una parroquia vieja y los muchachos del coro.
- [SW] Cuando el Tribunal fue a por ellos, cerró la puerta de su iglesia y se puso delante.
- [cerca · entero · S] Lo sacaron a rastras y Gaspar lo condenó. No entregó a ninguno.
### Parte 3 · abanderado_solo + monaguillo_walk · cortes · lento 1.5
- [N · multitud 9 · solemne] En la Catedral, esos muchachos encontraron a quién seguir: el estandarte de Íñigo.
### Parte 4 · abanderado_solo + exvoto_parroco_guardia · cortes · lento 1.5
- [cerca · A SE · B SW] Y donde van ellos, va don Tomás.
- [cerca · A SE · B SW] Así que el que se plantó marcha hoy detrás del que calló.
- [cerca · A SE · B SW] Íñigo da órdenes a toda la Columna. A él, nunca.
### Parte 5 · abanderado_solo · cortes · lento 1.5
- [cerca · S] Y junto al asta, donde aprieta la mano, lleva cosida la mortaja de Lope.
> [cerca · S] Íñigo: «Tú no callaste. (pausa 0.5) Yo sí.»
> Pregunta: «¿Se puede perdonar al que calló?»

**Notas del 07:**
- Cabecera de una línea («ÍÑIGO Y TOMÁS»): con la de dos líneas («EL QUE CALLÓ Y / EL QUE SE PLANTÓ») el zoom metía las manos del Párroco bajo la cabecera. El título largo queda para redes.
- Sin animaciones nuevas: `abanderado_solo`, `exvoto_parroco_guardia` y `monaguillo_walk`. Plano nuevo: los dos juntos (`abanderado_solo + exvoto_parroco_guardia`, `cerca · A SE · B SW`), mirándose.
- Lore nuevo en `LORE.md`: Tomás marcha en la Columna porque sigue a sus muchachos, y Íñigo nunca le da órdenes.

## 08 · CÓDICE · I — ELÍAS Y LAS BODAS DE LA CAPILLA
Estilo: A
### Parte 1 · corazon_rezar · cortes
- [cerca · S · vela delante] Una noche, en una capilla lateral, el capellán Elías casó a dos hombres.
- [SE · vela izq · vela der] Sin campanas ni testigos. Nadie apuntó sus nombres. Esa era la idea.
- [S · vela delante] El Tribunal de la Luz lo llamaba sodomía. Elías lo llamó sacramento.
### Parte 2 · corazon_levantarse · cortes · una vez
- [S · vela izq · vela der] De día era el capellán de Valdenoche. De noche abría la capilla a quien el Tribunal perseguía.
### Parte 3 · exvoto_walk + exvoto_walk_b · cortes
- [A E izq · B W der] Bendijo a Jimena y a Aldonza, que compartían casa y lecho.
- [S arriba>centro] Dio la comunión a desertores, a los que nadie más se la daba.
### Parte 4 · corazon_walk · cortes
- [SW] Bendijo a Martín y a Bartolomé, dos soldados de su propia Columna.
- [N] Y cuando la Iglesia proclamó la cruzada, marchó con ella de capellán. Contra los mismos a los que había bendecido.
- [cerca · entero · S] Su bendición no los salvó. Fue la única que tuvieron.
> [cerca · S] Elías: «No los uní yo. (pausa 0.5) Yo solo dije amén.»
> Pregunta: «¿Mal sacerdote… o el único bueno?»

## 09 · CÓDICE · II — SOR LEONOR
### Parte 1 · super_monja_walk · cortes
- [cerca · entero · S] La condenaron por tener el demonio dentro. (pausa 0.4) La Catedral se lo cumplió.
### Parte 2 · super_monja_rezar · cortes · lento 1.5
- [SE] El padre Anselmo fue a por Sor Leonor. Ella le dijo que no, y al día siguiente le denunció ante el Tribunal.
- [cerca · entero · S] Gaspar Valcárcel la condenó por calumnia. Y dictó algo más: una novicia que acusa a su confesor solo puede estar poseída.
- [SW] La exorcizaron durante días sobre la mesa de la Sacristía, atada bocarriba.
### Parte 3 · super_monja_trans · cortes · una vez
- [cerca · entero · S] La Catedral da a cada condenado la forma de su sentencia. (pausa 0.4) A ella le dio la de aquella mesa.
### Parte 4 · super_monja_walk · cortes
- [SE] Ahora sí está poseída. Y lo que lleva dentro alcanza a quien tiene cerca.
### Parte 5 · leonor_aura · cortes
- [cerca · entero · S] Los monaguillos a los que defendió corren con ella. Las monjas de cera, a su lado, dejan de rezar: en aquella sacristía, rezar no salvó a nadie.
### Parte 6 · super_monja_walk · cortes · inverso
- [cerca · entero · S] Retrocede, pero nunca da la espalda. (pausa 0.4) No ha vuelto a dársela a un cura.
### Parte 7 · super_monja_walk · cortes
> [cerca · entero · S] Leonor: «Ahora el demonio soy yo. (pausa 0.5) No me arrodillo.»
> Pregunta: «¿Poseída… o libre?»

**Notas del 09:**
- Retoma el 05 del lote 01 (el juicio) en una sola frase y cuenta lo que vino después (`LORE.md` §8, Exvotos > Sor Leonor). La cita es la última línea de Leonor en su escena del juego. No es un jefe.
- Leonor es el modelo negro de la Súper Monja (Tripo 9713149f) desde el primer plano. Animaciones (ninguna nueva de Mixamo), renderizadas para vídeo desde los modelos del juego: `super_monja_rezar` (rezar de pie), `super_monja_trans` (de pie a cuatro patas) y `super_monja_walk` (andar a cuatro patas; `inverso` para retroceder de frente) con `tools/characters/build_super_monja_video.py`; `leonor_aura` (Leonor anda y a su alrededor dos monjas de cera y dos monaguillos se convierten uno tras otro y andan con ella; transformación «puente A» del juego) con `build_arana_poseidos_video.py --puente A` y `build_leonor_aura_video.py`. El usuario pidió el aura en pantalla aunque las monjas de cera salgan el 10 y los monaguillos el 07 (salen en forma araña, poseídos).

## 10 · CÓDICE · III — INÉS Y BARTOLOMÉ
### Parte 1 · cireneo_walk · cortes
- [cerca · entero · S] El acta del Tribunal dice que Bartolomé volvió de rodillas a pedir su cruz.
- [cerca · entero · SW] El acta miente. Le sacaron de casa de Inés Arce.
### Parte 2 · exvoto_walk · cortes
- [cerca · entero · S] Inés era la madre de Martín, el soldado que cayó cubriendo la huida del Liebre. Ella todavía no lo sabía.
- [cerca · entero · SE] Le abrió la puerta sin preguntar y echó el cerrojo.
### Parte 3 · cireneo_sincruz_triste · cortes
- [cerca · entero · SW] Él sí sabía lo de Martín. Nunca encontró valor para decírselo.
### Parte 4 · exvoto_rezar · cortes
- [cerca · entero · S] Una madrugada, los faroles del Tribunal rodearon la casa. Los sacaron juntos por la misma puerta.
### Parte 5 · cireneo_walk · cortes
- [cerca · entero · S] A él le clavaron la cruz. A ella la condenaron por esconderle.
### Parte 6 · cireneo_sincruz_triste · cortes
- [cerca · entero · W] El acta la firmó Gaspar Valcárcel. Le servía más un desertor que vuelve de rodillas.
### Parte 7 · exvoto_walk · cortes
- [cerca · entero · SW] En el juicio, Inés supo por fin dónde estaba su hijo. A su lado, Bartolomé no levantó la vista.
- [N abajo>fuera-arriba] Hoy sube nave arriba hacia un latido que reconoce. Lo lleva Elías en el pecho.
> [cerca · entero · S] Inés: «Le escondí como habría querido que escondieran al mío.»
> Pregunta: «¿Habrías escondido al hombre por el que murió tu hijo?»

---

## Publicado

| Vídeo | Pregunta | Vistas IG / TikTok / YT | Comentarios | Por 1.000 vistas |
| :--- | :--- | :--- | :--- | :--- |
| 01 Los Bebés (Remotion) | ¿Merecía un nombre quien no llegó a bautizarse? | | | |
| 02 Gaspar (Remotion) | ¿Juzgar sin mirar es justicia? | | | |
| 03 Don Tomás (Remotion) | ¿Habrías abierto la puerta? | | | |
| 04 Martín Arce (Remotion) | ¿Fue el más afortunado de la Columna… o el más castigado? | | | |
| 05 La Columna de Lázaro (Remotion) | ¿Cruzados… o verdugos? | | | |
| 06 Tadeo, el herrero (Remotion) | ¿Es culpable el que clava por orden? | | | |
| 07 Íñigo y Tomás (Remotion) | ¿Se puede perdonar al que calló? | | | |
| 08 Elías y las bodas de la capilla (Remotion) | ¿Mal sacerdote… o el único bueno? | | | |
| 09 Sor Leonor (Remotion) | ¿Poseída… o libre? | | | |
| 10 Inés y Bartolomé (Remotion) | ¿Habrías escondido al hombre por el que murió tu hijo? | | | |

- **01 Los Bebés** (lista 2026-11-26): `assets/videos/lore02_01_los_bebes_remotion.mp4` (Remotion, composición `Lore0201`, 69,1 s, con voz) y `lore02_01_los_bebes.mp4` (clásico).
  - **Título (YouTube y portada):** «Los Bebés · Códice». Alternativa: «Yo les di cera · Códice».
  - **TikTok e Instagram:**
    > ¿Merecía un nombre quien no llegó a bautizarse?
    >
    > En los años del hambre, muchos niños de Valdenoche murieron antes de llegar a la pila. Sin bautismo, la Iglesia no les dio nombre ni tierra sagrada.
    > Remedios, la cerera, les hizo uno de cera por cada niño. Cuando la condenaron, fueron tras ella.
    >
    > Deja tu veredicto en los comentarios.
    > Próximamente en tu Nintendo DS.
    >
    > #pixelart #nintendods #gamedev #indiedev #darkfantasy #gothic #lore #homebrew
  - **Encuesta (Instagram):** «¿Merecía un nombre?» · Sí / No.
  - **Comentario fijado (en las tres redes):** «¿Merecía un nombre quien no llegó a bautizarse?»
- **02 Gaspar** (lista 2026-11-27): `assets/videos/lore02_02_gaspar_remotion.mp4` (Remotion, composición genérica `LoreVideo` como `Lore0202`, 69,3 s, con voz). Lore nuevo en `LORE.md`: la primera condena de Gaspar fue Remedios; la miró, dudó, firmó y esa noche se arrancó los ojos.
  - **Título (YouTube y portada):** «Se arrancó los ojos para no perdonar · Códice». Alternativa: «La luz no se apiada · Códice».
  - **TikTok e Instagram:**
    > ¿Juzgar sin mirar es justicia?
    >
    > Gaspar Valcárcel, Gran Inquisidor del Tribunal de la Luz, miró a Remedios a la cara y dudó. Firmó su condena igual, y esa noche se arrancó los ojos para no volver a perdonar.
    > Desde entonces juzga con un farol. Y el farol no ha absuelto a nadie.
    >
    > Deja tu veredicto en los comentarios.
    > Próximamente en tu Nintendo DS.
    >
    > #pixelart #nintendods #gamedev #indiedev #darkfantasy #gothic #lore #homebrew
  - **Encuesta (Instagram):** «¿Juzgar sin mirar es justicia?» · Sí / No.
  - **Comentario fijado (en las tres redes):** «¿Juzgar sin mirar es justicia?»
- **03 Don Tomás** (lista 2026-11-28): `assets/videos/lore02_03_don_tomas_remotion.mp4` (Remotion, `LoreVideo` como `Lore0203`, 66,6 s, con voz) y `lore02_03_don_tomas.mp4` (clásico). Animaciones del Párroco nuevas (`tools/characters/build_exvoto_parroco_video.py`; la guardia en lienzo 192 con `pixelCell: 160`).
  - **Título (YouTube y portada):** «Por esta puerta no pasáis · Códice». Alternativa: «El cura que no se apartó · Códice».
  - **TikTok e Instagram:**
    > ¿Habrías abierto la puerta?
    >
    > Los monaguillos de Valdenoche contaron lo que les hacía el padre Anselmo. El Tribunal no fue a por él: fue a por ellos.
    > Don Tomás, su párroco, cerró la puerta de su iglesia y no los entregó. Lo condenaron por desacato. Pidió que nada pudiera alcanzar a sus muchachos a través de él, y le fue concedido.
    >
    > Deja tu veredicto en los comentarios.
    > Próximamente en tu Nintendo DS.
    >
    > #pixelart #nintendods #gamedev #indiedev #darkfantasy #gothic #lore #homebrew
  - **Encuesta (Instagram):** «¿Habrías abierto la puerta?» · Sí / No.
  - **Comentario fijado (en las tres redes):** «¿Habrías abierto la puerta?»
- **04 Martín Arce** (lista 2026-11-29): `assets/videos/lore02_04_martin_arce_remotion.mp4` (Remotion, `LoreVideo` como `Lore0204`, 77,3 s, con voz) y `lore02_04_martin_arce.mp4` (clásico). Solo `corazon_walk`. Guion reescrito para no repetir el 10 del lote 01: Martín es el único caído de la Columna que no se levantó (lore nuevo en `LORE.md`), lo que prepara el 05.
  - **Título (YouTube y portada):** «El único que pudo morir · Códice». Alternativa: «La mortaja vacía · Códice».
  - **TikTok e Instagram:**
    > ¿Fue el más afortunado de la Columna… o el más castigado?
    >
    > Ninguno de los hombres de la Columna de Lázaro ha podido morir del todo. Salvo uno: Martín Arce, que cayó cubriendo la huida de Bartolomé, el hombre al que amaba.
    > No se levantó, porque su corazón late en el pecho del capellán Elías. No tiene exvoto ni sepultura: solo una mortaja vacía cosida al estandarte.
    >
    > Deja tu veredicto en los comentarios.
    > Próximamente en tu Nintendo DS.
    >
    > #pixelart #nintendods #gamedev #indiedev #darkfantasy #gothic #lore #homebrew
  - **Encuesta (Instagram):** «¿Afortunado o castigado?» · Afortunado / Castigado.
  - **Comentario fijado (en las tres redes):** «¿Fue el más afortunado de la Columna… o el más castigado?»
  - **Subido (2026-11-29, desde Chrome):** Instagram `elcodicends` (comentario puesto, sin fijar: la web no deja) y YouTube https://youtube.com/shorts/p9zR80QmcHU (comentario puesto; fijarlo pide verificar el canal). TikTok pendiente: no había sesión en el navegador.
- **05 La Columna de Lázaro** (lista 2026-11-30): `assets/videos/lore02_05_la_columna_de_lazaro_remotion.mp4` (Remotion, `LoreVideo` como `Lore0205`, 90,1 s, con voz) y `lore02_05_la_columna_de_lazaro.mp4` (clásico). Sin animaciones nuevas. Generador: la `multitud` con `sigue` ocupa ya todo el plano y entra en cuadro desde el primer fotograma.
  - **Título (YouTube y portada):** «Los mandaron a matar a sus vecinos · Códice». Alternativa: «Nadie se retira · Códice».
  - **TikTok e Instagram:**
    > ¿Cruzados… o verdugos?
    >
    > La Iglesia llamó cruzada a mandar a los hombres de Valdenoche a la Catedral contra sus propios vecinos condenados. Los llamó la Columna de Lázaro.
    > Una noche, Bartolomé bajó el fusil y el frente se rompió. Los que cayeron dentro se levantaron, y nadie ha dado la cruzada por terminada.
    >
    > Deja tu veredicto en los comentarios.
    > Próximamente en tu Nintendo DS.
    >
    > #pixelart #nintendods #gamedev #indiedev #darkfantasy #gothic #lore #homebrew
  - **Encuesta (Instagram):** «¿Cruzados o verdugos?» · Cruzados / Verdugos.
  - **Comentario fijado (en las tres redes):** «¿Cruzados… o verdugos?»
  - **Subido 2026-11-30 desde Chrome:** Instagram elcodicends (https://www.instagram.com/elcodicends/reel/DgXP5boIrHw/), TikTok elcodicends (TikTok Studio, sin revisiones automáticas) y YouTube elcodicends (https://youtube.com/shorts/tU2vybuo66w). Falta fijar el comentario y la encuesta de Instagram desde la app.
- **06 Tadeo, el herrero** (lista 2026-12-01): `assets/videos/lore02_06_tadeo_el_herrero_remotion.mp4` (Remotion, `LoreVideo` como `Lore0206`, 63,8 s, con voz) y `lore02_06_tadeo_el_herrero.mp4` (clásico). Sin animaciones nuevas. Decisión de lore: Tadeo obedeció, no le condenaron y sigue en Valdenoche (`LORE.md`). La cita era «No le guardo rencor. Él sí.» y se cambió por ambigua; voz de Bartolomé: toma plana elegida por el usuario (`voces/bartolome_tadeo_cita.mp3`).
  - **Título (YouTube y portada):** «Clavó la cruz de su amigo · Códice». Alternativa: «Él no se perdona · Códice».
  - **TikTok e Instagram:**
    > ¿Es culpable el que clava por orden?
    >
    > Tadeo era el herrero de la Columna de Lázaro y conocía a Bartolomé desde crío. Cuando el Tribunal atrapó al Liebre, Gaspar Valcárcel firmó la orden y Tadeo le clavó la cruz a la espalda.
    > Por obedecer, no le condenaron. Sigue en Valdenoche, con la fragua fría desde aquella noche. No ha vuelto a tocar un clavo.
    >
    > Deja tu veredicto en los comentarios.
    > Próximamente en tu Nintendo DS.
    >
    > #pixelart #nintendods #gamedev #indiedev #darkfantasy #gothic #lore #homebrew
  - **Encuesta (Instagram):** «¿Es culpable el que clava por orden?» · Culpable / Inocente.
  - **Comentario fijado (en las tres redes):** «¿Es culpable el que clava por orden?»
  - **Subido 2026-12-01 desde Chrome:** Instagram elcodicends (https://www.instagram.com/elcodicends/reel/DgZ8gJeIzTB/), TikTok elcodicends (TikTok Studio, en revisión) y YouTube elcodicends (https://youtube.com/shorts/lSkv7-bf4R8). Falta fijar el comentario y la encuesta de Instagram desde la app.
- **07 Íñigo y Tomás** (lista 2026-12-01): `assets/videos/lore02_07_inigo_y_tomas_remotion.mp4` (Remotion, `LoreVideo` como `Lore0207`, 92,8 s, con voz) y `lore02_07_inigo_y_tomas.mp4` (clásico). Sin animaciones nuevas.
  - **Título (YouTube y portada):** «El que calló y el que se plantó · Códice». Alternativa: «Tú no callaste. Yo sí · Códice».
  - **TikTok e Instagram:**
    > ¿Se puede perdonar al que calló?
    >
    > Íñigo Albar, capitán de la Columna de Lázaro, tenía rango para plantar cara al Tribunal cuando vino a por Lope, el hombre al que amaba. Calló para conservar el mando, y Lope ardió.
    > Don Tomás, el párroco, no tenía mando: cerró la puerta de su iglesia y no entregó a sus muchachos. Hoy marcha con ellos bajo el estandarte de Íñigo. Íñigo nunca le da una orden.
    >
    > Deja tu veredicto en los comentarios.
    > Próximamente en tu Nintendo DS.
    >
    > #pixelart #nintendods #gamedev #indiedev #darkfantasy #gothic #lore #homebrew
  - **Encuesta (Instagram):** «¿Se puede perdonar al que calló?» · Sí / No.
  - **Comentario fijado (en las tres redes):** «¿Se puede perdonar al que calló?»
  - **Subido 2026-12-02 desde Chrome:** Instagram elcodicends (https://www.instagram.com/elcodicends/reel/DgcT1r1Ixs6/, comentario puesto), TikTok elcodicends (https://www.tiktok.com/@elcodicends/video/7714647531208051990; el comentario lo frenó un CAPTCHA, falta ponerlo a mano) y YouTube elcodicends (https://youtube.com/shorts/lO5MAL-l4uU, comentario puesto). Falta fijar el comentario y la encuesta de Instagram desde la app.
- **08 Elías y las bodas de la capilla** (lista 2026-12-01): `assets/videos/lore02_08_elias_y_las_bodas_de_la_capilla_remotion.mp4` (Remotion, `LoreVideo` como `Lore0208`, 77,8 s, con voz) y `lore02_08_elias_y_las_bodas_de_la_capilla.mp4` (clásico). Sin animaciones nuevas (`corazon_rezar`, `corazon_levantarse`, `corazon_walk`, `exvoto_walk` + `_b`). Los dos hombres casados quedan sin nombre a propósito («Nadie apuntó sus nombres. Esa era la idea»).
  - **Título (YouTube y portada):** «Casó a dos hombres en secreto · Códice». Alternativa: «Yo solo dije amén · Códice».
  - **TikTok e Instagram:**
    > ¿Mal sacerdote… o el único bueno?
    >
    > Elías Montoro era el capellán de Valdenoche. Una noche, en una capilla lateral, casó a dos hombres, sin campanas ni testigos. El Tribunal de la Luz lo llamaba sodomía; él lo llamó sacramento.
    > Bendijo a Jimena y a Aldonza, a Martín y a Bartolomé, y dio la comunión a desertores. Después marchó de capellán con la cruzada, contra los mismos a los que había bendecido.
    >
    > Deja tu veredicto en los comentarios.
    > Próximamente en tu Nintendo DS.
    >
    > #pixelart #nintendods #gamedev #indiedev #darkfantasy #gothic #lore #homebrew
  - **Encuesta (Instagram):** «¿Mal sacerdote o el único bueno?» · Mal sacerdote / El único bueno.
  - **Comentario fijado (en las tres redes):** «¿Mal sacerdote… o el único bueno?»
  - **Sin subir:** aprobado por el usuario el 2026-12-01; se programa para el día que le toca en el calendario (día 8).
- **09 Sor Leonor** (lista 2026-12-01): `assets/videos/lore02_09_sor_leonor_remotion.mp4` (Remotion, `LoreVideo` como `Lore0209`, 88,4 s, con voz) y `lore02_09_sor_leonor.mp4` (clásico). Animaciones de vídeo nuevas desde los modelos del juego (Súper Monja: rezar, transformarse, andar; plano del aura con monjas de cera y monaguillos poseídos): ver notas del 09. Título en pantalla «SOR LEONOR» en una línea (en dos tapaba la cabeza en los planos cercanos).
  - **Título (YouTube y portada):** «Le dijo que no a un cura · Códice». Alternativa: «No me arrodillo · Códice».
  - **TikTok e Instagram:**
    > ¿Poseída… o libre?
    >
    > Sor Leonor le dijo que no al padre Anselmo y le denunció ante el Tribunal. Gaspar Valcárcel la condenó por calumnia y dictó que una novicia que acusa a su confesor solo puede estar poseída. La exorcizaron durante días, atada bocarriba a la mesa de la Sacristía.
    > La Catedral le dio la forma de aquella mesa. Ahora sí está poseída, y lo que lleva dentro alcanza a quien tiene cerca.
    >
    > Deja tu veredicto en los comentarios.
    > Próximamente en tu Nintendo DS.
    >
    > #pixelart #nintendods #gamedev #indiedev #darkfantasy #gothic #lore #homebrew
  - **Encuesta (Instagram):** «¿Poseída o libre?» · Poseída / Libre.
  - **Comentario fijado (en las tres redes):** «¿Poseída… o libre?»
  - **Subido 2026-12-03 desde Chrome (adelantado a petición del usuario):** Instagram elcodicends (https://www.instagram.com/elcodicends/reel/DgfASG-Ie6S/, comentario puesto), TikTok elcodicends (https://www.tiktok.com/@elcodicends/video/7715036064095735062, en revisión; falta el comentario) y YouTube elcodicends (https://youtube.com/shorts/swi2BGI9nZk, comentario puesto). Falta fijar el comentario y la encuesta de Instagram desde la app.
- **10 Inés y Bartolomé** (lista 2026-12-01): `assets/videos/lore02_10_ines_y_bartolome_remotion.mp4` (Remotion, `LoreVideo` como `Lore0210`, 86,2 s, con voz) y `lore02_10_ines_y_bartolome.mp4` (clásico). Sin animaciones nuevas (`cireneo_walk`, `cireneo_sincruz_triste`, `exvoto_walk`, `exvoto_rezar`). Lore nuevo en `LORE.md`: Bartolomé sabía que Martín había muerto y nunca se lo dijo a Inés (ella lo supo en el juicio, con él al lado), y el acta miente porque a Gaspar le servía más un desertor que vuelve de rodillas. Voz de Inés: toma elegida por el usuario (`voces/ines_esconder_cita.mp3`, diseñada sobre su voz del lote 01). La primera versión duraba 101 s; se recortaron cuatro frases de contexto.
  - **Título (YouTube y portada):** «Escondió al hombre por el que murió su hijo · Códice». Alternativa: «El acta miente · Códice».
  - **TikTok e Instagram:**
    > ¿Habrías escondido al hombre por el que murió tu hijo?
    >
    > El acta del Tribunal dice que Bartolomé, el Liebre, volvió de rodillas a pedir su cruz. Mentira: le sacaron de casa de Inés Arce, la madre de Martín, el soldado que murió cubriendo su huida.
    > Ella no lo sabía. Él sí, y nunca se lo dijo. Inés lo supo en el juicio, con él al lado. Hoy sube nave arriba hacia un latido que reconoce.
    >
    > Deja tu veredicto en los comentarios.
    > Próximamente en tu Nintendo DS.
    >
    > #pixelart #nintendods #gamedev #indiedev #darkfantasy #gothic #lore #homebrew
  - **Encuesta (Instagram):** «¿Le habrías escondido tú?» · Sí / No.
  - **Comentario fijado (en las tres redes):** «¿Habrías escondido al hombre por el que murió tu hijo?»
  - **Sin subir:** aprobado por el usuario el 2026-12-01; se publica el día que le toque en el calendario (día 10).
