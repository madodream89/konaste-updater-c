#!/usr/bin/env bash
# Builds a self-contained Linux directory: binary + bundled shared libraries.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BIN="$ROOT/konaste-updater"
ARCH="$(uname -m)"
DIST="$ROOT/dist/konaste-updater-linux-$ARCH"

if [ ! -x "$BIN" ]; then
    echo "No se encontró $BIN; ejecuta make primero." >&2
    exit 1
fi

rm -rf "$DIST"
mkdir -p "$DIST/lib"

cp "$BIN" "$DIST/"
cp "$ROOT/run.sh" "$DIST/"
cp "$ROOT/run.cmd" "$DIST/"
cp "$ROOT/run.ps1" "$DIST/"
cp "$ROOT/README.md" "$DIST/"
if [ -f "$ROOT/README.en.md" ]; then
    cp "$ROOT/README.en.md" "$DIST/"
fi
chmod +x "$DIST/run.sh"
strip "$DIST/konaste-updater" 2>/dev/null || true

# Ship a CA bundle so HTTPS works on minimal systems too.
for candidate in \
    /etc/ssl/certs/ca-certificates.crt \
    /etc/pki/tls/certs/ca-bundle.crt \
    /etc/ssl/cert.pem; do
    if [ -f "$candidate" ]; then
        cp -L "$candidate" "$DIST/ca-bundle.crt"
        break
    fi
done
if [ ! -f "$DIST/ca-bundle.crt" ]; then
    echo "AVISO: no se encontró un bundle de CA; HTTPS usará el sistema." >&2
fi

# Copy the entire non-glibc dependency closure next to the binary.
ldd "$BIN" | awk '
    {
        for (i = 1; i <= NF; i++) {
            if ($i == "=>") { print $(i + 1); break }
        }
        if ($1 ~ /^\//) print $1
    }
' | sort -u | while IFS= read -r lib; do
    case "$lib" in
        *linux-vdso.so*|*/libc.so.*|*/ld-linux*|*/libm.so.*|*/libdl.so.*|*/libpthread.so.*|*/librt.so.*|*/libutil.so.*|*/libresolv.so.*|*/libanl.so.*|*/libnss_*) continue ;;
    esac
    [ -f "$lib" ] || continue
    cp -L "$lib" "$DIST/lib/"
done

cat > "$DIST/PORTABLE.txt" <<EOF
Paquete portable para Linux ($ARCH).

 Ejecuta:
   ./run.sh start sdvx ~/Games/SDVX 12 ja
   ./run.sh lang en

 El idioma también se elige dentro del binario: ejecuta './konaste-updater'
 sin argumentos y selecciona español, inglés o japonés.

 Se incluyen run.cmd y run.ps1 para Windows con el mismo selector de idioma.

 No necesita instalar libcurl ni OpenSSL: las librerías están en ./lib y el
 binario usa RPATH \$ORIGIN/lib. Se incluye ca-bundle.crt para HTTPS.

 Requiere glibc compatible con $ARCH (la misma baseline que el sistema donde
 se compiló).
EOF

tar -czf "$DIST.tar.gz" -C "$ROOT/dist" "$(basename "$DIST")"

echo "Paquete portable creado:"
echo "  $DIST"
echo "  $DIST.tar.gz"
