# DESIGN.md - Documento de Diseño

> Lo exclusivo del roguelike: `DESIGN-ROGUELIKE.md`. Lo exclusivo del ARPG: `DESIGN-ARPG.md`. Historia y diseños superados: `DESIGN-ARCHIVE.md`.

## 1. Visión y Alcance
- **Fantasía:** la Columna intentó llegar al Altar de una catedral que no termina y cayó por el camino; el jugador hace el mismo recorrido (`LORE.md`). Los personajes, enemigos y mapas actuales son una primera versión con la estética buena; el sistema debe aguantar cambiarlos.
- El ARPG (rama `arpg`) tiene su diseño en `DESIGN-ARPG.md`.

## 2. Dirección de Arte y Pipeline
- **Técnica:** sprites 2D pre-renderizados a partir de modelos 3D con animación esquelética (FBX/GLB), **sin outline** en personajes, enemigos ni piezas de escenario.
- **Proyección:** isométrica/dimétrica en 8 direcciones; mapa y personajes con la misma cámara e iluminación.
- **Herramienta de render única:** el lab Three.js (`tools/lab/`), fuente de verdad visual para mapa y personajes. Detalle del pipeline en `TECHNICAL.md` §3.
- **Regla de personaje:** **1 personaje = 1 arma**; cualquier selector de armas, auras o animaciones en la ROM jugable es solo herramienta de depuración.
- **Personajes actuales:** héroe (El Corazón Abierto) y enemigos Exvoto, Cireneo v2, Ojo del Tribunal y Abanderado (§6.10).
- **FX reutilizables:**
  - Lanza ósea: salva de cinco astillas estrechas y puntiagudas dibujadas proceduralmente, sin outline, con motas en tonos marfil/hueso.
  - Muerte del enemigo: la silueta se rompe en fragmentos extraídos de sus propios píxeles que salen según el impacto y caen con una parábola breve.

## 3. Decisiones de plataforma
- **Actores detrás de muros:** personaje y enemigos se ocultan según la profundidad horneada; no parpadean ni reciben transparencias, siluetas o marcas negras auxiliares cuando quedan detrás. La base caminable no se dibuja sobre el muro.
- **Sombras de personajes:** la sombra de héroe y enemigos conserva la forma horneada del lab por dirección y frame y su tono (suelo al 50 %), pero la oscurece la propia consola en vez del procesador. Diferencias aceptadas: dos sombras solapadas se funden en un solo tono; si un enemigo queda detrás de una pieza o muro, su sombra se oculta entera en vez de recortarse; las marcas de suelo de las armas no quedan oscurecidas por las sombras. Mediciones: `walkthroughs/stress-enemies-profiling/`.
- **Sonido:** SFX base del héroe y música de combate hechos (§6.10); los de mejoras, pendientes (`DESIGN-ROGUELIKE.md` §6.12.14).

---

## 4. Game feel y efectos

> Solo siguen vigentes el game feel (§4.7) y la regla de perspectiva del suelo (§4.9). Las armas y arenas de la v0.1 están en `DESIGN-ARCHIVE.md`.

### 4.7 Game Feel
- **Al impactar:** hitstop de 2–4 frames y destello blanco del enemigo.
- **Al disparar:** temblor de pantalla proporcional al disparo.
- **Origen del disparo:** proyectiles, fogonazo y línea de mira salen de la boca del arma, no de los pies del personaje. El punto de boca por dirección lo exporta el lab junto al spritesheet.
- **Aspecto del disparo:** procedural, en la línea de la lanza ósea: fogonazo de 2–3 frames en la boca y chispas de impacto como líneas que salen según la normal y se apagan.
- **Ambas pantallas iguales:** la pantalla superior dibuja lo mismo que la inferior (suelo, actores, sombras, proyectiles enemigos y FX del disparo) desplazada una pantalla hacia arriba, para poder ver y apuntar a lo que queda fuera de la pantalla táctil. Solo la inferior lleva el HUD de depuración.
- **Muerte:** fragmentos (FX de §2).
- **Al recibir daño:** destello rojo e i-frames.

### 4.9 Perspectiva del suelo y presupuesto de efectos
- **Perspectiva del suelo:** todo lo que está *en el suelo* (marcador de apuntado, anillos de aviso, charcos, ondas de choque, el aro del Cilicio) es una elipse 2:1 en pantalla (semieje horizontal R, vertical R/2) y se pinta **en el suelo, bajo sombras y personajes** y respetando los muros. Lo que tiene volumen (fuego, escombros, humo, destellos) se dibuja encima.
- **Oclusión por el personaje:** lo que nace en la mitad trasera de la elipse 2:1 se pinta antes del sprite y lo tapa el cuerpo; lo delantero, después.
- **Sin transparencias:** los bordes suaves se hacen con tramado.
- **Presupuesto:** ninguna variante puede bajar de 60 FPS en la DS (`AGENTS.md` regla 6). Se descarta la que no lo cumpla.

---

## 6. Personajes, enemigos y arte (común)

#### 6.9.1b Dirección de arte: escenario y personajes
No trae mecánicas nuevas. Compositor, tramos y presupuesto de tiles: `TECHNICAL.md`.
- **Estilo:** tipo Trench Crusade o Warhammer 40k, pero más sucio y sombrío: metal oxidado y gastado, fe fanática, reliquias, desgaste. Hilo conductor: «la Cruzada que no terminó»; los enemigos son los caídos de esa cruzada, con ficha diegética en el Códice (§6.11).
- **Nivel 1: una catedral** gótica oscura (Warhammer 40k, Trench Crusade, Blasphemous). Se sube por una nave hacia un altar que se aleja; la guerra se metió dentro (bancos en barricada, sacos, alambre, cruzados muertos). El orden de los biomas posteriores sigue abierto.
- **Coberturas bajas: bloquean el paso, no el fuego, y ocluyen.** Terreno (losas, alfombra, sangre, cera): solo decorativo. **Piezas altas:** columnas y estatuas (`santo`) paran todos los disparos, el rayo del jugador y cortan la visión y la sentencia del Ojo. Bancos, relicario y velas solo bloquean el paso.
- **Color y legibilidad:** sin colores reservados; contraste de luminancia: suelo transitable tranquilo, de valores medios-bajos y poco contraste local; el detalle fuerte en bordes, muros y piezas.
- **Suelo de la nave:** damero de losas giradas 45° que alternan dos piedras pardas casi iguales (rombo de 32×16 px), modeladas en 3D y renderizadas con la cámara del juego. **Lápidas:** la piedra tallada ocupa el bloque entero de losas (3×2 o 2×1), a ras del suelo y con la cabeza al fondo de la pantalla (`tools/catedral_editor/gen/README.md`).
- **Muros, perspectiva y luz:** todo se ve con la cámara del juego (ortográfica, 30°, mirando a lo largo de la nave); nada de alzados frontales pintados. Muros con el módulo 3D `gothic_arch` repetido; muros y columnas suben hasta un techo que no se dibuja. Las vidrieras y rosetones no se dibujan: se ven por su luz, que entra horizontal desde la cara interior del muro. Las piezas proyectan sombra horneada en sus tiles (las lápidas, planas, no). Piezas, suelo y personajes se renderizan con el preset «Neutra» (`tools/props/props_render_settings.json`), sin contorno; personajes con el pre-render «C2» (supersampling ×4, tono neutro, curva S suave, bordes al 30 % y enfoque suave; `walkthroughs/legibilidad-lab/`).
- **Escala única:** el héroe mide 2 m y ocupa 31 px de alto, así que el mapa se dibuja a ~17,9 px/m y los enemigos de 1,5 a 3 m miden 23–46 px (el Abanderado, ~3 m, unos 54 px en celda de 60×60). Una baldosa de 32×16 px = 1,8 m.
- **Método:** el suelo es un juego de tiles diseñado, no un render troceado. Las piezas siguen el flujo de los personajes: imagen de IA, 2D→3D (Tripo), render con la misma cámara y luz, estampa alineada a 8 px con su huella de colisión y profundidad de oclusión (`walkthroughs/v032-escenario/BIBLIA.md`).
- **Cierre:** el escenario se ve bien en la ROM real y 60 FPS en la DS (regla 6).

### 6.10 Reparto de la demo
Aspecto y papel de cada personaje. Las mecánicas base y las cifras de cada enemigo están en `DESIGN-ROGUELIKE.md` §6.11.1, §6.13.6 y §6.13.9; aquí no se repiten.

- **Personaje (clase láser): El Corazón Abierto:** pecho abierto con grapas de hierro y un sagrado corazón en llamas; carga con los brazos en cruz y el rayo sale del pecho (rayo que atraviesa filas, `DESIGN-ROGUELIKE.md` §6.12.2). El rayo no es un arma sino un milagro que consume el cuerpo: sale del propio personaje, que va quemado por usarlo y sigue vivo por fe. A 31 px el origen del rayo debe ser un punto de luz claro y la carga una pose que cambie la silueta. Las imágenes para 3D se generan en **T-pose, con las manos vacías**, y el arma en una imagen aparte (`walkthroughs/concepto-demo-personajes/`).
- **Color de personajes:** todos, protagonista y enemigos, llevan **acentos negros y rojos** por legibilidad; la base de cada uno (cera, piel, metal) y los brillos (dorado del corazón, verde de los caídos) se mantienen.
- **Enemigos:** son los caídos de la Cruzada, gente cuya fe se pudrió. **Cada uno hizo un pacto:** entregó algo de sí mismo a cambio de un poder; el precio se ve en el cuerpo y es su debilidad en el juego; su luz es **verde enfermiza** frente al dorado anaranjado del Corazón Abierto.
  - **Masa → Los Exvotos:** devotos convertidos en figuras de cera de tamaño humano, en procesión lenta. Se derriten al morir. Monja de cera con velo negro y faja roja, con las **manos juntas rezando** (las velas son atrezo del mapa junto al que rezan; modelo en `assets/models/characters/exvoto/source/`). Clips: rezar de pie, rezar de rodillas, levantarse y andar rezando (procesión con los brazos fijos en la pose de rezo, cuerpo encorvado y cabeza baja).
    - **En oración:** empiezan quietos rezando **de rodillas**, repartidos un poco al azar pero con sentido: junto a velas, frente a rosarios u otro atrezo devoto. Despiertan todos a la vez al cruzar el borde de abajo del encuentro (`DESIGN-ROGUELIKE.md` §6.13.6): la arrodillada se levanta (~70 frames, sin moverse) y anda; andan rezando hacia el héroe, con la esquiva del rayo de `DESIGN-ROGUELIKE.md` §6.13.6.
    - **Muerte («se derrite»):** el sprite se hunde y se aplasta en ~20 frames y deja un **charco de cera** (elipse 2:1 clara con borde oscuro, colores desaturados) que dura ~90 frames, se desvanece y no hace nada.
  - **Cargador → El Cireneo:** entregó sus brazos a cambio de la fuerza de la cruz. Gigante crucificado que camina: brazos clavados al travesaño (fijos en la pose del T-pose) y cruz atornillada a la espalda. Embiste encorvado con la cruz por delante y no puede girar; al chocar con una columna la cruz se clava y forcejea para sacarla (aturdimiento y marca visual). IA: `DESIGN-ROGUELIKE.md` §6.13.6.
  - **Tirador → El Ojo del Tribunal:** inquisidor con una linterna de vidrio verde enjaulada en lugar de ojos; su sentencia es su mirada escrita en el suelo (sigue, se fija, sentencia).
    - **Aspecto:** **bajo y gordo**, túnica **morada oscura** (no negra) con faja roja, pliego blanco y sello de lacre, para que no todos los caídos sean altos y delgados y el cuerpo se separe del suelo oscuro. Debe leerse visiblemente más grande que el protagonista (~+40 %, sprite de 56×56 px). Modelo en `assets/models/characters/ojo/source/`.
    - **Cabeza en la mano:** el **farol** ocupa su cabeza y vigila sin descanso; con el brazo extendido sostiene **su propia cabeza**, ciega (ojos cosidos) pero aún juzgadora. El farol mira y escribe la sentencia en el suelo; la cabeza solo la pronuncia (abre la boca con un destello y no dispara nada). Malla estática: el movimiento lo aporta el brazo.
    - **Mecánica «Sentencia escrita en el suelo»** (cifras `[TUNABLE-PLACEHOLDER]`; papel y reglas de sala en `DESIGN-ROGUELIKE.md` §6.13.9): sin efectos mientras busca; al fichar al héroe se para y escribe en el suelo una grieta verde hueso/fósforo con ojos que llega hasta él; al fijarla la prolonga hasta el muro y cuenta atrás con sus ojos; al cerrarse, toda la línea arde a la vez. Se esquiva saliendo de la línea a tiempo.
      1. *Buscar (andar):* camina despacio (velocidad 110, ≈ un tercio del héroe) oscilando la cabeza a izquierda y derecha (~0,5 s por paso). El farol solo titila tenue; no hay nada en el suelo.
      2. *Fichar y seguir (~40 frames):* al ver al héroe (línea de visión, sin alcance máximo), se para; fogonazo con un anillo verde hueso alrededor del farol (~8 frames). Desde sus pies avanza por el suelo una **grieta verde hueso/fósforo con ojos de 7×3** (cerrados, como rendija) que llega al héroe en ~14 frames y lo **sigue**.
      3. *Fijar (~20 frames):* la grieta se **congela** y se prolonga hasta el primer muro o columna en la dirección fijada; el núcleo pasa a 2 px. Una luz corre del Ojo a la punta **abriendo cada ojo** (la cuenta atrás) y en los últimos ~10 frames pulsa. Es la ventana para salir de la línea.
      4. *Sentencia:* **toda la línea estalla a la vez** en llamas espectrales verdes con motas; la cabeza abre la boca con un destello. El daño es esa misma franja de suelo, de los pies del Ojo al muro, **ancho de golpe 8** (la cobertura baja se comprueba desde los pies); 1 golpe si el héroe está en ella (respeta los i-frames). ~0,5 s: golpe 3 frames, arde ~20, disipa ~8; hace daño durante golpe y llama. Muros y columnas cortan la línea de visión y la sentencia. Matarlo antes de la sentencia la anula.
      5. *Enfriamiento* ~90 frames y vuelve a buscar; queda una **cicatriz** en el suelo que se apaga en ~1 s.
      - Tope de 2 Ojos apuntando a la vez (legibilidad); el resto se acerca o espera.
      - Animaciones: andar, mirar (quieto, linterna adelantada, en bucle) y sentenciar (gesto corto de 4-6 frames al soltar el haz).
- **Élites y jefes futuros** (sin cofres, `DESIGN-ROGUELIKE.md` §6.6). Hoy solo el Abanderado está programado, como jefe:
  - **El Campanero de Ánimas** (jefe del acto II, `DESIGN-ROGUELIKE.md` §6.13.2): se arrancó la lengua para hacerla badajo de su campana, a cambio de que los muertos le oigan; boca vacía y cosida. Arrastra la campana rajada (va en la mano, como un arma); al tocarla brotan Exvotos en un círculo de cera en el suelo (elipse 2:1, §4.9). El toque es la telegrafía.
  - **Jefe final: El Paso.** Paso de Semana Santa con costaleros muertos fusionados a las vigas; arriba, una Dolorosa viva con siete puñales que disparan rayos verdes que siguen al jugador. Embiste en línea; al matar costaleros cojea, se inclina y se ralentiza. Se decide en su sesión si se trata como bloque rígido con costaleros sencillos.
- **El Abanderado (jefe):** invocador que **no ataca**. El estandarte va **en la mano, como bastón**; ~54 px en celda de 60×60. Aparece en la sala del jefe de los stages 5, 10 y 15 (`DESIGN-ROGUELIKE.md` §6.13.1, §6.13.7); vida y disparos: `DESIGN-ROGUELIKE.md` §6.11.1, §6.13.6.
  - **Patrulla** despacio y **cabizbajo**, apoyado en el estandarte (clip «Sad Walk» de Mixamo), entre puntos al azar de su sala.
  - **Te ve** a menos de ~1 pantalla y sin pared en medio: se para, **levanta la cabeza, te mira e inclina el estandarte hacia ti** (gesto generado por programa). Si te alejas o te escondes unos 2 s, baja la cabeza y vuelve a patrullar.
  - **Invoca** mientras te apunta: cada ~3 s aparece un **charco color crema** a medio camino entre él y tú, y de cada charco salen **2 Exvotos monaguillo** (tope de 8 vivos). El monaguillo emerge poco a poco (~0,5 s), **invulnerable, sin hacer daño ni moverse**, y el charco se seca al terminar.
  - **Exvoto monaguillo:** variante del Exvoto (modelo «monje zombi», `tripo_convert_9a55a12b`). Mismas reglas: muere de un golpe, camina lento hacia ti en postura de rezar y hace daño por contacto.
- **Pendiente:** si la quemadura del cuerpo crece con las mejoras; cifras, fases y telegrafías de élites y jefe; tamaño del paso en pantalla (`TECHNICAL.md`); si hay minijefe en la demo.
- **Corazón Abierto en el juego** (`walkthroughs/corazon-abierto/`):
  - **Animaciones:** modelo Tripo con rig Mixamo (`assets/MANIFEST.md` §2); andar de Mixamo adaptado con la cadera en el sitio.
  - **Carga y disparo:** un solo clip de 8 frames por dirección (f0 = brazos en cruz, f7 = derrumbado). **Cargar** lo recorre **al revés** (f7 → f0) según el progreso de carga y se queda en f0 hasta soltar. **Soltar** dispara y vuelve de inmediato al andar/reposo; **cancelar** o soltar antes de armarse, también. **Volver a pulsar** reinicia la carga desde cero al instante. Mientras carga, el personaje está parado.
  - **Origen:** el rayo sale del **centro del pecho** del frame que se muestra.
  - **Estilo «fuego sagrado»:** sin verde en el jugador (el verde es del láser enemigo). Rampa: rojo sangre → naranja brasa → oro → blanco. Chispas de impacto: oro → naranja → ceniza. **Haz «fuego»:** banda tramada rojo sangre/naranja que se cierra a 1 px y suelta brasas por el borde; listo: línea amarilla de 1 px; disparo: núcleo blanco con amarillo y naranja por fuera.
  - **Efectos desaturados en todos los personajes:** paleta `FX_SH_*` de `source/weapons.c` (marfil cálido, oro viejo, ámbar, terracota, carmesí y sangre oscura, sin primarios puros) para el héroe y **todos los enemigos**. El verde enemigo es una rampa apagada (hueso fosforescente, verdín, musgo, humo); nada de verde ni blanco puros. Lo comprueba `tests/test_guardrails.py`.
  - **Auras de carga:** cada una es el aspecto de una reliquia (`DESIGN-ROGUELIKE.md` §6.12.8).
- **SFX base del Corazón Abierto:** `heart_charge` (400 ms, ignición creciente; se corta si se dispara, cancela o muere), `heart_fire` (280 ms, descarga al soltar con el disparo armado; sin timbre al llegar a cruz), `enemy_hit` (95 ms, pitch ±12 %, cooldown 2 frames), `enemy_death` (250 ms, cooldown 3 frames) y `player_hurt` (420 ms, prioridad máxima). Panning estéreo horizontal según la X del evento respecto a la cámara. Formato: `TECHNICAL.md`.
- **Música de combate:** `cathedral_battle_loop` (21,6 s, 12 compases sin letra ni drops bruscos: tecno industrial + coro grave) en bucle continuo al 42 % de amplitud para dejar espacio a los SFX. Pista de jefe (`nitro:/boss.raw`): se está rehaciendo.

### 6.11 Bestiario / Códice
- **Lore:** los textos de las fichas siguen la biblia del mundo, `LORE.md` (fuente canónica de nombres, cronología y tono).
- **Acceso y visibilidad:** las 5 fichas de la demo están visibles desde el principio, sin desbloqueo progresivo. Se entra desde el botón `CODICE` del menú inicial o de pausa y se vuelve con `B` o el botón táctil `Volver`.
- **Maquetación minimalista:**
  - **Estética:** fondo negro (`#000000`) y borde gris muy fino (1 px) en ambas pantallas.
  - **Pantalla superior (256×192):** ilustración animada en grande (160×160 px, C2) del personaje en su acción característica con rotación en 8 direcciones (`LEFT`/`RIGHT`), centrada dentro del marco y cargada bajo demanda.
  - **Pantalla inferior (256×192):** ficha de texto a ancho completo (nombre sin etiquetas de rol, 1 línea de comportamiento, párrafo breve de lore y cita) con soporte completo de español (tildes y `ñ`), más navegación minimalista (`< Ant`, `Volver`, `Sig >`), controlable con táctil, cruceta o `L`/`R`/`B`.
- **Fichas de la demo (5):** El Corazón Abierto, El Exvoto, El Cireneo, El Ojo del Tribunal y El Abanderado. Cada una lleva su animación en bucle (`corazon_disparo`, `exvoto_walk`, `cireneo_walk`, `ojo_walk_bestiary`, `abanderado_walk`), una línea de comportamiento, un párrafo de lore y una cita. El texto exacto vive en `source/bestiary.c` y se escribe contra `LORE.md`. Citas: Corazón *«No es mi corazón. Solo lo llevo.»*; Exvoto *«Pidieron no estar solos. Les fue concedido.»*; Cireneo *«Ayudó a cargar una cruz. Ahora la cruz le carga a él.»*; Ojo *«La linterna no ve culpables. Los fabrica.»*; Abanderado *«Mientras el asta siga en pie, nadie se retira.»*

#### 6.11.2 Tipografía del juego
Todo el texto que se lee usa **una sola fuente: Palatino de 11 px, con el trazado nítido (hinting) de la propia fuente**, con tildes y `ñ`. Detalle y rondas en `walkthroughs/tipografia/`.
- **Dónde:** fichas del Códice, tarjetas de introducción, pantallas del jefe, título, pausa, controles, subida de nivel (nombres y efecto) y HUD de partida (`Enc. 1 de 15`, `Altura 0 m`, `Tiempo 0:00`, avisos).
- **Mayúsculas:** las etiquetas pasan a minúscula inicial (`Nueva partida`, `Códice`, `Continuar`). Siguen en mayúsculas las etiquetas de datos del Códice (`VIDA`, `VELOC.`, `AMENAZA`, `HACE:`, `TRUCO:`) y el nombre grande del jefe.
- **Fila de escalas del Códice:** marcas de 3 px con paso 5 y hueco de 5 entre bloques, para que `VIDA`, `VELOC.` y `AMENAZA` quepan en el marco.
- **Fuera de alcance:** el contador de FPS y los datos de rendimiento (depuración) siguen en la fuente de 5×7.
- **Aceptado con matices:** el HUD de partida sale más fino y se lee con menos fuerza sobre el suelo con textura; los botones inactivos y la fila de datos del Códice quedan algo tenues. Se pule si molesta en la DS.

### 6.13 La Subida (solo lo común)

#### 6.13.7 Modo jefe: fases (lógica común)
Parte del modo jefe que comparte el ARPG: las fases. La secuencia del encuentro y la presentación del jefe del roguelike están en `DESIGN-ROGUELIKE.md` §6.13.7.

**Fases.**
- Cada jefe declara de 1 a 3 fases con el umbral de vida en que empieza cada una (por ejemplo 100 %, 66 %, 33 %). La IA del jefe solo pregunta «¿en qué fase estoy?».
- **Cambio de fase común a todos:** el jefe queda invulnerable ~1 s, se muestra una telegrafía (la misma para todos los jefes) y se renueva su escolta según la fase. Los disparos durante ese segundo no cuentan. La marca de la barra salta rota y aparece el número romano de la nueva fase sobre el jefe.
- La escolta, si la hay, es una lista por fase: qué enemigos, cuántos a la vez y cada cuánto vuelve uno que cae. Con la lista vacía el jefe pelea solo (`DESIGN-ROGUELIKE.md` §6.13.1).

#### 6.13.8 Ejecuciones (remates / glory kills)
Mecánica de remate cuerpo a cuerpo para ritmo y recarga en combate:
- **Disparador:** un golpe que no mata y deja al enemigo a **≤ 50 % de su vida máxima** lo deja tambaleándose durante 180 frames (~3 s), quieto y con un pulso cálido de luz marfil/ocre (sin efectos neón, §6.10). Con el rayo base (150 de daño), el Exvoto (250 HP) tambalea tras 1 disparo y el Cireneo (600 HP) tras 2.
- **Activación:** pulsar `L` a media/corta distancia (≤ 96 px de suelo) sobre el enemigo tambaleante más cercano, ejecutando la animación desde la dirección de entrada del héroe (8 ángulos).
- **Flujo:** el héroe queda invulnerable y bloqueado mientras transcurre la animación combinada (72 frames, ~1,2 s), la cámara acompaña suavemente hasta su posición final, y conserva 60 frames (~1 s) de invulnerabilidad con pulso marfil al terminar para reposicionarse. Al terminar, el enemigo muere de inmediato sin efectos estándar y el rayo del héroe queda recargado al instante (sin encender auras de reliquia que no se posean).
- **Variantes:**
  - **Exvoto:** agarre de muñecas, elevación y partición vertical en 96×96, dejando las dos mitades de cera en el suelo durante ~1 s (parpadeando al final).
  - **Cireneo (provisional hasta la ronda final A/B):** el héroe le arranca la cruz de la espalda, salta y lo atraviesa contra el suelo con ella (celda 116×116), dejando el cadáver atravesado en el suelo durante ~1 s antes de desaparecer.
  - **Ojo del Tribunal** (`walkthroughs/remate-ojo/`): el héroe le arranca de un tirón el farol que lleva sobre los hombros (su cabeza) y lo tira al suelo; el cuerpo descabezado se incorpora encorvado y, cuando le llega la patada, cae de espaldas muerto; al caer se le escurre la otra cabeza que lleva en la mano y queda junto al cadáver. Mismas reglas que el resto de ejecuciones (tambalea al 50 %, `L` a ≤96 px, invulnerabilidad en embestida y animación, muerte limpia, rayo cargado al instante, restos ~1 s). 38 fotogramas en 8 direcciones (celda 96×96), 152 frames de juego (~2,5 s).
- **Entrada con embestida previa:** la animación horneada empieza con el héroe a una distancia fija del enemigo (~30 px el Exvoto, ~42 px el Cireneo), pero `L` vale hasta 96 px. Al pulsar `L`, el héroe corre (~4 px por frame, `[TUNABLE-PLACEHOLDER]`, tope ~0,3 s) hasta el punto exacto donde empieza el remate, mirando al enemigo; si ya está más cerca, retrocede ese poco. Durante la embestida es invulnerable y no dispara, y el enemigo deja de tambalearse y espera quieto: el Exvoto se gira hacia el héroe (le agarra de frente) y el Cireneo le da la espalda (el héroe le arranca la cruz por detrás). Al llegar empieza la animación sin salto.
- **Cámara pegada al héroe durante el remate:** la cámara sigue los pies del héroe tal como aparecen en cada fotograma de la animación (interpolados entre fotogramas para que no dé tirones), en vez de deslizarse en línea recta del punto de partida al final.
- **Pendiente de balance:** tunear el alcance de detección, la ventana de tambaleo, feedback y el equilibrio de la recarga instantánea.

