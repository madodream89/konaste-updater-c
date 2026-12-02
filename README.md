# konaste-updater-c

Gestor de descargas/actualizaciones escrito en C para los siete títulos de Konami:

| ID CLI | Juego |
| --- | --- |
| `sdvx` | SOUND VOLTEX EXCEED GEAR コナステ |
| `bombergirl` | ボンバーガール |
| `ddr` | DanceDanceRevolution GRAND PRIX |
| `iidx` | beatmania IIDX INFINITAS |
| `popn` | pop'n music Lively |
| `gitadora` | GITADORA コナステ |
| `nostalgia` | ノスタルジア |

El flujo sigue el mismo esquema que el updater oficial:

1. Petición firmada a la API (`SHA256(compressed_request || uint64_be(minutos_epoch) || salt)`).
2. Obtención del manifiesto `resource_info` y verificación de su SHA-256 cuando la API la proporciona.
3. Sincronización paralela con verificación SHA-256 por archivo y renombrado atómico desde `*.part`.

## Características

- Un solo binario para los siete juegos.
- Firma correcta para `konasteapp` y soporte específico para IIDX INFINITAS.
- Descargas paralelas configurables, con reintentos y timeout.
- Verificación SHA-256 y omisión de archivos ya actualizados.
- Interfaz en **español**, **inglés** y **japonés**.
- Selector de idioma dentro del propio binario y en los tres envoltorios.
- Pausa, reanudación y parada limpia mediante archivos de control.
- Paquetes portables para **Linux** y **Windows**.

## Descargas

Los paquetes se generan automáticamente con GitHub Actions:

| Sistema | Archivo | Contenido |
| --- | --- | --- |
| Linux x86_64 | `konaste-updater-linux-x86_64.tar.gz` | Binario, librerías, CA, `run.sh`, `run.cmd`, `run.ps1` |
| Windows x86_64 | `konaste-updater-windows-x86_64.zip` | `konaste-updater.exe`, DLL, CA, `run.cmd`, `run.ps1` |

Descárgalos desde **Releases**. Si todavía no hay un Release, entra en
**Actions → Build portable packages → último run correcto → Artifacts**.

Al crear un tag `v*`, el workflow adjunta ambos archivos al Release
automáticamente.

## Inicio rápido

### Linux

```sh
tar -xzf konaste-updater-linux-x86_64.tar.gz
cd konaste-updater-linux-x86_64
./run.sh start sdvx ~/Games/SDVX 12 ja
./run.sh status
```

### Windows

Descomprime `konaste-updater-windows-x86_64.zip` y usa CMD o PowerShell:

```bat
run.cmd start sdvx "C:\Games\SDVX" 12 ja
run.cmd lang en
run.cmd status
```

```powershell
.\run.ps1 start sdvx "C:\Games\SDVX" 12 ja
.\run.ps1 lang en
.\run.ps1 status
```

También puedes ejecutar el binario sin argumentos para abrir el menú
interactivo y elegir idioma:

```text
=== IDIOMA / LANGUAGE / 言語 ===
 [1] Español
 [2] English
 [3] 日本語
Selecciona / Select / 選択 [1-3]:
```

## Compilación desde el código fuente

Dependencias: `libcurl`, OpenSSL (`libcrypto`) y pthreads.

```sh
make
```

El Makefile detecta si el sistema tiene `libcurl.so` o solo `libcurl.so.4`.
Se incluyen cabeceras compatibles de curl en `compat/` para sistemas sin el
paquete de desarrollo de curl instalado.

Alternativamente:

```sh
cmake -S . -B build && cmake --build build
```

### Paquete portable para Linux

```sh
make portable
```

Genera:

```text
dist/konaste-updater-linux-x86_64/
dist/konaste-updater-linux-x86_64.tar.gz
```

El binario usa `RPATH=$ORIGIN/lib`, copia las librerías compartidas no glibc en
`lib/` e incluye `ca-bundle.crt`. Las librerías de sistema/glibc se excluyen
intencionadamente del paquete para que funcione en distintas distribuciones
Linux. Solo requiere una glibc compatible con la arquitectura donde se compiló.

### Paquete portable para Windows

Desde **MSYS2 MINGW64**:

```bash
bash scripts/package-windows.sh
```

Genera:

```text
dist/konaste-updater-windows-x86_64/
dist/konaste-updater-windows-x86_64.zip
```

El ZIP incluye `konaste-updater.exe`, los DLL necesarios, `ca-bundle.crt`,
`run.cmd` y `run.ps1`. El equipo destino no necesita MSYS2, libcurl ni OpenSSL
instalados.

### Integración continua

`.github/workflows/build-portable.yml` construye ambos paquetes:

- en cada push a `main`;
- al crear un tag `v*`;
- manualmente mediante `workflow_dispatch`.

Los artefactos quedan disponibles en **Actions**. En tags `v*` también se
adjuntan a un Release.

## Uso de la CLI

### Actualización completa

```sh
./konaste-updater --game sdvx --output ~/Games/SDVX --jobs 12
```

### Progreso de descarga

Mientras se descargan archivos, el actualizador muestra una línea en vivo:

```text
[########------------]  40%  2.4 MiB/s  0:12/0:30  (4/10)
```

- `40%`: progreso total.
- `2.4 MiB/s`: velocidad de descarga actual.
- `0:12/0:30`: tiempo transcurrido / tiempo total estimado.
- `(4/10)`: archivos procesados / archivos totales.

En una terminal interactiva la línea se actualiza en el sitio. En un log no
interactivo se imprime cada 5 segundos. Al terminar la sincronización, el
resumen muestra además el tiempo total transcurrido y la velocidad media de
descarga.

### Solo obtener la respuesta XML de la API

```sh
./konaste-updater --game ddr --mode 2 --save-response ddr_response.xml
```

La respuesta se decodifica de KBinXML/LZ77 a XML legible. También puedes usar
`--mode 5` para hacer lo mismo de forma explícita.

En modos `1`, `2` y `5`, si no indicas `--save-response`, el updater guarda
automáticamente la respuesta en `<juego>.response.xml` (por ejemplo,
`sdvx.response.xml`). Si indicas `--save-response`, se usa esa ruta.

### API + descarga del manifiesto, sin archivos del juego

```sh
./konaste-updater --game bombergirl --mode 3
```

Guarda `bombergirl.resource_info.bin` en el directorio actual.

### Sincronizar desde un manifiesto local

```sh
./konaste-updater --manifest sdvx.resource_info.bin --output ~/Games/SDVX --jobs 8
```

### Manifiesto directo con hash esperado

```sh
./konaste-updater --manifest-url https://example.com/resource_info.xml \
                  --manifest-hash 0123456789abcdef... \
                  --output ~/Games/Manifest
```

### beatmania IIDX INFINITAS

El soporte es automático: el programa descubre los endpoints con `getServices`,
consulta `getServerClock` y llama a `getResourceInfo`
(`needlessAuth/GetFile`) usando su propia salt
(`fAwHp6G2FLPHN_ZGBhREJG5flt3hNu`) y base64 estándar con padding. El manifiesto
viene embebido en la respuesta, por lo que no hace falta proporcionar una firma
manualmente:

```sh
./konaste-updater --game iidx --output ~/Games/INFINITAS --jobs 8
```

`--signature` y `--salt` siguen disponibles para depuración o para sobrescribir
los valores por defecto.

## Opciones principales

```text
--game ID               sdvx, bombergirl, ddr, iidx, popn, gitadora, nostalgia
--output DIR            carpeta de destino
--manifest FILE         manifiesto local (modo offline)
--manifest-url URL      descargar manifiesto directamente
--manifest-hash HEX     SHA-256 esperado del manifiesto
--save-response FILE    guardar la respuesta de la API como XML
--signature HEX         sobrescribir firma Eacnet
--salt TEXT             sobrescribir salt de la firma
--protocol TEXT         sobrescribir protocol_version
--api-url URL           sobrescribir endpoint de la API
--user-agent TEXT       User-Agent HTTP
--proxy URL             proxy HTTP(S)
--lang, --language CODE idioma: es, en, ja (o KONASTE_LANG)
--pause-file FILE       pausar mientras exista este archivo
--stop-file FILE        detener de forma limpia mientras exista
--state-file FILE       escribir progreso para scripts de resume
--jobs N                descargas paralelas, 1-64 (por defecto 8)
--timeout N             timeout HTTP en segundos (por defecto 30)
--retries N             reintentos HTTP (por defecto 3)
--no-verify             no comprobar SHA-256 de archivos existentes
--dry-run               listar acciones sin descargar
--quiet                 menos salida
--mode N                1=completo, 2=solo API, 3=API+manifiesto, 4=solo sync, 5=guardar XML
--list-games            listar juegos soportados
-h, --help              esta ayuda
```

## Idiomas

La interfaz está disponible en español, inglés y japonés:

```sh
./konaste-updater --lang es --help
./konaste-updater --lang en --help
./konaste-updater --lang ja --help
```

`--language` es un alias equivalente a `--lang`:

```sh
./konaste-updater --language ja --help
```

También se puede fijar con `KONASTE_LANG`:

```sh
KONASTE_LANG=ja ./konaste-updater --game sdvx --mode 2
```

Los envoltorios aceptan el idioma como cuarto parámetro y tienen el comando
`lang` con selector interactivo. El valor se guarda en
`.konaste-session/lang.txt` y se reutiliza:

```sh
./run.sh start sdvx ~/Games/SDVX 12 ja
./run.sh lang en
```

```powershell
.\run.ps1 start sdvx "C:\Games\SDVX" 12 ja
.\run.ps1 lang en
```

```bat
run.cmd start sdvx "C:\Games\SDVX" 12 ja
run.cmd lang en
```

Si no se indica el idioma, se usa `KONASTE_LANG`, después el idioma guardado y,
si no hay ninguno, `es`. En `run.sh` y `run.ps1` también se pueden pasar
`--lang` o `--language` entre los argumentos extra.

## Pausar / reanudar descargas

Los tres envoltorios tienen los mismos comandos:
`start`, `lang`, `pause`, `resume`, `stop` y `status`.

```sh
./run.sh start sdvx "$HOME/Games/SDVX" 12 ja
./run.sh pause
./run.sh status
./run.sh resume
./run.sh stop
```

La carpeta de sesión `.konaste-session/` contiene:

- `pause.flag`: mientras existe, los workers esperan antes del siguiente archivo.
- `stop.flag`: mientras existe, los workers terminan de forma limpia.
- `state.txt`: progreso (`total`, `processed`, `downloaded`, `skipped`, `failed`, `bytes`, `paused`, `stopped`).
- `lang.txt`: idioma guardado.
- `download.log`: salida del updater.

La pausa se aplica **entre archivos**: el archivo actual termina antes de
detenerse. Al reanudar, el updater omite los archivos ya verificados. Un archivo
parcial interrumpido se descarga de nuevo desde cero.

También se puede controlar directamente el binario:

```sh
./konaste-updater --game sdvx --output ~/Games/SDVX \
  --pause-file pause.flag --stop-file stop.flag --state-file state.txt
```

## Notas técnicas

- Los seis juegos `konasteapp` comparten la salt
  `d4BK3JFREkH5WuyTVEJQ2jbS9h2-df4D` y el protocolo `2020090800`.
- INFINITAS usa otro stack (`eac2dx/infinitas/APIEX/servletex2/...`), protocolo
  `P2D:2015091800` y base64 estándar con padding.
- En INFINITAS, el campo `hash` de la API identifica el `resource_info`; no es
  el SHA-256 de los bytes KBinXML embebidos, así que se muestra pero no se usa
  como si lo fuera.
- Usa esta herramienta únicamente con copias de juegos que te pertenezcan y
  respetando los términos de servicio de Konami.

## Estructura del repositorio

```text
include/            cabeceras públicas
src/                implementación en C
compat/curl/        cabeceras curl compatibles
scripts/            scripts de empaquetado portable
.github/workflows/  compilación automática de paquetes
run.sh              envoltorio Linux
run.cmd             envoltorio CMD de Windows
run.ps1             envoltorio PowerShell
Makefile            compilación y make portable
CMakeLists.txt      compilación con CMake
```

`.gitignore` excluye `build/`, `dist/`, `.konaste-session/` y los binarios
generados. Los paquetes se distribuyen como artefactos o archivos de Release,
no como código versionado.

## Publicar en GitHub

Si subes el contenido manualmente desde la web, incluye el código y los scripts,
pero no `build/`, `dist/` ni `.konaste-session/`.

Si lo haces por línea de comandos:

```sh
cd konaste-updater-c
git config user.name "TU_NOMBRE"
git config user.email "TU_EMAIL"
git commit -m "Initial import: portable Konaste updater with i18n and wrappers"
git branch -M main
git remote add origin https://github.com/TU_USUARIO/TU_REPO.git
git push -u origin main
```

Después crea un tag para generar el Release con ambos paquetes:

```sh
git tag v1.0.0
git push origin v1.0.0
```
