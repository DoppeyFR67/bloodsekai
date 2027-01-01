@echo off
rem env.cmd   puts Microsoft's headers and libraries, the pinned Blood (0.0.23) and Clang on the path of this window. BLOODSEKAI_TOOLS says where Blood and Clang are unpacked; if they are not there, the ones already on the path are used
if not defined BLOODSEKAI_TOOLS set "BLOODSEKAI_TOOLS=K:\Tools"
call "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if exist "%BLOODSEKAI_TOOLS%\llvm-23.1.7\LLVM\bin" set "PATH=%BLOODSEKAI_TOOLS%\llvm-23.1.7\LLVM\bin;%PATH%"
if exist "%BLOODSEKAI_TOOLS%\blood-0.0.23\bin" set "PATH=%BLOODSEKAI_TOOLS%\blood-0.0.23\bin;%PATH%"
if exist "%BLOODSEKAI_TOOLS%\blood-0.0.23\bin" set "BLOOD_CACHE_DIR=%BLOODSEKAI_TOOLS%\blood-cache"
