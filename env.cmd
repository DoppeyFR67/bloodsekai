@echo off
rem env.cmd   puts Microsoft's headers and libraries, the pinned Blood and Clang on the path of this window; Blood, Clang and the cache live in K:\Tools
call "C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
set "PATH=K:\Tools\blood-0.0.23\bin;K:\Tools\llvm-23.1.7\LLVM\bin;%PATH%"
set "BLOOD_CACHE_DIR=K:\Tools\blood-cache"
