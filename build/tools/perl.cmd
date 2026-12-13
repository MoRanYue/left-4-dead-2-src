@echo off
rem Minimal "perl" shim: only the texttoarray.pl invocations used by vscript.vpc are supported.
pwsh -NoProfile -ExecutionPolicy Bypass -File "%~dp0texttoarray.ps1" %*
