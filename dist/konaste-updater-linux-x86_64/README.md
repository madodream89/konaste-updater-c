# konaste-updater-c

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

The workflow follows the same approach as the official updater:

1. Send a signed API request (`SHA256(compressed_request || uint64_be(epoch_minutes) || salt)`).
2. Fetch the `resource_info` manifest and verify its SHA-256 when the API provides one.
3. Synchronize files in parallel with per-file SHA-256 verification and atomic rename from `*.part`.

## Features

- A single binary for all seven games.
- Correct signing for `konasteapp` and dedicated support for IIDX INFINITAS.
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

When a `v*` tag is created, the workflow automatically attaches both files to the Release.

## Quick Start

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

You can also run the binary without arguments to open the interactive menu and choose a language:

```text
=== IDIOMA / LANGUAGE / 言語 ===
 [1] Español
 [2] English
 [3] 日本語
Selecciona / Select / 選択 [1-3]:
```

## Building from Source

Dependencies: `libcurl`, OpenSSL (`libcrypto`), and pthreads.

```sh
make
```

The Makefile detects whether the system has `libcurl.so` or only `libcurl.so.4`.
Compatible curl headers are included in `compat/` for systems without the curl development package installed.

Alternatively:

```sh
cmake -S . -B build && cmake --build build
```

### Portable Linux Package

```sh
make portable
```

It generates:

```text
dist/konaste-updater-linux-x86_64/
dist/konaste-updater-linux-x86_64.tar.gz
```

The binary uses `RPATH=$ORIGIN/lib`, copies non-glibc shared libraries into
`lib/`, and includes `ca-bundle.crt`. System/glibc libraries are intentionally
excluded from the bundle so the package works across different Linux
distributions. It only requires a glibc compatible with the architecture where
it was compiled.

### Portable Windows Package

From **MSYS2 MINGW64**:

```bash
bash scripts/package-windows.sh
```

It generates:

```text
dist/konaste-updater-windows-x86_64/
dist/konaste-updater-windows-x86_64.zip
```

The ZIP includes `konaste-updater.exe`, the required DLLs and their transitive
dependencies, `ca-bundle.crt`, `run.cmd`, and `run.ps1`. The target machine does
not need MSYS2, libcurl, or OpenSSL installed.

### Continuous Integration

`.github/workflows/build-portable.yml` builds both packages:

- on every push to `main`;
- when a `v*` tag is created;
- manually via `workflow_dispatch`.

Artifacts are available in **Actions**. For `v*` tags they are also attached to
a Release.

## CLI Usage

### Full Update

```sh
./konaste-updater --game sdvx --output ~/Games/SDVX --jobs 12
```

### Download Progress

While files are downloading, the updater prints a live line:

```text
[########------------]  40%  2.4 MiB/s  0:12/0:30  (4/10)
```

- `40%`: overall progress.
- `2.4 MiB/s`: current download speed.
- `0:12/0:30`: elapsed time / estimated total time.
- `(4/10)`: files processed / total files.

In an interactive terminal the line is refreshed in place. In a non-interactive
log it is printed every 5 seconds. When synchronization finishes, the summary
also shows the total elapsed time and the average download speed.

### Fetch Only the API XML Response

```sh
./konaste-updater --game ddr --mode 2 --save-response ddr_response.xml
```

The response is decoded from KBinXML/LZ77 into readable XML. You can also use
`--mode 5` to do the same thing explicitly.

In modes `1`, `2`, and `5`, if you do not specify `--save-response`, the updater
automatically saves the response to `<game>.response.xml` (for example,
`sdvx.response.xml`). If you specify `--save-response`, that path is used.

### API + Manifest Download, Without Game Files

```sh
./konaste-updater --game bombergirl --mode 3
```

Saves `bombergirl.resource_info.bin` in the current directory.

### Sync from a Local Manifest

```sh
./konaste-updater --manifest sdvx.resource_info.bin --output ~/Games/SDVX --jobs 8
```

### Direct Manifest with Expected Hash

```sh
./konaste-updater --manifest-url https://example.com/resource_info.xml \
                  --manifest-hash 0123456789abcdef... \
                  --output ~/Games/Manifest
```

### beatmania IIDX INFINITAS

Support is automatic: the program discovers endpoints with `getServices`,
queries `getServerClock`, and calls `getResourceInfo`
(`needlessAuth/GetFile`) using its own salt
(`fAwHp6G2FLPHN_ZGBhREJG5flt3hNu`) and standard padded base64. The manifest is
embedded in the response, so no signature needs to be supplied manually:

```sh
./konaste-updater --game iidx --output ~/Games/INFINITAS --jobs 8
```

`--signature` and `--salt` remain available for debugging or to override the
default values.

## Main Options

```text
--game ID               sdvx, bombergirl, ddr, iidx, popn, gitadora, nostalgia
--output DIR            destination folder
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
--stop-file FILE        stop cleanly while this file exists
--state-file FILE       write progress for resume scripts
--jobs N                parallel downloads, 1-64 (default 8)
--timeout N             HTTP timeout in seconds (default 30)
--retries N             HTTP retries (default 3)
--no-verify             skip SHA-256 checks for existing files
--dry-run               list actions without downloading
--quiet                 less output
--mode N                1=full, 2=API only, 3=API+manifest, 4=sync only, 5=save XML
--list-games            list supported games
-h, --help              this help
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

The wrappers accept the language as the fourth parameter and include the `lang`
command with an interactive selector. The value is saved in
`.konaste-session/lang.txt` and reused:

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
language, and if neither is set, `es`. In `run.sh` and `run.ps1`, you can also
pass `--lang` or `--language` among the extra arguments.

## Pause / Resume Downloads

All three wrappers have the same commands: `start`, `lang`, `pause`, `resume`,
`stop`, and `status`.

```sh
./run.sh start sdvx "$HOME/Games/SDVX" 12 ja
./run.sh pause
./run.sh status
./run.sh resume
./run.sh stop
```

The `.konaste-session/` session folder contains:

- `pause.flag`: while it exists, workers wait before the next file.
- `stop.flag`: while it exists, workers exit cleanly.
- `state.txt`: progress (`total`, `processed`, `downloaded`, `skipped`, `failed`, `bytes`, `paused`, `stopped`).
- `lang.txt`: saved language.
- `download.log`: updater output.

Pausing takes effect **between files**: the current file finishes before
stopping. When resuming, the updater skips files that have already been
verified. An interrupted partial file is downloaded again from scratch.

You can also control the binary directly:

```sh
./konaste-updater --game sdvx --output ~/Games/SDVX \
  --pause-file pause.flag --stop-file stop.flag --state-file state.txt
```

## Technical Notes

- The six `konasteapp` games share the salt
  `d4BK3JFREkH5WuyTVEJQ2jbS9h2-df4D` and the protocol `2020090800`.
- INFINITAS uses a different stack (`eac2dx/infinitas/APIEX/servletex2/...`), the
  `P2D:2015091800` protocol, and standard padded base64.
- For INFINITAS, the API's `hash` field identifies the `resource_info`; it is not
  the SHA-256 of the embedded KBinXML bytes, so it is displayed but not used as
  if it were.
- Use this tool only with game copies you own and in compliance with Konami's
  terms of service.

## Repository Structure

```text
include/            public headers
src/                C implementation
compat/curl/        compatible curl headers
scripts/            portable packaging scripts
.github/workflows/  automatic package builds
run.sh              Linux wrapper
run.cmd             Windows CMD wrapper
run.ps1             PowerShell wrapper
Makefile            build and `make portable`
CMakeLists.txt      CMake build
```

`.gitignore` excludes `build/`, `dist/`, `.konaste-session/`, and generated
binaries. Packages are distributed as artifacts or Release files, not as
versioned code.

## Publishing to GitHub

If you upload the content manually from the web, include the code and scripts,
but not `build/`, `dist/`, or `.konaste-session/`.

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
