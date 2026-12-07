@echo off
rem ===========================================================================
rem  str.cmd - run the project on Windows with Docker Desktop (no WSL setup).
rem  From the project folder:   str COMMAND [arguments]
rem  In PowerShell type .\str instead of str
rem ===========================================================================
setlocal
set IMG=str-airport
set CMD=%~1
if "%CMD%"=="" goto help
shift
set ARG1=%~1
set ARGS=
:collect
if "%~1"=="" goto dispatch
set ARGS=%ARGS% %1
shift
goto collect

:dispatch
if /i "%CMD%"=="build"     goto build
if /i "%CMD%"=="demo"      goto demo
if /i "%CMD%"=="tutorial"  goto tutorial
if /i "%CMD%"=="sched"     goto sched
if /i "%CMD%"=="race"      goto race
if /i "%CMD%"=="inversion" goto inversion
if /i "%CMD%"=="load"      goto load
if /i "%CMD%"=="bench"     goto bench
if /i "%CMD%"=="up"        goto up
if /i "%CMD%"=="inject"    goto inject
if /i "%CMD%"=="down"      goto down
if /i "%CMD%"=="shell"     goto shell
if /i "%CMD%"=="run"       goto run
echo Unknown command: %CMD%
echo.
goto help

:build
docker build -t %IMG% .
goto :eof

:demo
docker run --rm %IMG% ./run_demo.sh
goto :eof

:tutorial
docker run --rm %IMG% ./run_tutorial.sh
goto :eof

:sched
docker run --rm %IMG% ./build/schedsim%ARGS%
goto :eof

:race
docker run --rm %IMG% ./build/race_demo
goto :eof

:inversion
docker run --rm --cap-add=SYS_NICE %IMG% ./build/inversion_live
goto :eof

:load
docker run --rm %IMG% ./build/load_test
goto :eof

:bench
if /i "%ARG1%"=="serve" (docker run --rm -p 5000:5000 %IMG% ./run_bench.sh%ARGS%) else (docker run --rm %IMG% ./run_bench.sh%ARGS%)
goto :eof

:up
docker compose up
goto :eof

:inject
docker compose run --rm inject%ARGS%
goto :eof

:down
docker compose down
goto :eof

:shell
docker run --rm -it %IMG% bash
goto :eof

:run
docker run --rm -it %IMG%%ARGS%
goto :eof

:help
echo Usage: str COMMAND [arguments]
echo.
echo   build        build the image (again after every code change)
echo   demo         demo 1: the airport scenario
echo   tutorial     demo 2: the de-icing tutorial
echo   sched FILE [options]   scheduling simulator, e.g.
echo                str sched sched/examples/airport.txt --compare
echo   race         race condition, then fixed by semaphore + mutex
echo   inversion    priority inversion live, fixed by PIP / PCP
echo   load         load the data files (CSV, JSON, JSONL)
echo   bench        message load: round-trip time at 10 to 10 000 msg/s
echo   bench serve  2-PC test, 1st PC: broker + echo (port 5000)
echo   bench IP     2-PC test, 2nd PC: measure against the 1st PC
echo.
echo   up           distributed: one container per node (Ctrl+C to stop)
echo   inject       2nd window: play data/scenario.jsonl into "up"
echo   inject --delay TU701 25 / --gate-down G12 / --queue 150 / --icing TU702
echo   down         remove the "up" containers
echo.
echo   shell        a Linux terminal inside the image
echo   run CMD      run any command inside the image, e.g. str run ./build/load_test
goto :eof
