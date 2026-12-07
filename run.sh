#!/usr/bin/env bash
# Wrapper with pause/resume/stop and language selection for konaste-updater.
set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
find_system_ca() {
    local c
    for c in \
        "${KONASTE_CA_BUNDLE:-}" \
        "$SCRIPT_DIR/ca-bundle.crt" \
        /etc/ssl/certs/ca-certificates.crt \
        /etc/pki/tls/certs/ca-bundle.crt \
        /etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem \
        /etc/ssl/ca-bundle.pem \
        /etc/ssl/cert.pem; do
        if [ -n "$c" ] && [ -f "$c" ]; then
            printf '%s\n' "$c"
            return 0
        fi
    done
    return 1
}

if [ -z "${KONASTE_CA_BUNDLE:-}" ]; then
    _ca="$(find_system_ca || true)"
    if [ -n "$_ca" ]; then
        export KONASTE_CA_BUNDLE="$_ca"
    fi
fi
SESSION="${KONASTE_SESSION:-$SCRIPT_DIR/.konaste-session}"
BIN="${KONASTE_UPDATER:-$SCRIPT_DIR/konaste-updater}"

mkdir -p "$SESSION"
PAUSE="$SESSION/pause.flag"
STOP="$SESSION/stop.flag"
STATE="$SESSION/state.txt"
ARGS="$SESSION/args.txt"
LANG_FILE="$SESSION/lang.txt"
PID="$SESSION/download.pid"
LOG="$SESSION/download.log"

usage() {
    cat <<EOF
Uso:
  $0 start <game> <output> [jobs] [es|en|ja] [extra args...]
  $0 lang [es|en|ja]
  $0 export-ca [ruta-destino]
  $0 fix-ca
  $0 pause
  $0 resume
  $0 stop
  $0 status

Ejemplo:
  $0 start sdvx "$HOME/Games/SDVX" 12 ja
  $0 lang en
  $0 export-ca ./ca-bundle.crt
  $0 fix-ca
  $0 pause
  $0 resume
  $0 status

Variables opcionales:
  KONASTE_UPDATER    ruta al binario (por defecto $BIN)
  KONASTE_SESSION    carpeta de estado (por defecto $SESSION)
  KONASTE_LANG       idioma inicial si no se guardó uno con 'lang'
  KONASTE_CA_BUNDLE  ruta al bundle CA (auto-detectado si no se define)
EOF
}

normalize_lang() {
    case "${1:-}" in
        es|spanish|español|espanyol) printf 'es\n' ;;
        en|english)                  printf 'en\n' ;;
        ja|jp|japanese|日本語)       printf 'ja\n' ;;
        *) return 1 ;;
    esac
}

choose_lang() {
    cat <<'EOF' >&2
=== IDIOMA / LANGUAGE / 言語 ===
 [1] Español
 [2] English
 [3] 日本語
EOF
    local choice=""
    printf 'Selecciona / Select / 選択 [1-3]: ' >&2
    read -r choice || return 1
    case "$choice" in
        1) printf 'es\n' ;;
        2) printf 'en\n' ;;
        3) printf 'ja\n' ;;
        *) normalize_lang "$choice" || return 1 ;;
    esac
}

current_lang() {
    if [ -n "${KONASTE_LANG:-}" ] && normalize_lang "$KONASTE_LANG"; then
        return 0
    fi
    if [ -f "$LANG_FILE" ] && normalize_lang "$(cat "$LANG_FILE")"; then
        return 0
    fi
    printf 'es\n'
}

set_lang() {
    local requested="${1:-}" normalized=""
    if [ -z "$requested" ]; then
        normalized="$(choose_lang)" || return 1
    else
        normalized="$(normalize_lang "$requested")" || {
            echo "Idioma no válido: $requested (usa es, en o ja)"
            return 2
        }
    fi
    printf '%s\n' "$normalized" > "$LANG_FILE"
    echo "Idioma guardado: $normalized"
}

is_running() {
    [ -f "$PID" ] && kill -0 "$(cat "$PID" 2>/dev/null)" 2>/dev/null
}

save_args() {
    printf '%s\n' "$@" > "$ARGS"
}

launch() {
    if [ ! -f "$ARGS" ]; then
        echo "No hay sesión guardada. Ejecuta primero: $0 start <game> <output>"
        return 1
    fi
    rm -f "$PAUSE" "$STOP"
    mapfile -t saved_args < "$ARGS"
    nohup "$BIN" "${saved_args[@]}" > "$LOG" 2>&1 &
    echo $! > "$PID"
    echo "Descarga iniciada (PID $(cat "$PID")). Log: $LOG"
}

start() {
    [ $# -ge 2 ] || { usage; return 2; }
    local game="$1" output="$2" jobs="8" lang=""
    shift 2
    if [ $# -gt 0 ] && [[ "$1" =~ ^[0-9]+$ ]]; then
        jobs="$1"
        shift
    fi
    if [ $# -gt 0 ] && normalize_lang "$1" >/dev/null 2>&1; then
        lang="$(normalize_lang "$1")"
        shift
    fi

    local -a extra=()
    while [ $# -gt 0 ]; do
        case "$1" in
            --lang|--language)
                if [ $# -lt 2 ]; then
                    echo "falta valor para $1"
                    return 2
                fi
                lang="$(normalize_lang "$2")" || {
                    echo "Idioma no válido: $2 (usa es, en o ja)"
                    return 2
                }
                shift 2 ;;
            *)
                extra+=("$1")
                shift ;;
        esac
    done

    [ -n "$lang" ] || lang="$(current_lang)"
    save_args --game "$game" --output "$output" --jobs "$jobs" \
        --language "$lang" \
        --pause-file "$PAUSE" --stop-file "$STOP" --state-file "$STATE" \
        "${extra[@]}"
    launch
}

pause() {
    if is_running; then
        : > "$PAUSE"
        echo "Pausa solicitada. Se aplicará al terminar el archivo actual."
    else
        echo "No hay descarga en curso."
    fi
}

resume() {
    if is_running; then
        if [ -f "$STOP" ]; then
            echo "Hay una parada pendiente; espera a que el proceso termine y vuelve a ejecutar resume."
            return 1
        fi
        rm -f "$PAUSE"
        echo "Descarga reanudada."
    else
        echo "No hay proceso activo; reiniciando desde el último manifiesto verificado..."
        launch
    fi
}

stop() {
    if is_running; then
        : > "$STOP"
        rm -f "$PAUSE"
        echo "Parada solicitada."
        for _ in $(seq 1 20); do
            is_running || break
            sleep 0.5
        done
        if is_running; then
            kill "$(cat "$PID")" 2>/dev/null || true
            echo "Proceso terminado por fuerza después del timeout."
        fi
    else
        echo "No hay descarga en curso."
    fi
}

status() {
    if is_running; then
        echo "Proceso: activo (PID $(cat "$PID"))"
    else
        echo "Proceso: detenido"
    fi
    [ -f "$PAUSE" ] && echo "Pausa:   sí" || echo "Pausa:   no"
    [ -f "$STOP" ] && echo "Parada:  sí" || echo "Parada:  no"
    if [ -f "$LANG_FILE" ]; then
        echo "Idioma:  $(cat "$LANG_FILE")"
    else
        echo "Idioma:  no guardado (por defecto es)"
    fi
    if [ -f "$STATE" ]; then
        echo "Progreso:"
        cat "$STATE"
    else
        echo "Progreso: sin datos todavía"
    fi
}

resolve_ca_source() {
    local c
    for c in \
        "$SCRIPT_DIR/ca-bundle.crt" \
        /etc/pki/tls/certs/ca-bundle.crt \
        /etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem \
        /etc/ssl/certs/ca-certificates.crt \
        /etc/ssl/ca-bundle.pem \
        /etc/ssl/cert.pem; do
        if [ -n "$c" ] && [ -f "$c" ]; then
            printf '%s\n' "$c"
            return 0
        fi
    done
    return 1
}

export_ca() {
    local dest="${1:-$PWD/ca-bundle.crt}"
    local source=""
    source="$(resolve_ca_source || true)"
    if [ -z "$source" ]; then
        echo "No se encontró un CA bundle para exportar."
        return 1
    fi
    if [ -e "$dest" ] && [ "$(cd "$(dirname "$dest")" && pwd)/$(basename "$dest")" = "$(cd "$(dirname "$source")" && pwd)/$(basename "$source")" ]; then
        echo "El destino es el mismo archivo de origen: $dest"
        return 0
    fi
    mkdir -p "$(dirname "$dest")"
    cp -f "$source" "$dest"
    echo "CA bundle exportado:"
    echo "  Origen:  $source"
    echo "  Destino: $dest"
    echo
    echo "Puedes usarlo así:"
    echo "  KONASTE_CA_BUNDLE='$dest' $BIN --game sdvx --output ~/Games/SDVX"
}

fix_ca() {
    local target="/etc/ssl/certs/ca-certificates.crt"
    local source=""
    source="$(resolve_ca_source || true)"
    if [ -z "$source" ]; then
        echo "No se encontró un CA bundle del sistema."
        return 1
    fi
    # Preferir el CA del sistema como origen del enlace; si no hay, usar el incluido.
    local sys_source=""
    for sys_source in \
        /etc/pki/tls/certs/ca-bundle.crt \
        /etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem \
        /etc/ssl/ca-bundle.pem \
        /etc/ssl/cert.pem; do
        [ -f "$sys_source" ] && break
        sys_source=""
    done
    if [ -n "$sys_source" ]; then
        source="$sys_source"
    fi

    if [ -f "$target" ]; then
        echo "Ya existe: $target"
        echo "No se necesita reparación."
        return 0
    fi

    echo "Se va a reparar la ruta del CA bundle esperada por konaste-updater."
    echo "  Destino (enlace): $target"
    echo "  Origen:           $source"
    echo
    echo "Esto crea un enlace (symlink); no reemplaza el certificado del sistema."
    mkdir -p /etc/ssl/certs 2>/dev/null || true
    if ln -sf "$source" "$target" 2>/dev/null; then
        echo "Listo. CA bundle reparado."
        return 0
    fi
    echo "Se requieren permisos de administrador (sudo)."
    if command -v sudo >/dev/null 2>&1; then
        sudo mkdir -p /etc/ssl/certs
        sudo ln -sf "$source" "$target"
        echo "Listo. CA bundle reparado."
        return 0
    fi
    echo "No se pudo crear el enlace. Ejecuta manualmente como root:"
    echo "  mkdir -p /etc/ssl/certs && ln -sf '$source' '$target'"
    return 1
}

case "${1:-help}" in
    start)     shift; start "$@" ;;
    lang)      shift; set_lang "$@" ;;
    export-ca) shift; export_ca "$@" ;;
    fix-ca)    shift; fix_ca "$@" ;;
    pause)     pause ;;
    resume)    resume ;;
    stop)      stop ;;
    status)    status ;;
    help|-h|--help) usage ;;
    *) usage; exit 2 ;;
esac
