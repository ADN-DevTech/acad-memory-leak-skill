@echo off
REM memxperfex.bat — xperf heap + kernel trace, interactive (pause between start and stop).
REM Usage: memxperfex.bat <PID>  (run BEFORE launching target, or get PID via Task Manager)
REM Requires: Windows Performance Toolkit (xperf), Administrator.
REM Output: C:\temp\combined.etl  — open in WPA, Graph: Memory > Heap Allocations Outstanding

if .%1. == .. (
    echo Usage: memxperfex.bat ^<PID^>
    goto end
)

if not exist C:\temp mkdir C:\temp

xperf -on DISPATCHER+PROC_THREAD+LOADER+PROFILE+CSWITCH ^
      -stackwalk PROFILE+CSWITCH+ReadyThread ^
      -Buffersize 1024

xperf -start heapsession -heap -pids %* ^
      -stackwalk HeapAlloc+HeapRealloc ^
      -Buffersize 1024

echo.
echo Trace running. Exercise the target now, then press any key to stop.
pause

xperf -stop heapsession -d C:\temp\heap.etl
xperf -d C:\temp\kernel.etl
xperf -merge C:\temp\heap.etl C:\temp\kernel.etl C:\temp\combined.etl

echo.
echo Trace saved: C:\temp\combined.etl
echo Opening in WPA...
C:\temp\combined.etl

:end
