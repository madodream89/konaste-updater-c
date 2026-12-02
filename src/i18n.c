#include "i18n.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define strcasecmp _stricmp
#else
#include <strings.h>
#endif

typedef struct {
    const char *key;
    const char *es;
    const char *en;
    const char *ja;
} Entry;

/* Format specifiers must be identical in all three languages. */
static const Entry entries[] = {
    {"usage_title", "Uso: %s [opciones]\n\n", "Usage: %s [options]\n\n", "使い方: %s [オプション]\n\n"},
    {"usage_game", "  --game ID            sdvx, bombergirl, ddr, iidx, popn, gitadora, nostalgia\n", "  --game ID            sdvx, bombergirl, ddr, iidx, popn, gitadora, nostalgia\n", "  --game ID            sdvx, bombergirl, ddr, iidx, popn, gitadora, nostalgia\n"},
    {"usage_output", "  --output DIR         carpeta donde se sincronizan los archivos\n", "  --output DIR         destination directory\n", "  --output DIR         ファイルの保存先ディレクトリ\n"},
    {"usage_manifest", "  --manifest FILE      usar un manifiesto local (modo offline)\n", "  --manifest FILE      use a local manifest (offline mode)\n", "  --manifest FILE      ローカルのマニフェストを使う（オフライン）\n"},
    {"usage_manifest_url", "  --manifest-url URL   descargar el manifiesto directamente\n", "  --manifest-url URL   download the manifest directly\n", "  --manifest-url URL   マニフェストを直接ダウンロードする\n"},
    {"usage_manifest_hash", "  --manifest-hash HEX  SHA-256 esperado del manifiesto\n", "  --manifest-hash HEX  expected SHA-256 of the manifest\n", "  --manifest-hash HEX  マニフェストの期待SHA-256\n"},
    {"usage_save_response", "  --save-response FILE guardar la respuesta XML de la API\n", "  --save-response FILE save the API response as XML\n", "  --save-response FILE APIレスポンスをXMLで保存する\n"},
    {"usage_signature", "  --signature HEX      sobrescribir firma Eacnet (no necesario para INFINITAS)\n", "  --signature HEX      override Eacnet signature (not needed for INFINITAS)\n", "  --signature HEX      Eacnet署名を上書き（INFINITASでは不要）\n"},
    {"usage_salt", "  --salt TEXT          sobrescribir salt de la firma\n", "  --salt TEXT          override signature salt\n", "  --salt TEXT          署名ソルトを上書きする\n"},
    {"usage_protocol", "  --protocol TEXT      sobrescribir protocol_version\n", "  --protocol TEXT      override protocol_version\n", "  --protocol TEXT      protocol_versionを上書きする\n"},
    {"usage_api_url", "  --api-url URL        sobrescribir endpoint de la API\n", "  --api-url URL        override API endpoint\n", "  --api-url URL        APIエンドポイントを上書きする\n"},
    {"usage_user_agent", "  --user-agent TEXT    User-Agent HTTP\n", "  --user-agent TEXT    HTTP User-Agent\n", "  --user-agent TEXT    HTTP User-Agent\n"},
    {"usage_proxy", "  --proxy URL          proxy HTTP(S)\n", "  --proxy URL          HTTP(S) proxy\n", "  --proxy URL          HTTP(S)プロキシ\n"},
    {"usage_lang", "  --lang, --language CODE  idioma: es, en, ja (o KONASTE_LANG)\n", "  --lang, --language CODE  language: es, en, ja (or KONASTE_LANG)\n", "  --lang, --language CODE  言語: es, en, ja（またはKONASTE_LANG）\n"},
    {"usage_pause_file", "  --pause-file FILE    pausar mientras exista este archivo\n", "  --pause-file FILE    pause while this file exists\n", "  --pause-file FILE    このファイルが存在する間一時停止する\n"},
    {"usage_stop_file", "  --stop-file FILE     detener de forma limpia mientras exista\n", "  --stop-file FILE     stop cleanly while this file exists\n", "  --stop-file FILE     このファイルが存在する間、正常に停止する\n"},
    {"usage_state_file", "  --state-file FILE    escribir progreso (para scripts de resume)\n", "  --state-file FILE    write progress (for resume scripts)\n", "  --state-file FILE    進捗を書き出す（再開スクリプト用）\n"},
    {"usage_jobs", "  --jobs N             descargas paralelas (por defecto 8)\n", "  --jobs N             parallel downloads (default 8)\n", "  --jobs N             並列ダウンロード数（既定8）\n"},
    {"usage_timeout", "  --timeout N          timeout HTTP en segundos (por defecto 30)\n", "  --timeout N          HTTP timeout in seconds (default 30)\n", "  --timeout N          HTTPタイムアウト秒（既定30）\n"},
    {"usage_retries", "  --retries N          reintentos HTTP (por defecto 3)\n", "  --retries N          HTTP retries (default 3)\n", "  --retries N          HTTPリトライ回数（既定3）\n"},
    {"usage_no_verify", "  --no-verify          no comprobar hash de archivos locales\n", "  --no-verify          skip hash check for existing files\n", "  --no-verify          既存ファイルのハッシュ検査を省略する\n"},
    {"usage_dry_run", "  --dry-run            listar accciones sin descargar\n", "  --dry-run            list actions without downloading\n", "  --dry-run            ダウンロードせずに操作一覧を表示する\n"},
    {"usage_quiet", "  --quiet              menos salida\n", "  --quiet              less output\n", "  --quiet              出力を減らす\n"},
    {"usage_mode", "  --mode N             1=completo, 2=solo API, 3=API+manifiesto, 4=solo sync, 5=guardar XML\n", "  --mode N             1=full, 2=API response only, 3=API+manifest, 4=sync only, 5=save API XML\n", "  --mode N             1=全処理, 2=APIレスポンスのみ, 3=API+マニフェスト, 4=同期のみ, 5=API XML保存\n"},
    {"usage_list_games", "  --list-games         listar juegos soportados\n", "  --list-games         list supported games\n", "  --list-games         対応ゲームを表示する\n"},
    {"usage_help", "  -h, --help           esta ayuda\n\n", "  -h, --help           this help\n\n", "  -h, --help           このヘルプ\n\n"},
    {"usage_footer", "Sin argumentos se abre el menú interactivo con selector de idioma.\n", "With no arguments the interactive menu with a language selector opens.\n", "引数なしで言語選択付きの対話メニューを開きます。\n"},
    {"err_missing_value", "falta valor para %s\n", "missing value for %s\n", "%s の値がありません\n"},
    {"err_unknown_option", "opción desconocida: %s\n", "unknown option: %s\n", "不明なオプション: %s\n"},
    {"err_invalid_lang", "Idioma no válido: %s (usa es, en o ja)\n", "Invalid language: %s (use es, en or ja)\n", "無効な言語: %s（es、en、jaを使用）\n"},
    {"menu_title", "\n=============================================\n", "\n=============================================\n", "\n=============================================\n"},
    {"menu_header", "   KONASTE UPDATE MANAGER (C)\n", "   KONASTE UPDATE MANAGER (C)\n", "   KONASTE UPDATE MANAGER (C)\n"},
    {"menu_separator", "=============================================\n\n", "=============================================\n\n", "=============================================\n\n"},
    {"menu_local_manifest", "\n [0] Usar manifiesto local / URL directa\n", "\n [0] Use a local manifest / direct URL\n", "\n [0] ローカルマニフェスト / 直接URLを使う\n"},
    {"menu_select_game", "Selecciona juego [0-7]: ", "Select game [0-7]: ", "ゲームを選択 [0-7]: "},
    {"menu_modes", "\nModos:\n", "\nModes:\n", "\nモード:\n"},
    {"menu_mode1", " [1] Proceso completo (API + manifiesto + descarga)\n", " [1] Full process (API + manifest + download)\n", " [1] 全処理（API + マニフェスト + ダウンロード）\n"},
    {"menu_mode2", " [2] Solo obtener respuesta XML de la API\n", " [2] Get API XML response only\n", " [2] APIのXMLレスポンスのみ取得\n"},
    {"menu_mode3", " [3] API + descargar manifiesto (sin descargar archivos)\n", " [3] API + download manifest (no game files)\n", " [3] API + マニフェスト取得（ゲームファイルなし）\n"},
    {"menu_mode4", " [4] Sincronizar desde manifiesto local\n", " [4] Sync from a local manifest\n", " [4] ローカルマニフェストから同期\n"},
    {"menu_mode5", " [5] Guardar respuesta XML de la API\n", " [5] Save API XML response\n", " [5] APIのXMLレスポンスを保存\n"},
    {"menu_mode_prompt", "Selecciona modo [1-5]: ", "Select mode [1-5]: ", "モードを選択 [1-5]: "},
    {"menu_save_response_prompt", "Archivo XML de salida [%s]: ", "Output XML file [%s]: ", "出力XMLファイル [%s]: "},
    {"menu_manifest_path", "Ruta del manifiesto (Enter para usar URL): ", "Manifest path (Enter to use URL): ", "マニフェストのパス（EnterでURLを使用）: "},
    {"menu_manifest_url", "URL del manifiesto: ", "Manifest URL: ", "マニフェストのURL: "},
    {"menu_output_prompt", "Carpeta de destino [%s]: ", "Destination folder [%s]: ", "保存先フォルダ [%s]: "},
    {"err_invalid_value", "Valor inválido. Intenta de nuevo.\n", "Invalid value. Try again.\n", "無効な値です。もう一度入力してください。\n"},
    {"err_write_response", "No se pudo escribir %s\n", "Could not write %s\n", "%s に書き込めませんでした\n"},
    {"saved_response", "Respuesta guardada en %s\n", "Response saved to %s\n", "レスポンスを保存しました: %s\n"},
    {"unknown", "desconocido", "unknown", "不明"},
    {"err_lz77", "compresión LZ77 fallida", "LZ77 compression failed", "LZ77圧縮に失敗しました"},
    {"err_base64", "base64 fallido", "base64 encoding failed", "base64エンコードに失敗しました"},
    {"err_signature", "firma fallida", "signature generation failed", "署名生成に失敗しました"},
    {"iidx_services", "INFINITAS: %zu servicios descubiertos, getResourceInfo = %s\n", "INFINITAS: %zu services discovered, getResourceInfo = %s\n", "INFINITAS: %zu件のサービスを検出、getResourceInfo = %s\n"},
    {"iidx_clock", "INFINITAS: reloj del servidor = %s\n", "INFINITAS: server clock = %s\n", "INFINITAS: サーバー時刻 = %s\n"},
    {"iidx_status", "INFINITAS GetFile status = %s\n", "INFINITAS GetFile status = %s\n", "INFINITAS GetFile ステータス = %s\n"},
    {"iidx_no_service", "getResourceInfo no aparece en GetServices", "getResourceInfo not found in GetServices", "GetServicesにgetResourceInfoがありません"},
    {"iidx_rejected", "GetFile rechazó la solicitud (firma inválida o expirada)", "GetFile rejected the request (invalid or expired signature)", "GetFileがリクエストを拒否しました（署名が無効または期限切れ）"},
    {"iidx_decode", "no se pudo decodificar GetFile", "could not decode GetFile", "GetFileをデコードできませんでした"},
    {"iidx_decode_services", "no se pudo decodificar GetServices", "could not decode GetServices", "GetServicesをデコードできませんでした"},
    {"iidx_embedded", "INFINITAS: manifiesto embebido con %zu archivos\n", "INFINITAS: embedded manifest with %zu files\n", "INFINITAS: 組み込みマニフェスト（%zuファイル）\n"},
    {"err_request_build", "no se pudo construir la petición KBinXML", "could not build the KBinXML request", "KBinXMLリクエストを作成できませんでした"},
    {"not_available", "(no disponible)", "(not available)", "（利用不可）"},
    {"err_decode_api", "no se pudo decodificar la respuesta de la API", "could not decode the API response", "APIレスポンスをデコードできませんでした"},
    {"err_no_manifest_url", "la API no devolvió URL de manifiesto", "API returned no manifest URL", "APIがマニフェストURLを返しませんでした"},
    {"manifest_url_line", "Manifest: %s\n", "Manifest: %s\n", "マニフェスト: %s\n"},
    {"manifest_hash_line", "Hash:     %s\n", "Hash:     %s\n", "ハッシュ: %s\n"},
    {"downloading_manifest", "Descargando manifiesto desde CloudFront...\n", "Downloading manifest from CloudFront...\n", "CloudFrontからマニフェストをダウンロード中...\n"},
    {"manifest_hash_ok", "Hash del manifiesto verificado.\n", "Manifest hash verified.\n", "マニフェストのハッシュを検証しました。\n"},
    {"manifest_hash_warn", "AVISO: hash del manifiesto no coincide.\n  esperado: %s\n  obtenido: %s\n", "WARNING: manifest hash mismatch.\n  expected: %s\n  got:      %s\n", "警告: マニフェストのハッシュが一致しません。\n  期待: %s\n  実際: %s\n"},
    {"manifest_saved", "Manifiesto guardado como %s (%zu bytes)\n", "Manifest saved as %s (%zu bytes)\n", "マニフェストを保存しました: %s (%zu バイト)\n"},
    {"manifest_embedded_saved", "Manifiesto embebido guardado como %s (%zu bytes)\n", "Embedded manifest saved as %s (%zu bytes)\n", "組み込みマニフェストを保存しました: %s (%zu バイト)\n"},
    {"iidx_hash_declared", "Hash declarado por la API: %s\n", "Hash declared by API: %s\n", "APIが宣言したハッシュ: %s\n"},
    {"err_create_file", "no se pudo crear %s", "could not create %s", "%s を作成できませんでした"},
    {"err_write_file", "no se pudo escribir %s", "could not write %s", "%s に書き込めませんでした"},
    {"err_must_specify", "Debe indicar --game, --manifest o --manifest-url.\n", "You must specify --game, --manifest or --manifest-url.\n", "--game、--manifest、--manifest-urlのいずれかを指定してください。\n"},
    {"err_unknown_game", "Juego desconocido: %s\n", "Unknown game: %s\n", "不明なゲーム: %s\n"},
    {"err_prefix", "Error: %s\n", "Error: %s\n", "エラー: %s\n"},
    {"err_no_manifest", "No hay manifiesto para sincronizar.\n", "No manifest available to sync.\n", "同期するマニフェストがありません。\n"},
    {"manifest_files", "Manifiesto: %zu archivos\n", "Manifest: %zu files\n", "マニフェスト: %zuファイル\n"},
    {"games_available", "Juegos disponibles:\n", "Available games:\n", "利用可能なゲーム:\n"},
    {"sync_paused", "PAUSADO: elimina %s para continuar", "PAUSED: remove %s to continue", "一時停止: 再開するには %s を削除してください"},
    {"sync_resumed", "REANUDADO", "RESUMED", "再開しました"},
    {"sync_stopped", "DETENIDO: se encontró el archivo de parada", "STOPPED: stop file found", "停止しました: 停止ファイルを検出"},
    {"sync_unsafe", "[%zu/%zu] SKIP (unsafe path): %s", "[%zu/%zu] SKIP (unsafe path): %s", "[%zu/%zu] スキップ（危険なパス）: %s"},
    {"sync_mkdir_error", "[%zu/%zu] ERROR creating directory for %s", "[%zu/%zu] ERROR creating directory for %s", "[%zu/%zu] ディレクトリ作成エラー: %s"},
    {"sync_skip", "[%zu/%zu] SKIP (verified): %s", "[%zu/%zu] SKIP (verified): %s", "[%zu/%zu] スキップ（検証済み）: %s"},
    {"sync_would", "[%zu/%zu] WOULD DOWNLOAD: %s", "[%zu/%zu] WOULD DOWNLOAD: %s", "[%zu/%zu] ダウンロード予定: %s"},
    {"sync_ok", "[%zu/%zu] OK: %s", "[%zu/%zu] OK: %s", "[%zu/%zu] OK: %s"},
    {"sync_failed", "[%zu/%zu] FAILED: %s (%s)", "[%zu/%zu] FAILED: %s (%s)", "[%zu/%zu] 失敗: %s (%s)"},
    {"sync_summary_title", "        SINCRONIZACIÓN FINALIZADA\n", "        SYNCHRONIZATION FINISHED\n", "        同期が完了しました\n"},
    {"sync_summary_total", " Archivos en manifiesto : %zu\n", " Files in manifest      : %zu\n", " マニフェストのファイル数: %zu\n"},
    {"sync_summary_downloaded", " Descargados            : %zu\n", " Downloaded             : %zu\n", " ダウンロード          : %zu\n"},
    {"sync_summary_skipped", " Ya actualizados        : %zu\n", " Already up to date     : %zu\n", " 更新済み              : %zu\n"},
    {"sync_summary_failed", " Fallidos               : %zu\n", " Failed                 : %zu\n", " 失敗                  : %zu\n"},
    {"sync_summary_bytes", " Transferencia estimada : %.2f MiB\n", " Estimated transfer     : %.2f MiB\n", " 推定転送量            : %.2f MiB\n"},
    {"sync_summary_time", " Tiempo total           : %s\n", " Total time             : %s\n", " 合計時間              : %s\n"},
    {"sync_summary_avg_speed", " Velocidad media        : %s\n", " Average speed          : %s\n", " 平均速度              : %s\n"},
    {"http_oom", "out of memory", "out of memory", "メモリが不足しています"},
    {"http_curl_init", "curl_easy_init failed", "curl_easy_init failed", "curl_easy_initに失敗しました"},
    {"http_path_too_long", "path too long", "path too long", "パスが長すぎます"},
    {"http_cannot_create", "cannot create %s", "cannot create %s", "%s を作成できません"},
    {"http_disk_write", "disk write failed", "disk write failed", "ディスクへの書き込みに失敗しました"},
    {"http_cannot_rename", "cannot rename %s -> %s", "cannot rename %s -> %s", "%s を %s に改名できません"},
    {"manifest_cannot_open", "cannot open %s", "cannot open %s", "%s を開けません"},
    {"manifest_no_entries", "no file entries found in %s", "no file entries found in %s", "%s にファイル項目がありません"}
};

static Lang current_lang = LANG_ES;

void i18n_init(void) {
    const char *env = getenv("KONASTE_LANG");
    if (env && *env) {
        int l = i18n_parse_lang(env);
        if (l >= 0) current_lang = (Lang)l;
    }
}

int i18n_parse_lang(const char *name) {
    if (!name || !*name) return -1;
    if (strcasecmp(name, "es") == 0 || strcasecmp(name, "spanish") == 0 ||
        strcasecmp(name, "español") == 0 || strcasecmp(name, "espanyol") == 0)
        return LANG_ES;
    if (strcasecmp(name, "en") == 0 || strcasecmp(name, "english") == 0)
        return LANG_EN;
    if (strcasecmp(name, "ja") == 0 || strcasecmp(name, "jp") == 0 ||
        strcasecmp(name, "japanese") == 0 || strcasecmp(name, "日本語") == 0)
        return LANG_JA;
    return -1;
}

void i18n_set_lang(Lang lang) {
    if (lang >= LANG_ES && lang <= LANG_JA) current_lang = lang;
}

Lang i18n_lang(void) { return current_lang; }

const char *i18n_lang_name(void) {
    switch (current_lang) {
        case LANG_EN: return "en";
        case LANG_JA: return "ja";
        default: return "es";
    }
}

const char *tr(const char *key) {
    for (size_t i = 0; i < sizeof(entries) / sizeof(entries[0]); i++) {
        if (strcmp(entries[i].key, key) == 0) {
            switch (current_lang) {
                case LANG_EN: return entries[i].en;
                case LANG_JA: return entries[i].ja;
                default: return entries[i].es;
            }
        }
    }
    return key;
}
