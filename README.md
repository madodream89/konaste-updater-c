# konaste-updater-c

A C downloader and update manager for Konami's seven titles:

| CLI ID | Game |
| --- | --- |
| `sdvx` | SOUND VOLTEX EXCEED GEAR コナステ |
| `bombergirl` | ボンバーガール |
| `ddr` | DanceDanceRevolution GRAND PRIX |
| `iidx` | beatmania IIDX INFINITAS |
| `popn` | pop'n music Lively |
| `gitadora` | GITADORA コナステ |
| `nostalgia` | ノスタルジア |

The workflow mirrors the official updater:

1. Signed request to the Eacnet API (`SHA256(compressed_request || uint64_be(epoch_minutes) || salt)`).
2. Manifest download (`resource_info`) with SHA-256 verification whenever the API provides a hash.
3. Parallel synchronization of every file, with per-file SHA-256 checks and atomic writes through `*.part`.

## Building

Dependencies: `libcurl`, OpenSSL (`libcrypto`), and pthreads.

```sh
make
```

The Makefile automatically detects whether the system provides `libcurl.so` or only `libcurl.so.4`. Curl 8.13-compatible headers are bundled in `compat/` for systems without the curl development package installed.

Alternatively:

```sh
cmake -S . -B build && cmake --build build
```

### Portable Linux bundle

To produce a folder that does not require libcurl or OpenSSL to be installed:

```sh
make portable
```

It creates:

```text
dist/konaste-updater-linux-x86_64/
dist/konaste-updater-linux-x86_64.tar.gz
```

The binary uses `RPATH=$ORIGIN/lib`; all shared libraries except glibc are copied into `lib/`, and `ca-bundle.crt` is bundled for HTTPS. The only requirement is a glibc compatible with the architecture it was built for.

```sh
tar -xzf dist/konaste-updater-linux-x86_64.tar.gz
cd konaste-updater-linux-x86_64
./run.sh start sdvx ~/Games/SDVX 12
```

## Usage

With no arguments, the interactive menu opens. The first step lets you choose a language (Spanish, English, or Japanese), and that choice applies to the rest of the menu.

### Full update

```sh
./konaste-updater --game sdvx --output ~/Games/SDVX --jobs 12
```

### Fetch only the API XML response

```sh
./konaste-updater --game ddr --mode 2 --save-response ddr_response.xml
```

The response is decoded from KBinXML/LZ77 into human-readable XML.

### API and manifest only (no game files)

```sh
./konaste-updater --game bombergirl --mode 3
```

Saves `bombergirl.resource_info.bin` in the current directory.

### Synchronize from a local manifest

```sh
./konaste-updater --manifest sdvx.resource_info.bin --output ~/Games/SDVX --jobs 8
```

### Direct manifest URL with an expected hash

```sh
./konaste-updater --manifest-url https://example.com/resource_info.xml \
                  --manifest-hash 0123456789abcdef... \
                  --output ~/Games/Manifest
```

### beatmania IIDX INFINITAS

INFINITAS support is automatic: the program discovers the endpoints through `getServices`, queries `getServerClock`, and calls `getResourceInfo` (`needlessAuth/GetFile`) with its own salt (`fAwHp6G2FLPHN_ZGBhREJG5flt3hNu`) and standard padded base64. The manifest is embedded in the response, so no signature needs to be supplied manually:

```sh
./konaste-updater --game iidx --output ~/Games/INFINITAS --jobs 8
```

`--signature` and `--salt` remain available for debugging or to override the defaults.

## Main options

```
--game ID            sdvx, bombergirl, ddr, iidx, popn, gitadora, nostalgia
--output DIR         destination directory
--manifest FILE      local manifest (offline mode)
--manifest-url URL   fetch the manifest directly from a URL
--manifest-hash HEX  expected SHA-256 of the manifest
--save-response FILE save the API response as XML
--signature HEX      override the Eacnet signature
--salt TEXT          override the signature salt
--protocol TEXT      override protocol_version
--api-url URL        override the API endpoint
--user-agent TEXT    HTTP User-Agent
--proxy URL          HTTP(S) proxy
--lang, --language CODE  language: es, en, ja (or KONASTE_LANG)
--jobs N             parallel downloads (default: 8, max: 64)
--timeout N          HTTP timeout in seconds (default: 30)
--retries N          HTTP retries (default: 3)
--no-verify          skip SHA-256 checks for already downloaded files
--dry-run            list actions without downloading
--quiet              reduce output
--mode N             1=full, 2=API only, 3=API + manifest, 4=sync only
--list-games         list supported games
```

## Languages

The interface is available in Spanish, English, and Japanese:

```sh
./konaste-updater --lang es --help
./konaste-updater --lang en --help
./konaste-updater --lang ja --help
```

`--language` is an alias for `--lang`:

```sh
./konaste-updater --language ja --help
```

You can also set it via the `KONASTE_LANG` environment variable:

```sh
KONASTE_LANG=ja ./konaste-updater --game sdvx --mode 2
```

When you run `./konaste-updater` without arguments, the binary displays a language selector before the menu:

```text
=== IDIOMA / LANGUAGE / 言語 ===
 [1] Español
 [2] English
 [3] 日本語
Selecciona / Select / 選択 [1-3]:
```

All three wrappers accept the language as a parameter and provide a `lang` command with an interactive selector. The selected language is stored in `.konaste-session/lang.txt` and reused on subsequent runs:

```sh
./run.sh start sdvx ~/Games/SDVX 12 ja
./run.sh lang en
.\run.ps1 start sdvx "C:\Games\SDVX" 12 ja
.\run.ps1 lang en
run.cmd start sdvx "C:\Games\SDVX" 12 ja
run.cmd lang en
```

If you omit the language, `KONASTE_LANG` takes priority, followed by the saved language; if neither is set, `es` is used. Within the wrappers, you can pass `--lang` or its alias `--language` among the extra arguments.

## Pause and resume downloads

Three wrappers expose the same commands (`start`, `lang`, `pause`, `resume`, `stop`, `status`):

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

The wrappers create a `.konaste-session/` folder containing:

- `pause.flag`: while present, workers wait before picking up the next file.
- `stop.flag`: while present, workers shut down cleanly.
- `state.txt`: progress (`total`, `processed`, `downloaded`, `skipped`, `failed`, `bytes`, `paused`, `stopped`).
- `download.log`: updater output.

Pausing takes effect **between files**: the file currently downloading finishes before the workers stop. When you resume, the updater runs again and skips every file that has already been verified, so it continues where it left off. An interrupted partial file is downloaded again from scratch.

You can also control the binary directly:

```sh
./konaste-updater --game sdvx --output ~/Games/SDVX \
  --pause-file pause.flag --stop-file stop.flag --state-file state.txt
```

## Notes

- The six `konasteapp` titles share the salt `d4BK3JFREkH5WuyTVEJQ2jbS9h2-df4D` and protocol `2020090800`.
- INFINITAS uses a different stack (`eac2dx/infinitas/APIEX/servletex2/...`), the `P2D:2015091800` protocol, and standard padded base64.
- For INFINITAS, the API's `hash` field identifies the `resource_info`; it is not the SHA-256 of the embedded KBinXML bytes. The program displays it but does not treat it as that hash.
- Use this tool only with game copies you own, and in compliance with Konami's terms of service.
