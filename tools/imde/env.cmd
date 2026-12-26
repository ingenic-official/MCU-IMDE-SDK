@echo off
setlocal

set "SCRIPT_DIR=%~dp0"
set "ENV_PS1=%SCRIPT_DIR%env.ps1"

if not exist "%ENV_PS1%" (
    echo error: env.ps1 not found: %ENV_PS1% 1>&2
    exit /b 1
)

rem Prefer PowerShell 7 when it is installed. It is the current PowerShell
rem host on Windows 10/11, while Windows PowerShell 5.1 remains a supported
rem fallback for stock installations and CI coverage.
set "POWERSHELL="
for /f "delims=" %%I in ('where pwsh.exe 2^>nul') do if not defined POWERSHELL set "POWERSHELL=%%I"
if not defined POWERSHELL if exist "%ProgramFiles%\PowerShell\7\pwsh.exe" set "POWERSHELL=%ProgramFiles%\PowerShell\7\pwsh.exe"
if not defined POWERSHELL if exist "%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" set "POWERSHELL=%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe"
if not defined POWERSHELL set "POWERSHELL=powershell.exe"

set "IMDE_ENV_PS1=%ENV_PS1%"
"%POWERSHELL%" -NoLogo -NoProfile -ExecutionPolicy Bypass -NoExit -Command ". $env:IMDE_ENV_PS1"
exit /b %errorlevel%
