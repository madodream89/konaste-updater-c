<#
.SYNOPSIS
Wrapper with pause/resume/stop and language selection for konaste-updater.

.EXAMPLE
.\run.ps1 start sdvx "C:\Games\SDVX" 12 ja
.\run.ps1 lang en
.\run.ps1 pause
.\run.ps1 resume
.\run.ps1 status
#>
param(
    [Parameter(Position = 0)]
    [ValidateSet('start', 'pause', 'resume', 'stop', 'status', 'lang', 'export-ca', 'fix-ca', 'help')]
    [string]$Command = 'help',

    [Parameter(Position = 1)]
    [string]$Game,

    [Parameter(Position = 2)]
    [string]$Output,

    [Parameter(Position = 3)]
    [int]$Jobs = 8,

    [Parameter(Position = 4)]
    [string]$Lang = 'es',

    [Parameter(ValueFromRemainingArguments = $true)]
    [string[]]$Extra
)

$ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path
$Session = if ($env:KONASTE_SESSION) { $env:KONASTE_SESSION } else { Join-Path $ScriptDir '.konaste-session' }
$Bin = if ($env:KONASTE_UPDATER) { $env:KONASTE_UPDATER } else { Join-Path $ScriptDir 'konaste-updater.exe' }

$CrtPath = Join-Path $ScriptDir 'ca-bundle.crt'
if (-not $env:KONASTE_CA_BUNDLE -and (Test-Path $CrtPath)) {
    $env:KONASTE_CA_BUNDLE = $CrtPath
}
$LibDir = Join-Path $ScriptDir 'lib'
if (Test-Path $LibDir) {
    $env:PATH = $LibDir + [IO.Path]::PathSeparator + $env:PATH
}

New-Item -ItemType Directory -Force -Path $Session | Out-Null
$PauseFile = Join-Path $Session 'pause.flag'
$StopFile = Join-Path $Session 'stop.flag'
$StateFile = Join-Path $Session 'state.txt'
$LangFile = Join-Path $Session 'lang.txt'
$ArgsFile = Join-Path $Session 'args.txt'
$PidFile = Join-Path $Session 'download.pid'
$LogFile = Join-Path $Session 'download.log'
$ErrFile = Join-Path $Session 'download.err.log'

function Normalize-Lang([string]$Value) {
    if (-not $Value) { return $null }
    $v = $Value.Trim().ToLowerInvariant()
    switch ($v) {
        'es'       { return 'es' }
        'spanish'  { return 'es' }
        'español'  { return 'es' }
        'espanyol' { return 'es' }
        'en'       { return 'en' }
        'english'  { return 'en' }
        'ja'       { return 'ja' }
        'jp'       { return 'ja' }
        'japanese' { return 'ja' }
        '日本語'    { return 'ja' }
        default    { return $null }
    }
}

function Read-LangInteractively {
    while ($true) {
        Write-Host ''
        Write-Host '=== IDIOMA / LANGUAGE / 言語 ==='
        Write-Host ' [1] Español'
        Write-Host ' [2] English'
        Write-Host ' [3] 日本語'
        $choice = Read-Host 'Selecciona / Select / 選択 [1-3]'
        switch ($choice.Trim()) {
            '1' { return 'es' }
            '2' { return 'en' }
            '3' { return 'ja' }
            default {
                $norm = Normalize-Lang $choice
                if ($norm) { return $norm }
                Write-Warning 'Idioma no válido. Intenta de nuevo.'
            }
        }
    }
}

function Get-SavedLang {
    if (-not (Test-Path $LangFile)) { return $null }
    $value = Get-Content $LangFile -ErrorAction SilentlyContinue | Select-Object -First 1
    return (Normalize-Lang $value)
}

function Set-SavedLang([string]$Value) {
    $norm = Normalize-Lang $Value
    if (-not $norm) {
        Write-Error "Idioma no válido: $Value (usa es, en o ja)"
        return $false
    }
    Set-Content -Path $LangFile -Value $norm -Encoding UTF8
    Write-Host "Idioma guardado: $norm"
    return $true
}

function Resolve-Lang {
    param(
        [string]$Explicit,
        [bool]$HasExplicit
    )
    if ($HasExplicit) {
        $norm = Normalize-Lang $Explicit
        if ($norm) { return $norm }
        Write-Warning "Idioma no válido: $Explicit (usa es, en o ja)"
    }
    if ($env:KONASTE_LANG) {
        $norm = Normalize-Lang $env:KONASTE_LANG
        if ($norm) { return $norm }
    }
    $saved = Get-SavedLang
    if ($saved) { return $saved }
    return 'es'
}

function Resolve-CaSource {
    $candidates = @(
        $CrtPath,
        $env:KONASTE_CA_BUNDLE,
        (Join-Path $env:SystemRoot 'System32\curl-ca-bundle.crt'),
        (Join-Path $env:ProgramFiles 'Git\mingw64\ssl\certs\ca-bundle.crt'),
        (Join-Path ${env:ProgramFiles(x86)} 'Git\mingw64\ssl\certs\ca-bundle.crt')
    )
    foreach ($c in $candidates) {
        if ($c -and (Test-Path $c)) { return $c }
    }
    return $null
}

function Export-CaBundle([string]$Dest) {
    if (-not $Dest) { $Dest = (Join-Path (Get-Location) 'ca-bundle.crt') }
    $source = Resolve-CaSource
    if (-not $source) {
        Write-Error 'No se encontró un CA bundle para exportar.'
        return $false
    }
    $destDir = Split-Path -Parent $Dest
    if ($destDir -and -not (Test-Path $destDir)) { New-Item -ItemType Directory -Force -Path $destDir | Out-Null }
    Copy-Item -Force -Path $source -Destination $Dest
    Write-Host 'CA bundle exportado:'
    Write-Host "  Origen:  $source"
    Write-Host "  Destino: $Dest"
    Write-Host ''
    Write-Host 'Puedes usarlo así:'
    Write-Host "  `$env:KONASTE_CA_BUNDLE='$Dest'; .\konaste-updater.exe --game sdvx --output C:\Games\SDVX"
    return $true
}

function Repair-CaBundle {
    $source = Resolve-CaSource
    if (-not $source) {
        Write-Error 'No se encontró un CA bundle. Coloca ca-bundle.crt junto al updater.'
        return $false
    }
    if (-not (Test-Path $CrtPath)) {
        Copy-Item -Force -Path $source -Destination $CrtPath
        Write-Host "ca-bundle.crt restaurado en: $CrtPath"
    } else {
        Write-Host "ca-bundle.crt ya existe: $CrtPath"
    }
    $env:KONASTE_CA_BUNDLE = $CrtPath
    Write-Host "KONASTE_CA_BUNDLE=$CrtPath"
    Write-Host 'Listo. Usa run.ps1 o ejecuta el binario con KONASTE_CA_BUNDLE configurado.'
    return $true
}

function Show-Usage {
    Write-Host @"
Uso:
  .\run.ps1 start <game> <output> [jobs] [es|en|ja] [extra args...]
  .\run.ps1 lang [es|en|ja]
  .\run.ps1 export-ca [ruta-destino]
  .\run.ps1 fix-ca
  .\run.ps1 pause
  .\run.ps1 resume
  .\run.ps1 stop
  .\run.ps1 status

Ejemplo:
  .\run.ps1 start sdvx "C:\Games\SDVX" 12 ja
  .\run.ps1 lang en
  .\run.ps1 export-ca .\ca-bundle.crt
  .\run.ps1 fix-ca

Variables opcionales:
  KONASTE_UPDATER    ruta al binario (por defecto $Bin)
  KONASTE_SESSION    carpeta de estado (por defecto $Session)
  KONASTE_LANG       idioma inicial si no se guardó uno con 'lang'
  KONASTE_CA_BUNDLE  ruta al bundle CA (auto-detectado si no se define)
"@
}

function Quote-Arg([string]$Value) {
    if ($Value -match '[\s"]') {
        return '"' + ($Value -replace '"', '\"') + '"'
    }
    return $Value
}

function Save-Args([string[]]$Values) {
    Set-Content -Path $ArgsFile -Value $Values -Encoding UTF8
}

function Test-IsRunning {
    if (-not (Test-Path $PidFile)) { return $false }
    $id = (Get-Content $PidFile -ErrorAction SilentlyContinue | Select-Object -First 1)
    if (-not $id) { return $false }
    return [bool](Get-Process -Id $id -ErrorAction SilentlyContinue)
}

function Invoke-Launch {
    if (-not (Test-Path $ArgsFile)) {
        Write-Error "No hay sesión guardada. Ejecuta primero: .\run.ps1 start <game> <output>"
        return
    }
    Remove-Item $PauseFile, $StopFile -ErrorAction SilentlyContinue
    $saved = Get-Content $ArgsFile
    $argLine = ($saved | ForEach-Object { Quote-Arg $_ }) -join ' '

    $procArgs = @{
        FilePath = $Bin
        ArgumentList = $argLine
        WorkingDirectory = $ScriptDir
        RedirectStandardOutput = $LogFile
        RedirectStandardError = $ErrFile
        PassThru = $true
    }
    if ($IsWindows -or $env:OS -eq 'Windows_NT') {
        $procArgs['WindowStyle'] = 'Hidden'
    } else {
        $procArgs['NoNewWindow'] = $true
    }
    $proc = Start-Process @procArgs
    Set-Content -Path $PidFile -Value $proc.Id
    Write-Host "Descarga iniciada (PID $($proc.Id)). Log: $LogFile"
}

switch ($Command) {
    'start' {
        if (-not $Game -or -not $Output) { Show-Usage; exit 2 }

        $hasLang = $PSBoundParameters.ContainsKey('Lang')
        $lang = Resolve-Lang -Explicit $Lang -HasExplicit $hasLang
        $extraList = @()
        if ($Extra) {
            for ($i = 0; $i -lt $Extra.Count; $i++) {
                if ($Extra[$i] -in @('--lang', '--language')) {
                    if (($i + 1) -lt $Extra.Count) {
                        $override = Normalize-Lang $Extra[$i + 1]
                        if ($override) { $lang = $override }
                        $i++
                    } else {
                        $extraList += $Extra[$i]
                    }
                } else {
                    $extraList += $Extra[$i]
                }
            }
        }

        $all = @('--game', $Game, '--output', $Output, '--jobs', $Jobs,
                 '--language', $lang,
                 '--pause-file', $PauseFile, '--stop-file', $StopFile,
                 '--state-file', $StateFile)
        if ($extraList.Count -gt 0) { $all += $extraList }
        Save-Args $all
        Invoke-Launch
    }
    'lang' {
        $requested = $null
        if ($PSBoundParameters.ContainsKey('Game')) {
            $requested = $Game
        } elseif ($PSBoundParameters.ContainsKey('Lang')) {
            $requested = $Lang
        } else {
            $requested = Read-LangInteractively
        }
        if (-not (Set-SavedLang $requested)) { exit 2 }
    }
    'export-ca' {
        $dest = $null
        if ($PSBoundParameters.ContainsKey('Game')) { $dest = $Game }
        if (-not (Export-CaBundle $dest)) { exit 1 }
    }
    'fix-ca' {
        if (-not (Repair-CaBundle)) { exit 1 }
    }
    'pause' {
        if (Test-IsRunning) {
            New-Item -ItemType File -Force -Path $PauseFile | Out-Null
            Write-Host 'Pausa solicitada. Se aplicará al terminar el archivo actual.'
        } else {
            Write-Host 'No hay descarga en curso.'
        }
    }
    'resume' {
        if (Test-IsRunning) {
            if (Test-Path $StopFile) {
                Write-Warning 'Hay una parada pendiente; espera a que termine y vuelve a ejecutar resume.'
                exit 1
            }
            Remove-Item $PauseFile -ErrorAction SilentlyContinue
            Write-Host 'Descarga reanudada.'
        } else {
            Write-Host 'No hay proceso activo; reiniciando desde los archivos ya verificados...'
            Invoke-Launch
        }
    }
    'stop' {
        if (Test-IsRunning) {
            New-Item -ItemType File -Force -Path $StopFile | Out-Null
            Remove-Item $PauseFile -ErrorAction SilentlyContinue
            Write-Host 'Parada solicitada.'
            $deadline = (Get-Date).AddSeconds(10)
            while ((Test-IsRunning) -and (Get-Date) -lt $deadline) {
                Start-Sleep -Milliseconds 250
            }
            if (Test-IsRunning) {
                Stop-Process -Id (Get-Content $PidFile | Select-Object -First 1) -Force
                Write-Host 'Proceso terminado por fuerza después del timeout.'
            }
        } else {
            Write-Host 'No hay descarga en curso.'
        }
    }
    'status' {
        if (Test-IsRunning) {
            Write-Host "Proceso: activo (PID $(Get-Content $PidFile | Select-Object -First 1))"
        } else {
            Write-Host 'Proceso: detenido'
        }
        Write-Host ("Pausa:   " + $(if (Test-Path $PauseFile) { 'sí' } else { 'no' }))
        Write-Host ("Parada:  " + $(if (Test-Path $StopFile) { 'sí' } else { 'no' }))
        if (Test-Path $LangFile) {
            Write-Host ("Idioma:  " + (Get-Content $LangFile | Select-Object -First 1))
        } else {
            Write-Host 'Idioma:  no guardado (por defecto es)'
        }
        if (Test-Path $StateFile) {
            Write-Host 'Progreso:'
            Get-Content $StateFile
        } else {
            Write-Host 'Progreso: sin datos todavía'
        }
    }
    default { Show-Usage }
}
