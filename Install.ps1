<#
.SYNOPSIS
    Installs GSyncWidget into %APPDATA%\GSyncWidget, sets it to start with Windows and starts it.

.DESCRIPTION
    Copies GSyncWidget.exe into the folder that holds its settings (%APPDATA%\GSyncWidget\settings.ini):
    no administrator rights needed. Run it again to update: a running widget is closed, replaced and
    restarted. Your settings and labels are kept.

.PARAMETER NoAutostart
    Do not set the widget to start with Windows. It can still be turned on from its right-click menu.

.PARAMETER NoStart
    Do not start the widget after installing.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\Install.ps1
#>
[CmdletBinding()]
param(
    [switch]$NoAutostart,
    [switch]$NoStart
)

$ErrorActionPreference = 'Stop'
$AppName     = 'GSyncWidget'
$Destination = Join-Path $env:APPDATA $AppName           # same folder as settings.ini
$Exe         = Join-Path $Destination "$AppName.exe"
$RunKey      = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'

function Test-Admin {
    $id = [Security.Principal.WindowsIdentity]::GetCurrent()
    (New-Object Security.Principal.WindowsPrincipal $id).IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
}

try {
    $src = Join-Path $PSScriptRoot "$AppName.exe"
    if (-not (Test-Path -LiteralPath $src)) { throw "$AppName.exe not found next to Install.ps1." }

    $running = @(Get-Process -Name $AppName -ErrorAction SilentlyContinue)
    if ($running.Count -gt 0) {
        Write-Host 'Closing the running widget...'
        $running | Stop-Process -Force
        $running | Wait-Process -Timeout 10 -ErrorAction SilentlyContinue
    }

    New-Item -ItemType Directory -Force -Path $Destination | Out-Null
    if ((Resolve-Path -LiteralPath $src).Path -ne $Exe) {   # run from the install folder itself: nothing to copy
        Copy-Item -LiteralPath $src -Destination $Exe -Force
    }
    Unblock-File -LiteralPath $Exe   # downloaded as a ZIP: no SmartScreen prompt on first start
    Write-Host "Installed to $Destination"

    # Start with Windows: on unless -NoAutostart. An existing entry always points to the installed copy.
    $hasRun = $null -ne (Get-ItemProperty -Path $RunKey -Name $AppName -ErrorAction SilentlyContinue)
    if (-not $NoAutostart -or $hasRun) {
        if (-not (Test-Path $RunKey)) { New-Item -Path $RunKey | Out-Null }
        Set-ItemProperty -Path $RunKey -Name $AppName -Value "`"$Exe`""
        Write-Host 'Starts with Windows (untick "Start with Windows" in its right-click menu to turn it off).'
    }

    if ($NoStart) {
        Write-Host "Start it from $Exe"
    } elseif (Test-Admin) {
        Write-Host "Start it from $Exe as your normal user (it does not need administrator rights)."
    } else {
        Start-Process -FilePath $Exe -WorkingDirectory $Destination   # not this folder: it would stay in use
        Write-Host 'Widget started. Drag it to a second screen and right-click it for options.'
    }
} catch {
    Write-Host "Error: $($_.Exception.Message)" -ForegroundColor Red
    exit 1
}
