konaste-updater-c
A download and update manager written in C for Konami's seven titles:
CLI ID	Game
sdvx	SOUND VOLTEX EXCEED GEAR コナステ
bombergirl	ボンバーガール
ddr	DanceDanceRevolution GRAND PRIX
iidx	beatmania IIDX INFINITAS
popn	pop'n music Lively
gitadora	GITADORA コナステ
nostalgia	ノスタルジア
The workflow mirrors the official updater:
1. Signed request to the API (SHA256(compressed_request || uint64_be(epoch_minutes) || salt)).
2. Fetch the resource_info manifest and verify its SHA-256 whenever the API provides one.
3. Parallel synchronization with per-file SHA-256 verification and atomic renaming from *.part.
Features
- A single binary for all seven games.
- Correct signing for konasteapp, plus dedicated support for IIDX INFINITAS.
- Configurable parallel downloads with retries and timeouts.
- SHA-256 verification and automatic skipping of files that are already up to date.
- Interface available in Spanish, English, and Japanese.
- Language selector built into the binary and into all three wrappers.
- Pause, resume, and clean shutdown through control files.
- Portable packages for Linux and Windows.
Downloads
Packages are built automatically with GitHub Actions:
OS	File	Contents
Linux x86_64	konaste-updater-linux-x86_64.tar.gz	Binary, libraries, CA bundle, run.sh, run.cmd, run.ps1
Windows x86_64	konaste-updater-windows-x86_64.zip	konaste-updater.exe, DLLs, CA bundle, run.cmd, run.ps1
Download them from Releases. If no Release is available yet, go to
Actions → Build portable packages → latest successful run → Artifacts.
When a v* tag is created, the workflow automatically attaches both archives to the Release.
Quick Start
Linux
tar -xzf konaste-updater-linux-x86_64.tar.gz
cd konaste-updater-linux-x86_64
./run.sh start sdvx ~/Games/SDVX 12 ja
./run.sh status
Windows
Extract konaste-updater-windows-x86_64.zip and use CMD or PowerShell:
run.cmd start sdvx "C:\Games\SDVX" 12 ja
run.cmd lang en
run.cmd status
.\run.ps1 start sdvx "C:\Games\SDVX" 12 ja
.\run.ps1 lang en
.\run.ps1 status
You can also run the binary with no arguments to open the interactive menu and choose a language:
=== IDIOMA / LANGUAGE / 言語 ===
 [1] Español
 [2] English
 [3] 日本語
Selecciona / Select / 選択 [1-3]:
Building from Source
Dependencies: libcurl, OpenSSL (libcrypto), and pthreads.
make
The Makefile detects whether the system provides libcurl.so or only libcurl.so.4.
Compatible curl headers are bundled in compat/ for systems without the curl development package installed.
Alternatively:
cmake -S . -B build && cmake --build build
Portable Linux Package
make portable
This generates:
dist/konaste-updater-linux-x86_64/
dist/konaste-updater-linux-x86_64.tar.gz
The binary uses RPATH=$ORIGIN/lib, copies all non-glibc shared libraries into lib/, and includes ca-bundle.crt. It only requires a glibc compatible with the architecture it was built on.
Portable Windows Package
From MSYS2 MINGW64:
bash scripts/package-windows.sh
This generates:
dist/konaste-updater-windows-x86_64/
dist/konaste-updater-windows-x86_64.zip
The ZIP includes konaste-updater.exe, the required DLLs, ca-bundle.crt, run.cmd, and run.ps1. The target machine does not need MSYS2, libcurl, or OpenSSL installed.
Continuous Integration
.github/workflows/build-portable.yml builds both packages:
- on every push to main;
- when a v* tag is created;
- manually via workflow_dispatch.
Artifacts are available under Actions. For v* tags, they are also attached to a Release.
CLI Usage
Full Update
./konaste-updater --game sdvx --output ~/Games/SDVX --jobs 12
Fetch Only the API XML Response
./konaste-updater --game ddr --mode 2 --save-response ddr_response.xml
The response is decoded from KBinXML/LZ77 into human-readable XML. You can also use --mode 5 to do this explicitly.
In modes 1, 2, and 5, if --save-response is not specified, the updater automatically saves the response to <game>.response.xml (for example, sdvx.response.xml). If --save-response is specified, that path is used instead.
API + Manifest Download, Without Game Files
./konaste-updater --game bombergirl --mode 3
Saves bombergirl.resource_info.bin in the current directory.
Synchronize from a Local Manifest
./konaste-updater --manifest sdvx.resource_info.bin --output ~/Games/SDVX --jobs 8
Direct Manifest with an Expected Hash
./konaste-updater --manifest-url https://example.com/resource_info.xml \
                  --manifest-hash 0123456789abcdef... \
                  --output ~/Games/Manifest
beatmania IIDX INFINITAS
Support is automatic: the program discovers endpoints via getServices, queries getServerClock, and calls getResourceInfo (needlessAuth/GetFile) using its own salt (fAwHp6G2FLPHN_ZGBhREJG5flt3hNu) and standard padded base64. The manifest is embedded in the response, so no signature needs to be provided manually:
./konaste-updater --game iidx --output ~/Games/INFINITAS --jobs 8
--signature and --salt remain available for debugging or to override the default values.
Main Options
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
--mode N                1=full, 2=API only, 3=API + manifest, 4=sync only, 5=save XML
--list-games            list supported games
-h, --help              show this help
Languages
The interface is available in Spanish, English, and Japanese:
./konaste-updater --lang es --help
./konaste-updater --lang en --help
./konaste-updater --lang ja --help
--language is an equivalent alias for --lang:
./konaste-updater --language ja --help
You can also set it with KONASTE_LANG:
KONASTE_LANG=ja ./konaste-updater --game sdvx --mode 2
The wrappers accept the language as the fourth parameter and provide a lang command with an interactive selector. The selected value is stored in .konaste-session/lang.txt and reused on subsequent runs:
./run.sh start sdvx ~/Games/SDVX 12 ja
./run.sh lang en
.\run.ps1 start sdvx "C:\Games\SDVX" 12 ja
.\run.ps1 lang en
run.cmd start sdvx "C:\Games\SDVX" 12 ja
run.cmd lang en
If no language is specified, KONASTE_LANG is used first, then the saved language, and finally es. In run.sh and run.ps1, you can also pass --lang or --language among the extra arguments.
Pause / Resume Downloads
All three wrappers expose the same commands: start, lang, pause, resume, stop, and status.
./run.sh start sdvx "$HOME/Games/SDVX" 12 ja
./run.sh pause
./run.sh status
./run.sh resume
./run.sh stop
The .konaste-session/ folder contains:
- pause.flag: while present, workers wait before starting the next file.
- stop.flag: while present, workers shut down cleanly.
- state.txt: progress (total, processed, downloaded, skipped, failed, bytes, paused, stopped).
- lang.txt: saved language.
- download.log: updater output.
Pausing takes effect between files: the file currently being downloaded finishes before the workers stop. On resume, the updater skips files that have already been verified. An interrupted partial file is downloaded again from scratch.
You can also control the binary directly:
./konaste-updater --game sdvx --output ~/Games/SDVX \
  --pause-file pause.flag --stop-file stop.flag --state-file state.txt
Technical Notes
- The six konasteapp games share the salt d4BK3JFREkH5WuyTVEJQ2jbS9h2-df4D and protocol 2020090800.
- INFINITAS uses a different stack (eac2dx/infinitas/APIEX/servletex2/...), protocol P2D:2015091800, and standard padded base64.
- For INFINITAS, the API's hash field identifies the resource_info; it is not the SHA-256 of the embedded KBinXML bytes, so it is displayed but not treated as that hash.
- Use this tool only with game copies you own, and in compliance with Konami's terms of service.
Repository Structure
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
.gitignore excludes build/, dist/, .konaste-session/, and generated binaries. Packages are distributed as artifacts or Release assets, not as versioned source.
