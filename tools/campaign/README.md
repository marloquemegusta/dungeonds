# Simulador de campaña (ARPG)

Calcula duración, experiencia, nivel y jefes de una propuesta de campaña y la pinta sobre el póster. Corre en el PC; no compila ni toca la ROM. Son estimaciones: el recorrido es "perfecto" y el combate sale de un modelo (`parametros.json`).

## Probar una propuesta nueva
1. Crear `propuestas/<id>.json`. Para cambiar solo una parte, usar `"hereda": "campana-demo"` y escribir solo las claves que cambian (se sustituyen enteras). Formato: `CONTRATO.md`, «Propuesta».
   - Otra mezcla de enemigos: `poblacion.listas` (por peldaño) o `poblacion.salas` (sala y bloque).
   - Jefes: `jefes.<id>.vida` y `.escolta`.
   - Datos de otra rama del juego: clave `fuentes` con la raíz de ese worktree.
2. Desde `tools/campaign/`:

```powershell
python campana.py propuestas/campana-demo.json propuestas/<id>.json --out <carpeta>
```

Sale `<carpeta>/campana.html` (autocontenido, para móvil; la primera propuesta es la principal y se comparan las dos) y un `resultado_<id>.json` por propuesta. Tarda menos de dos minutos.

## Supuestos de combate y ritmos
En `parametros.json`, con su explicación al lado. Otro juego de supuestos: `--parametros otro.json`.

## Fondo del mapa
`fondos/mapa_c.jpg` ya está hecho. Solo hay que repetirlo si cambia el mapa: `python fondo.py` (necesita los renders de ambiente del póster en `tools/poster/render_amb/`, no versionados).

## Subagente
Encargo suficiente para un Sonnet: «Crea la propuesta <cambios> en `tools/campaign/propuestas/`, ejecuta `campana.py` contra `campana-demo` y resume duración, nivel ante cada jefe y veredictos».

## Propuesta B y supuestos ajustados
`propuestas/campana-B.json` (tres penitencias, Misa opcional) y `propuestas/parametros-campana-B.json` (supuestos de combate ajustados para ella). Su clave `fuentes` apunta a `C:\codexlocal\dungeonds\.worktrees\campana`; cámbiala si ese worktree está en otra ruta.

```powershell
python campana.py propuestas/campana-B.json --parametros propuestas/parametros-campana-B.json --out <carpeta>
```

## Comparar con una partida real
1. Jugar con la ROM de la campaña (escribe el registro en la tarjeta) y bajarlo:
   `powershell -NonInteractive -ExecutionPolicy Bypass -File C:\codexlocal\skills\agentic-ds-dev\scripts\fetch-device-log.ps1 -ProjectPath <worktree> -RemoteFile /dungeonds_campana.log`
2. Con el `resultado_<id>.json` que dejó `campana.py` (ya trae la estimación):

```powershell
python compara_log.py <registro.log> <carpeta>/resultado_campana-B.json --out <carpeta>
```

Imprime las tablas (duración real contra rápido/normal/completista, por misión, minuto de cada hito, nivel ante cada jefe, muertes y en qué ritmo cae el jugador) y escribe `comparacion.html` (autocontenido) y `comparacion.txt`. Formato del registro: cabecera de `compara_log.py`. Ejemplo inventado para probar: `ejemplos/campana_ejemplo.log`.
