# Escalado, botín y pasivas de la demo (diseño)

Entrega solo de diseño: no hay cambios en el juego ni capturas. Todo está escrito en `DESIGN.md` (§5 «Escalado y botín»); lo retirado, en `DESIGN-ARCHIVE.md`.

## Qué cambia

1. **Escalado y botín.** Los enemigos no escalan; la dificultad sale de la composición del grupo y de combos de enemigos que se ayudan. Solo los objetos suben daño, alcance y efectos. El nivel da vida y maná base (+80 / +10), abre engarces, permite equipar reliquias de más nivel y abre pasivas nuevas; regeneración y velocidad solo con Pecho. Las cifras de reliquia están acotadas (común +10 % a nivel 1, ~+300 % a nivel 30). La rareza depende del tipo de enemigo y es fija en todo el juego. El nivel de lo que cae sale de una campana ±2 alrededor del peldaño del grupo. La catedral completa es el bioma 1, con 3 tramos; los grupos de los tramos 2 y 3 son tentativos y se ajustarán en salas de prueba con 3 builds. Enemigos nuevos previstos: escalón 2 del Ojo, escalón 2 del Cireneo y el jefe «el Paso».
2. **Gramática de pasivas.** Una pasiva es cuándo + estado + cifra. Estados nuevos: Sentencia y Charco. Una escalera de tipos da el nivel mínimo de cada pasiva.
3. **Pasivas de la demo.** 10 (8 normales + 2 legendarias); las legendarias solo llevan su pasiva, sin líneas. La Lanza de Longinos pasa a legendaria; Absolución sustituye a la recarga de serie; Zarza, Auto de Fe y otras van al banco. En la campaña, M4 entrega Juicio en vez de Zarza y la Capilla con llave da la Ampolla del Santo Óleo (legendaria) en vez de la Llaga Abierta.
4. **Cifras viejas corregidas:** tambaleo al 25 % (no 50 %), Rayo 100 (no 150), argumento del Glifo con Exvoto de 250.

## Referencias (Artifacts)

- [Gramática de pasivas](https://claude.ai/artifact/7s4fCgrMMmWeTxjHRGi3X4)
- [Catálogo de grupos de la catedral](https://claude.ai/artifact/Bu2T6RdYPVrJW5koGjwJGx)
- [Grimorio de balance](https://claude.ai/artifact/EL1EnPcEhMvjxU3hSC1AUi)
- [Árbol de reliquias](https://claude.ai/artifact/LyrJEExmbv9e4qjQsNZr4K)
- [Esqueleto del juego completo](https://claude.ai/artifact/PvZddfASVxvGudyALKseHB) (borrador; no aprobado en lo que contradiga lo anterior)

## Verificado y pendiente

Verificado: solo revisión de los documentos. Pendiente: todo está sin programar. Fallos del código sin arreglar: la ficha de Ejecución muestra 50 de daño (el combo es 10/10/18); la Capilla con llave daba una Llaga rara de nivel 1; la fórmula de rareza sube con el nivel (a nivel 30 daría 60 % de legendarias); `DESIGN.md` §10 describe algunos grupos distintos del código (p. ej. Puesto) y el tope de peldaño es 5 en el juego y 4 en el documento. Siguiente paso: brief de una mini ROM de laboratorio (elegir grupo y build débil/fuerte/muy fuerte al arrancar, desde el nivel 6).
