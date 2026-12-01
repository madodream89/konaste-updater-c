#!/usr/bin/env bash
# Builds a self-contained Windows x86_64 directory: EXE + DLLs + wrappers.
# Run this from MSYS2 MINGW64 (see .github/workflows/build-portable.yml).
# For cross builds from Linux, override CC/CFLAGS/INCLUDES/LDFLAGS/LDLIBS,
# STRIP, CA_BUNDLE and WINDOWS_DLLS (space-separated DLL paths).
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

CC="${CC:-}"
if [ -z "$CC" ]; then
    if command -v x86_64-w64-mingw32-gcc >/dev/null 2>&1; then
        CC=x86_64-w64-mingw32-gcc
    else
        CC=gcc
    fi
fi

CFLAGS="${CFLAGS:--O2 -std=c11 -Wall -Wextra -pthread -D_GNU_SOURCE}"
INCLUDES="${INCLUDES:--Iinclude -Icompat}"
LDFLAGS="${LDFLAGS:-}"
LDLIBS="${LDLIBS:--lcurl -lssl -lcrypto -lwinpthread}"
STRIP="${STRIP:-strip}"
TARGET="konaste-updater.exe"

echo "Compilando $TARGET con $CC ..."
"$CC" $CFLAGS $INCLUDES -o "$TARGET" src/*.c $LDFLAGS $LDLIBS

DIST="$ROOT/dist/konaste-updater-windows-x86_64"
ZIP="$DIST.zip"
rm -rf "$DIST" "$ZIP"
mkdir -p "$DIST"

cp "$TARGET" "$DIST/"
cp "$ROOT/run.cmd" "$DIST/"
cp "$ROOT/run.ps1" "$DIST/"
cp "$ROOT/README.md" "$DIST/"
if [ -f "$ROOT/README.en.md" ]; then
    cp "$ROOT/README.en.md" "$DIST/"
fi
"$STRIP" "$DIST/$TARGET" 2>/dev/null || true

# curl/OpenSSL on Windows can use a bundled CA file instead of the system store.
for candidate in \
    "${CA_BUNDLE:-}" \
    "${KONASTE_CA_BUNDLE:-}" \
    /mingw64/ssl/certs/ca-bundle.crt \
    /etc/ssl/certs/ca-bundle.crt \
    /etc/ssl/certs/ca-certificates.crt; do
    if [ -n "$candidate" ] && [ -f "$candidate" ]; then
        cp -L "$candidate" "$DIST/ca-bundle.crt"
        break
    fi
done

# Explicit DLL list for cross builds (Linux host). MSYS2 builds use ldd below.
if [ -n "${WINDOWS_DLLS:-}" ]; then
    for dll in $WINDOWS_DLLS; do
        if [ -f "$dll" ]; then
            cp -L "$dll" "$DIST/"
        else
            echo "AVISO: DLL no encontrada: $dll" >&2
        fi
    done
fi

# Copy every non-system DLL next to the EXE so it runs without MSYS2 installed.
if command -v ldd >/dev/null 2>&1; then
    { ldd "$TARGET" 2>/dev/null || true; } | awk '
        {
            for (i = 1; i <= NF; i++) {
                if ($i == "=>") { print $(i + 1); break }
            }
        }
    ' | sort -u | while IFS= read -r lib; do
        case "$lib" in
            ""|not|/c/Windows/*|/c/windows/*|*/KERNEL32.dll|*/kernel32.dll|*/USER32.dll|*/user32.dll) continue ;;
        esac
        [ -f "$lib" ] || continue
        cp -L "$lib" "$DIST/"
    done
fi

cat > "$DIST/PORTABLE.txt" <<'EOF'
Paquete portable para Windows x86_64.

 Ejecuta:
   run.cmd start sdvx "C:\Games\SDVX" 12 ja
   run.cmd lang en

 O con PowerShell:
   .\run.ps1 start sdvx "C:\Games\SDVX" 12 ja
   .\run.ps1 lang en

 El idioma también se elige dentro del binario: ejecuta konaste-updater.exe
 sin argumentos y selecciona español, inglés o japonés.

 No necesita instalar MSYS2: los DLL están junto al EXE. Se incluye
 ca-bundle.crt para HTTPS. Los envoltorios añaden la carpeta lib al PATH
 si existe.
EOF

(cd "$ROOT/dist" && zip -rq "$(basename "$DIST").zip" "$(basename "$DIST")")

echo "Paquete portable de Windows creado:"
echo "  $DIST"
echo "  $ZIP"
