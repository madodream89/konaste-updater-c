# konaste-updater-c

# Credits
https://gitgud.io/kordny/bonga-python-updater

A download and update manager written in C for Konami's seven titles:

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

1. Signed request to the API (`SHA256(compressed_request || uint64_be(epoch_minutes) || salt)`).
2. Fetch the `resource_info` manifest and verify its SHA-256 whenever the API supplies one.
3. Parallel synchronization with per-file SHA-256 verification and atomic rename from `*.part`.

## Features

- A single binary for all seven games.
- Correct signing for `konasteapp`, plus dedicated support for IIDX INFINITAS.
- Configurable parallel downloads with retries and timeouts.
- SHA-256 verification and skipping of files that are already up to date.
- Interface available in **Spanish**, **English**, and **Japanese**.
- Language selector inside the binary itself and in all three wrappers.
- Pause, resume, and clean shutdown through control files.
- Portable packages for **Linux** and **Windows**.

## Downloads

Packages are built automatically with GitHub Actions:

| OS | File | Contents |
| --- | --- | --- |
| Linux x86_64 | `konaste-updater-linux-x86_64.tar.gz` | Binary, libraries, CA bundle, `run.sh`, `run.cmd`, `run.ps1` |
| Windows x86_64 | `konaste-updater-windows-x86_64.zip` | `konaste-updater.exe`, DLLs, CA bundle, `run.cmd`, `run.ps1` |

Download them from **Releases**. If there is no Release yet, go to
**Actions → Build portable packages → latest successful run → Artifacts**.

When a `v*` tag is created, the workflow attaches both archives to the Release
automatically.

## Quick start

### Linux

```sh
tar -xzf konaste-updater-linux-x86_64.tar.gz
cd konaste-updater-linux-x86_64
./run.sh start sdvx ~/Games/SDVX 12 ja
./run.sh status
```

### Windows

Extract `konaste-updater-windows-x86_64.zip` and use CMD or PowerShell:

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

You can also run the binary with no arguments to open the interactive menu and
choose a language:

```text
=== IDIOMA / LANGUAGE / 言語 ===
 [1] Español
 [2] English
 [3] 日本語
Selecciona / Select / 選択 [1-3]:
```

## Building from source

Dependencies: `libcurl`, OpenSSL (`libcrypto`), and pthreads.

```sh
make
```

The Makefile detects whether the system provides `libcurl.so` or only
`libcurl.so.4`. Compatible curl headers are bundled in `compat/` for systems
without the curl development package installed.

Alternatively:

```sh
cmake -S . -B build && cmake --build build
```

### Portable Linux package

```sh
make portable
```

It creates:

```text
dist/konaste-updater-linux-x86_64/
dist/konaste-updater-linux-x86_64.tar.gz
```

The binary uses `RPATH=$ORIGIN/lib`, copies all non-glibc shared libraries into
`lib/`, and bundles `ca-bundle.crt`. The only requirement is a glibc compatible
with the architecture it was built for.

### Portable Windows package

From **MSYS2 MINGW64**:

```bash
bash scripts/package-windows.sh
```

It creates:

```text
dist/konaste-updater-windows-x86_64/
dist/konaste-updater-windows-x86_64.zip
```

The ZIP includes `konaste-updater.exe`, the required DLLs, `ca-bundle.crt`,
`run.cmd`, and `run.ps1`. The target machine does not need MSYS2, libcurl, or
OpenSSL installed.

### Continuous integration

`.github/workflows/build-portable.yml` builds both packages:

- on every push to `main`;
- when a `v*` tag is created;
- manually via `workflow_dispatch`.

Artifacts are available under **Actions**. For `v*` tags they are also attached
to a Release.

## CLI usage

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

Support is automatic: the program discovers the endpoints through `getServices`,
queries `getServerClock`, and calls `getResourceInfo` (`needlessAuth/GetFile`)
using its own salt (`fAwHp6G2FLPHN_ZGBhREJG5flt3hNu`) and standard padded base64.
The manifest is embedded in the response, so no signature needs to be supplied
manually:

```sh
./konaste-updater --game iidx --output ~/Games/INFINITAS --jobs 8
```

`--signature` and `--salt` remain available for debugging or to override the
defaults.

## Main options

```text
--game ID               sdvx, bombergirl, ddr, iidx, popn, gitadora, nostalgia
--output DIR            destination directory
--manifest FILE         local manifest (offline mode)
--manifest-url URL      download the manifest directly
--manifest-hash HEX     expected SHA-256 of the manifest
--save-response FILE    save the API response as XML
--signature HEX         override the Eacnet signature
--salt TEXT             override the signature salt
--protocol TEXT         override protocol_version
--api-url URL           override the API endpoint
--user-agent TEXT       HTTP User-Agent
--proxy URL             HTTP(S) proxy
--lang, --language CODE language: es, en, ja (or KONASTE_LANG)
--pause-file FILE       pause while this file exists
--stop-file FILE        shut down cleanly while this file exists
--state-file FILE       write progress for resume scripts
--jobs N                parallel downloads, 1-64 (default: 8)
--timeout N             HTTP timeout in seconds (default: 30)
--retries N             HTTP retries (default: 3)
--no-verify             skip SHA-256 checks for existing files
--dry-run               list actions without downloading
--quiet                 reduce output
--mode N                1=full, 2=API only, 3=API + manifest, 4=sync only
--list-games            list supported games
-h, --help              show this help
```

## Languages

The interface is available in Spanish, English, and Japanese:

```sh
./konaste-updater --lang es --help
./konaste-updater --lang en --help
./konaste-updater --lang ja --help
```

`--language` is an equivalent alias for `--lang`:

```sh
./konaste-updater --language ja --help
```

It can also be set with `KONASTE_LANG`:

```sh
KONASTE_LANG=ja ./konaste-updater --game sdvx --mode 2
```

The wrappers accept the language as the fourth parameter and provide a `lang`
command with an interactive selector. The value is stored in
`.konaste-session/lang.txt` and reused on subsequent runs:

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

If no language is specified, `KONASTE_LANG` is used first, then the saved
language, and finally `es`. In `run.sh` and `run.ps1` you can also pass `--lang`
or `--language` among the extra arguments.

## Pause and resume downloads

All three wrappers expose the same commands: `start`, `lang`, `pause`, `resume`,
`stop`, and `status`.

```sh
./run.sh start sdvx "$HOME/Games/SDVX" 12 ja
./run.sh pause
./run.sh status
./run.sh resume
./run.sh stop
```

The `.konaste-session/` folder contains:

- `pause.flag`: while present, workers wait before starting the next file.
- `stop.flag`: while present, workers shut down cleanly.
- `state.txt`: progress (`total`, `processed`, `downloaded`, `skipped`, `failed`, `bytes`, `paused`, `stopped`).
- `lang.txt`: saved language.
- `download.log`: updater output.

Pausing takes effect **between files**: the current file finishes before the
workers stop. When resumed, the updater skips files that have already been
verified. An interrupted partial file is downloaded again from scratch.

You can also control the binary directly:

```sh
./konaste-updater --game sdvx --output ~/Games/SDVX \
  --pause-file pause.flag --stop-file stop.flag --state-file state.txt
```

## Technical notes

- The six `konasteapp` games share the salt
  `d4BK3JFREkH5WuyTVEJQ2jbS9h2-df4D` and protocol `2020090800`.
- INFINITAS uses a different stack (`eac2dx/infinitas/APIEX/servletex2/...`),
  the `P2D:2015091800` protocol, and standard padded base64.
- For INFINITAS, the API's `hash` field identifies the `resource_info`; it is
  not the SHA-256 of the embedded KBinXML bytes, so it is displayed but not
  treated as that hash.
- Use this tool only with game copies you own, and in compliance with Konami's
  terms of service.

## Repository structure

```text
include/            public headers
src/                C implementation
compat/curl/        compatible curl headers
scripts/            portable packaging scripts
.github/workflows/  automated package builds
run.sh              Linux wrapper
run.cmd             Windows CMD wrapper
run.ps1             PowerShell wrapper
Makefile            build and `make portable`
CMakeLists.txt      CMake build
```

`.gitignore` excludes `build/`, `dist/`, `.konaste-session/`, and generated
binaries. Packages are distributed as artifacts or Release assets, not as
versioned source.

## Publishing on GitHub

If you upload the content manually through the web interface, include the
source code and scripts, but not `build/`, `dist/`, or `.konaste-session/`.

If you do it from the command line:

```sh
cd konaste-updater-c
git config user.name "YOUR_NAME"
git config user.email "YOUR_EMAIL"
git commit -m "Initial import: portable Konaste updater with i18n and wrappers"
git branch -M main
git remote add origin https://github.com/YOUR_USERNAME/YOUR_REPO.git
git push -u origin main
```

Then create a tag to generate the Release with both packages:

```sh
git tag v1.0.0
git push origin v1.0.0
```
