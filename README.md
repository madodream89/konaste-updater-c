# konaste-updater-c

Descargador / gestor de actualizaciones en C para los siete títulos de Konami:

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

1. Petición firmada a la API de Eacnet (`SHA256(compressed_request || uint64_be(minutos_epoch) || salt)`).
2. Descarga del manifiesto (`resource_info`) y verificación de su SHA-256 cuando la API la proporciona.
3. Sincronización paralela de todos los archivos, con verificación SHA-256 de cada uno y descarga atómica vía `*.part`.

## Compilación

Dependencias: `libcurl`, OpenSSL (`libcrypto`) y pthreads.

```sh
make
```

El Makefile detecta automáticamente si el sistema tiene `libcurl.so` o solo `libcurl.so.4`. Se incluyen cabeceras compatibles de curl 8.13 en `compat/` para sistemas sin el paquete de desarrollo de curl instalado.

Alternativamente:

```sh
cmake -S . -B build && cmake --build build
```

### Paquete portable para Linux

Para crear una carpeta que no necesita instalar libcurl/OpenSSL:

```sh
make portable
```

Genera:

```text
dist/konaste-updater-linux-x86_64/
dist/konaste-updater-linux-x86_64.tar.gz
```

El binario usa `RPATH=$ORIGIN/lib`, se copian todas las librerías compartidas
(no glibc) en `lib/` y se incluye `ca-bundle.crt` para HTTPS. Solo necesita una
glibc compatible con la arquitectura donde se compiló.

```sh
tar -xzf dist/konaste-updater-linux-x86_64.tar.gz
cd konaste-updater-linux-x86_64
./run.sh start sdvx ~/Games/SDVX 12
```

## Uso

Sin argumentos se abre el menú interactivo. El primer paso permite elegir el
idioma (español, inglés o japonés); esa selección se aplica al resto del menú.

### Actualización completa

```sh
./konaste-updater --game sdvx --output ~/Games/SDVX --jobs 12
```

### Solo obtener la respuesta XML de la API

```sh
./konaste-updater --game ddr --mode 2 --save-response ddr_response.xml
```

La respuesta se decodifica de KBinXML/LZ77 a XML legible.

### API + descarga del manifiesto (sin descargar los archivos del juego)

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

El soporte de INFINITAS es automático: el programa descubre los endpoints con
`getServices`, consulta `getServerClock` y llama a `getResourceInfo`
(`needlessAuth/GetFile`) usando su propia salt (`fAwHp6G2FLPHN_ZGBhREJG5flt3hNu`)
y base64 estándar con padding. El manifiesto viene embebido en la respuesta, por
lo que no es necesario proporcionar una firma manualmente:

```sh
./konaste-updater --game iidx --output ~/Games/INFINITAS --jobs 8
```

`--signature` y `--salt` siguen disponibles para depuración o para sobrescribir
los valores por defecto.

## Opciones principales

```
--game ID            sdvx, bombergirl, ddr, iidx, popn, gitadora, nostalgia
--output DIR         carpeta de destino
--manifest FILE      manifiesto local (modo offline)
--manifest-url URL   descargar manifiesto directamente
--manifest-hash HEX  SHA-256 esperado del manifiesto
--save-response FILE guardar la respuesta de la API como XML
--signature HEX      sobrescribir firma Eacnet
--salt TEXT          sobrescribir salt de la firma
--protocol TEXT      sobrescribir protocol_version
--api-url URL        sobrescribir endpoint de la API
--user-agent TEXT    User-Agent HTTP
--proxy URL          proxy HTTP(S)
--lang, --language CODE  idioma: es, en, ja (o KONASTE_LANG)
--jobs N             descargas paralelas (por defecto 8, máximo 64)
--timeout N          timeout HTTP en segundos (por defecto 30)
--retries N          reintentos HTTP (por defecto 3)
--no-verify          no comprobar SHA-256 de archivos ya descargados
--dry-run            listar acciones sin descargar
--quiet              menos salida
--mode N             1=completo, 2=solo API, 3=API+manifiesto, 4=solo sync
--list-games         listar juegos soportados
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

También se puede fijar con la variable de entorno `KONASTE_LANG`:

```sh
KONASTE_LANG=ja ./konaste-updater --game sdvx --mode 2
```

Si ejecutas `./konaste-updater` sin argumentos, el propio binario muestra el
selector de idioma antes del menú:

```text
=== IDIOMA / LANGUAGE / 言語 ===
 [1] Español
 [2] English
 [3] 日本語
Selecciona / Select / 選択 [1-3]:
```

Los tres envoltorios aceptan el idioma como parámetro y también incluyen el
comando `lang` con selector interactivo. El idioma elegido se guarda en
`.konaste-session/lang.txt` y se reutiliza en futuras ejecuciones:

```sh
./run.sh start sdvx ~/Games/SDVX 12 ja
./run.sh lang en
.\run.ps1 start sdvx "C:\Games\SDVX" 12 ja
.\run.ps1 lang en
run.cmd start sdvx "C:\Games\SDVX" 12 ja
run.cmd lang en
```

Si omites el idioma, se usa `KONASTE_LANG`, después el idioma guardado y, si no
hay ninguno, `es`. Dentro de los envoltorios puedes usar `--lang` o su alias
`--language` entre los argumentos extra.

## Pausar / reanudar descargas

Se incluyen tres envoltorios con los mismos comandos (`start`, `lang`, `pause`,
`resume`, `stop`, `status`):

```sh
./run.sh start sdvx "$HOME/Games/SDVX" 12
./run.sh pause
./run.sh status
./run.sh resume
```

```powershell
.\run.ps1 start sdvx "C:\Games\SDVX" 12
.\run.ps1 pause
.\run.ps1 status
.\run.ps1 resume
```

```bat
run.cmd start sdvx "C:\Games\SDVX" 12
run.cmd pause
run.cmd status
run.cmd resume
```

Los envoltorios crean una carpeta de sesión `.konaste-session/` con:

- `pause.flag`: mientras existe, los workers esperan antes de coger el siguiente archivo.
- `stop.flag`: mientras existe, los workers terminan de forma limpia.
- `state.txt`: progreso (`total`, `processed`, `downloaded`, `skipped`, `failed`, `bytes`, `paused`, `stopped`).
- `download.log`: salida del updater.

La pausa se aplica **entre archivos**: el archivo que se está descargando
termina antes de detenerse. Al reanudar, el updater vuelve a ejecutarse y omite
todos los archivos ya verificados, así que continúa desde donde se quedó. Un
archivo parcial interrumpido se vuelve a descargar desde cero.

También se puede controlar el binario directamente:

```sh
./konaste-updater --game sdvx --output ~/Games/SDVX \
  --pause-file pause.flag --stop-file stop.flag --state-file state.txt
```

## Notas

- Los seis juegos `konasteapp` comparten la salt
  `d4BK3JFREkH5WuyTVEJQ2jbS9h2-df4D` y el protocolo `2020090800`.
- INFINITAS usa otro stack (`eac2dx/infinitas/APIEX/servletex2/...`), protocolo
  `P2D:2015091800` y base64 estándar con padding.
- Para INFINITAS, el campo `hash` de la API identifica el `resource_info`; no es
  el SHA-256 de los bytes KBinXML embebidos, así que el programa lo muestra pero
  no lo usa como si fuera ese hash.
- Usa esta herramienta únicamente con copias de juegos que te pertenezcan y
  respetando los términos de servicio de Konami.

## Subir a GitHub

El repo ya está inicializado en `main` con los archivos preparados. Solo falta
configurar tu identidad, hacer el commit y añadir el remoto:

```sh
cd /home/mirai/konaste-updater-c
git config user.name "TU_NOMBRE"
git config user.email "TU_EMAIL"
git commit -m "Initial konaste-updater C implementation"
git remote add origin https://github.com/TU_USUARIO/TU_REPO.git
git push -u origin main
```

`.gitignore` excluye `build/`, `dist/`, sesiones y binarios generados. Para
distribuir el ejecutable portable, sube `dist/konaste-updater-linux-*.tar.gz` a
una *Release* de GitHub; así no hace falta versionar librerías en el repo.
