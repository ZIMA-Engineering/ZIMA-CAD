@echo off
setlocal DisableDelayedExpansion
set "PUBLISH=%~dp0..\..\publish.py"
if defined ZIMA_WEB_PYTHON goto run
if exist "%USERPROFILE%\miniforge3\python.exe" (
  set "ZIMA_WEB_PYTHON=%USERPROFILE%\miniforge3\python.exe"
  goto run
)
py -3 -I -X utf8 "%PUBLISH%" %*
exit /b %errorlevel%
:run
"%ZIMA_WEB_PYTHON%" -I -X utf8 "%PUBLISH%" %*
exit /b %errorlevel%
