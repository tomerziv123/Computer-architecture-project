@echo off
rem Runs sim.exe on every test folder and compares with the expected outputs.
rem Usage: run_tests.bat [path\to\sim.exe]   (default: ..\x64\Debug\sim.exe)
setlocal enabledelayedexpansion
set "SIM=%~dp0..\x64\Debug\sim.exe"
if not "%~1"=="" set "SIM=%~f1"
for %%T in (example test1 test2 test3) do (
    pushd "%~dp0%%T"
    "!SIM!" cfg.txt memin.txt memout_out.txt regout_out.txt traceinst_out.txt traceunit_out.txt
    set OK=1
    for %%F in (memout regout traceinst traceunit) do (
        fc /c %%F.txt %%F_out.txt >nul || (set OK=0 & echo    %%T: %%F differs)
    )
    if !OK!==1 (echo %%T PASS) else (echo %%T FAIL)
    popd
)
