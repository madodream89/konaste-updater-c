@echo off
setlocal EnableDelayedExpansion

rem Wrapper with pause/resume/stop and language selection for konaste-updater (CMD).
set "SCRIPT_DIR=%~dp0"
if "%KONASTE_CA_BUNDLE%"=="" (
    if exist "%SCRIPT_DIR%ca-bundle.crt" (
        set "KONASTE_CA_BUNDLE=%SCRIPT_DIR%ca-bundle.crt"
    ) else (
        for %%C in ("%SystemRoot%\System32\curl-ca-bundle.crt" "%ProgramFiles%\Git\mingw64\ssl\certs\ca-bundle.crt" "%ProgramFiles(x86)%\Git\mingw64\ssl\certs\ca-bundle.crt") do (
            if "%KONASTE_CA_BUNDLE%"=="" if exist %%~C set "KONASTE_CA_BUNDLE=%%~C"
        )
    )
)
if exist "%SCRIPT_DIR%lib" set "PATH=%SCRIPT_DIR%lib;%PATH%"
if "%KONASTE_SESSION%"=="" (
    set "SESSION=%SCRIPT_DIR%.konaste-session"
) else (
    set "SESSION=%KONASTE_SESSION%"
)
if not exist "%SESSION%" mkdir "%SESSION%"

set "BIN=%SCRIPT_DIR%konaste-updater.exe"
if not "%KONASTE_UPDATER%"=="" set "BIN=%KONASTE_UPDATER%"
for %%F in ("%BIN%") do set "BINNAME=%%~nxF"

set "PAUSE=%SESSION%\pause.flag"
set "STOP=%SESSION%\stop.flag"
set "STATE=%SESSION%\state.txt"
set "CFG=%SESSION%\session.cfg"
set "LANGFILE=%SESSION%\lang.txt"
set "LOG=%SESSION%\download.log"

set "CMD=%~1"
if "%CMD%"=="" goto usage
if /i "%CMD%"=="start" goto start
if /i "%CMD%"=="lang" goto lang
if /i "%CMD%"=="export-ca" goto export_ca
if /i "%CMD%"=="fix-ca" goto fix_ca
if /i "%CMD%"=="pause" goto pause
if /i "%CMD%"=="resume" goto resume
if /i "%CMD%"=="stop" goto stop
if /i "%CMD%"=="status" goto status
if /i "%CMD%"=="help" goto usage
goto usage

:start
if "%~2"=="" goto usage
set "GAME=%~1"
set "OUTPUT=%~2"
set "JOBS=%~3"
if "%JOBS%"=="" set "JOBS=8"
set "LANG_CODE=%~4"
if "%LANG_CODE%"=="" if not "%KONASTE_LANG%"=="" set "LANG_CODE=%KONASTE_LANG%"
if "%LANG_CODE%"=="" if exist "%LANGFILE%" set /p "LANG_CODE=" < "%LANGFILE%"
if "%LANG_CODE%"=="" set "LANG_CODE=es"
call :normalize_lang "%LANG_CODE%"
if errorlevel 1 (
    echo Idioma no válido: %LANG_CODE% ^(usa es^|en^|ja^)
    goto :eof
)
set "LANG_CODE=%NORM_LANG%"
> "%CFG%" echo GAME=%GAME%
>>"%CFG%" echo OUTPUT=%OUTPUT%
>>"%CFG%" echo JOBS=%JOBS%
>>"%CFG%" echo LANG_CODE=%LANG_CODE%
call :launch
goto :eof

:launch
if not exist "%CFG%" (
    echo No hay sesion guardada. Ejecuta primero: run.cmd start ^<game^> ^<output^>
    goto :eof
)
for /f "usebackq tokens=1,* delims==" %%A in ("%CFG%") do set "%%A=%%B"
del /q "%PAUSE%" "%STOP%" 2>nul
start "Konaste Updater" /b "%BIN%" --game "%GAME%" --output "%OUTPUT%" --jobs %JOBS% --language %LANG_CODE% --pause-file "%PAUSE%" --stop-file "%STOP%" --state-file "%STATE%" > "%LOG%" 2>&1
echo Descarga iniciada. Log: %LOG%
goto :eof

:lang
set "LANG_CODE=%~1"
if "%LANG_CODE%"=="" (
    echo === IDIOMA / LANGUAGE / 言語 ===
    echo  [1] Español
    echo  [2] English
    echo  [3] 日本語
    choice /c 123 /n /m "Selecciona / Select / 選択 [1-3]: "
    if errorlevel 3 (
        set "LANG_CODE=ja"
    ) else if errorlevel 2 (
        set "LANG_CODE=en"
    ) else (
        set "LANG_CODE=es"
    )
)
call :normalize_lang "%LANG_CODE%"
if errorlevel 1 (
    echo Idioma no válido: %LANG_CODE% ^(usa es^|en^|ja^)
    goto :eof
)
>"%LANGFILE%" echo %NORM_LANG%
echo Idioma guardado: %NORM_LANG%
goto :eof

:pause
call :is_running
if errorlevel 1 (
    echo No hay descarga en curso.
) else (
    type nul > "%PAUSE%"
    echo Pausa solicitada. Se aplicara al terminar el archivo actual.
)
goto :eof

:resume
call :is_running
if errorlevel 1 (
    echo No hay proceso activo; reiniciando desde los archivos verificados...
    call :launch
) else (
    if exist "%STOP%" (
        echo Hay una parada pendiente; espera a que termine y vuelve a ejecutar resume.
    ) else (
        del /q "%PAUSE%" 2>nul
        echo Descarga reanudada.
    )
)
goto :eof

:stop
call :is_running
if errorlevel 1 (
    echo No hay descarga en curso.
    goto :eof
)
type nul > "%STOP%"
del /q "%PAUSE%" 2>nul
echo Parada solicitada.
set /a WAIT=0
:wait_stop
call :is_running
if errorlevel 1 goto stop_done
if %WAIT% GEQ 20 goto force_stop
ping -n 2 127.0.0.1 >nul
set /a WAIT+=1
goto wait_stop
:force_stop
taskkill /f /im "%BINNAME%" >nul 2>&1
echo Proceso terminado por fuerza despues del timeout.
:stop_done
goto :eof

:status
call :is_running
if errorlevel 1 (
    echo Proceso: detenido
) else (
    echo Proceso: activo
)
if exist "%PAUSE%" (echo Pausa:   si) else (echo Pausa:   no)
if exist "%STOP%" (echo Parada:  si) else (echo Parada:  no)
if exist "%LANGFILE%" (
    echo Idioma:
    type "%LANGFILE%"
) else (
    echo Idioma: no guardado ^(por defecto es^)
)
if exist "%STATE%" (
    echo Progreso:
    type "%STATE%"
) else (
    echo Progreso: sin datos todavia
)
goto :eof

:is_running
tasklist /fi "imagename eq %BINNAME%" 2>nul | find /i "%BINNAME%" >nul
exit /b %errorlevel%

:normalize_lang
set "NORM_LANG="
set "LANG_IN=%~1"
if /i "%LANG_IN%"=="es" (
    set "NORM_LANG=es"
    goto :norm_ok
)
if /i "%LANG_IN%"=="spanish" (
    set "NORM_LANG=es"
    goto :norm_ok
)
if /i "%LANG_IN%"=="español" (
    set "NORM_LANG=es"
    goto :norm_ok
)
if /i "%LANG_IN%"=="espanyol" (
    set "NORM_LANG=es"
    goto :norm_ok
)
if /i "%LANG_IN%"=="en" (
    set "NORM_LANG=en"
    goto :norm_ok
)
if /i "%LANG_IN%"=="english" (
    set "NORM_LANG=en"
    goto :norm_ok
)
if /i "%LANG_IN%"=="ja" (
    set "NORM_LANG=ja"
    goto :norm_ok
)
if /i "%LANG_IN%"=="jp" (
    set "NORM_LANG=ja"
    goto :norm_ok
)
if /i "%LANG_IN%"=="japanese" (
    set "NORM_LANG=ja"
    goto :norm_ok
)
if /i "%LANG_IN%"=="日本語" (
    set "NORM_LANG=ja"
    goto :norm_ok
)
exit /b 1
:norm_ok
exit /b 0

:export_ca
set "DEST=%~2"
if "%DEST%"=="" set "DEST=%CD%\ca-bundle.crt"
set "SOURCE="
if exist "%SCRIPT_DIR%ca-bundle.crt" set "SOURCE=%SCRIPT_DIR%ca-bundle.crt"
if "%SOURCE%"=="" if not "%KONASTE_CA_BUNDLE%"=="" if exist "%KONASTE_CA_BUNDLE%" set "SOURCE=%KONASTE_CA_BUNDLE%"
if "%SOURCE%"=="" if exist "%SystemRoot%\System32\curl-ca-bundle.crt" set "SOURCE=%SystemRoot%\System32\curl-ca-bundle.crt"
if "%SOURCE%"=="" (
    echo No se encontro un CA bundle para exportar.
    exit /b 1
)
for %%D in ("%DEST%") do if not "%%~dpD"=="" if not exist "%%~dpD" mkdir "%%~dpD" >nul 2>&1
copy /y "%SOURCE%" "%DEST%" >nul
if errorlevel 1 (
    echo No se pudo exportar el CA bundle.
    exit /b 1
)
echo CA bundle exportado:
echo   Origen:  %SOURCE%
echo   Destino: %DEST%
echo.
echo Puedes usarlo asi:
echo   set KONASTE_CA_BUNDLE=%DEST%
echo   konaste-updater.exe --game sdvx --output C:\Games\SDVX
goto :eof

:fix_ca
set "SOURCE="
if exist "%SCRIPT_DIR%ca-bundle.crt" set "SOURCE=%SCRIPT_DIR%ca-bundle.crt"
if "%SOURCE%"=="" if not "%KONASTE_CA_BUNDLE%"=="" if exist "%KONASTE_CA_BUNDLE%" set "SOURCE=%KONASTE_CA_BUNDLE%"
if "%SOURCE%"=="" if exist "%SystemRoot%\System32\curl-ca-bundle.crt" set "SOURCE=%SystemRoot%\System32\curl-ca-bundle.crt"
if "%SOURCE%"=="" (
    echo No se encontro un CA bundle. Coloca ca-bundle.crt junto al updater.
    exit /b 1
)
if not exist "%SCRIPT_DIR%ca-bundle.crt" (
    copy /y "%SOURCE%" "%SCRIPT_DIR%ca-bundle.crt" >nul
    echo ca-bundle.crt restaurado en: %SCRIPT_DIR%ca-bundle.crt
) else (
    echo ca-bundle.crt ya existe: %SCRIPT_DIR%ca-bundle.crt
)
set "KONASTE_CA_BUNDLE=%SCRIPT_DIR%ca-bundle.crt"
echo KONASTE_CA_BUNDLE=%KONASTE_CA_BUNDLE%
echo Listo. Usa run.cmd o ejecuta el binario con KONASTE_CA_BUNDLE configurado.
goto :eof

:usage
echo Uso:
echo   run.cmd start ^<game^> ^<output^> [jobs] [lang: es^|en^|ja]
echo   run.cmd lang [es^|en^|ja]
echo   run.cmd export-ca [ruta-destino]
echo   run.cmd fix-ca
echo   run.cmd pause
echo   run.cmd resume
echo   run.cmd stop
echo   run.cmd status
echo.
echo Ejemplo:
echo   run.cmd start sdvx "C:\Games\SDVX" 12 ja
echo   run.cmd lang en
echo   run.cmd export-ca .\ca-bundle.crt
echo   run.cmd fix-ca
echo.
echo Variables opcionales:
echo   KONASTE_UPDATER    ruta al binario (por defecto %BIN%)
echo   KONASTE_SESSION    carpeta de estado (por defecto %SESSION%)
echo   KONASTE_LANG       idioma inicial si no se guardo uno con 'lang'
echo   KONASTE_CA_BUNDLE  ruta al bundle CA (auto-detectado si no se define)
goto :eof
