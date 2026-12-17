@echo off
rem ======================================================================
rem run_tests.bat - runs sim.exe on every test folder and compares its
rem                 output with the expected files (exact, byte by byte).
rem
rem Usage (from anywhere):
rem     tests\run_tests.bat                  uses x64\Debug\sim.exe
rem     tests\run_tests.bat path\to\sim.exe
rem
rem The outputs are written as *_out.txt inside each folder (ignored by git).
rem ======================================================================
setlocal enabledelayedexpansion

set "SIM=%~dp0..\x64\Debug\sim.exe"
if not "%~1"=="" set "SIM=%~f1"
if not exist "%SIM%" (
    echo sim.exe not found: "%SIM%"
    echo Build the solution first, or pass the path to sim.exe.
    exit /b 2
)

set FAILED=0
for %%T in (example test1 test2 test3) do (
    pushd "%~dp0%%T"
    "%SIM%" cfg.txt memin.txt memout_out.txt regout_out.txt traceinst_out.txt traceunit_out.txt
    set OK=1
    for %%F in (memout regout traceinst traceunit) do (
        fc /b %%F.txt %%F_out.txt >nul 2>&1 || (
            set OK=0
            echo     %%T: %%F.txt differs  ^(compare with: fc %%T\%%F.txt %%T\%%F_out.txt^)
        )
    )
    if !OK!==1 (echo %%T  PASS) else (echo %%T  FAIL & set FAILED=1)
    popd
)

echo.
if %FAILED%==0 (echo All tests passed.) else (echo Some tests FAILED.)
exit /b %FAILED%
