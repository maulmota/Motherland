@echo off
setlocal DisableDelayedExpansion
rem Use the shell bundled with Git for Windows. No WSL or PowerShell policy change.
set "gitcore="
for /f "delims=" %%G in ('git --exec-path 2^>nul') do set "gitcore=%%G"
if not defined gitcore goto missing
set "gitsh=%gitcore%\..\..\..\bin\sh.exe"
if not exist "%gitsh%" set "gitsh=%gitcore%\..\..\..\usr\bin\sh.exe"
if not exist "%gitsh%" goto missing
"%gitsh%" "%~dp0sync.sh" %*
exit /b %ERRORLEVEL%
:missing
echo UNVERIFIED - Git for Windows shell unavailable. See CONTRIBUTING.md.
exit /b 3
