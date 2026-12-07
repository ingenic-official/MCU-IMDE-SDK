@echo off
setlocal
set "PYTHONUTF8=1"
set "APP_BUILD_SCRIPT=%~dp0build.py"
set "APP_BUNDLED_PYTHON=%~dp0..\tools\python\windows\python.exe"
if exist "%APP_BUNDLED_PYTHON%" (
    "%APP_BUNDLED_PYTHON%" -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)" >nul 2>&1
    if not errorlevel 1 goto bundled
)
py -3 -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)" >nul 2>&1
if not errorlevel 1 goto py_launcher
python -c "import sys; sys.exit(0 if sys.version_info >= (3,10) else 1)" >nul 2>&1
if not errorlevel 1 goto python
echo error: Python 3.10+ is required. Install Python or provide tools\python\windows. 1>&2
exit /b 1
:bundled
"%APP_BUNDLED_PYTHON%" -X utf8 -B "%APP_BUILD_SCRIPT%" %*
exit /b %errorlevel%
:py_launcher
py -3 -X utf8 -B "%APP_BUILD_SCRIPT%" %*
exit /b %errorlevel%
:python
python -X utf8 -B "%APP_BUILD_SCRIPT%" %*
exit /b %errorlevel%
