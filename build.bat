@echo off
taskkill /F /IM rt_benchmark.exe 2>nul
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
cl /O2 /EHsc *.cpp /Fe:rt_benchmark.exe /link winmm.lib
