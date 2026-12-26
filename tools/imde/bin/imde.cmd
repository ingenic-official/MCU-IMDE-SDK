@echo off
setlocal

set "SCRIPT_DIR=%~dp0"
set "PROJECT_ROOT=%SCRIPT_DIR%..\..\.."
for %%I in ("%PROJECT_ROOT%") do set "PROJECT_ROOT=%%~fI"
set "IMDE_DIR=%PROJECT_ROOT%\tools\imde"
set "BUNDLED_PYTHON=%PROJECT_ROOT%\tools\python\windows\python.exe"

if exist "%BUNDLED_PYTHON%" (
    "%BUNDLED_PYTHON%" -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)" >nul 2>&1
    if not errorlevel 1 goto bundled
)

if "%IMDE_PYTHON%"=="" goto discover_python
"%IMDE_PYTHON%" -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)" >nul 2>&1
if not errorlevel 1 goto configured_python

:discover_python
py -3 -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)" >nul 2>&1
if not errorlevel 1 goto py_launcher

python3 -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)" >nul 2>&1
if not errorlevel 1 goto python3

python -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)" >nul 2>&1
if not errorlevel 1 goto python

echo error: Python 3.10+ is required. Install Python 3.10+, or run tools\imde\env.cmd to let IMDE download a verified interpreter. 1>&2
exit /b 1

:bundled
"%BUNDLED_PYTHON%" "%IMDE_DIR%\imde.py" --project-dir "%PROJECT_ROOT%" %*
exit /b %errorlevel%

:configured_python
"%IMDE_PYTHON%" "%IMDE_DIR%\imde.py" --project-dir "%PROJECT_ROOT%" %*
exit /b %errorlevel%

:py_launcher
py -3 "%IMDE_DIR%\imde.py" --project-dir "%PROJECT_ROOT%" %*
exit /b %errorlevel%

:python3
python3 "%IMDE_DIR%\imde.py" --project-dir "%PROJECT_ROOT%" %*
exit /b %errorlevel%

:python
python "%IMDE_DIR%\imde.py" --project-dir "%PROJECT_ROOT%" %*
exit /b %errorlevel%
