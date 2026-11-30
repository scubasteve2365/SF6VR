@echo off
rem Builds sf6vr_eyesize.exe (static CRT, no extra runtime needed). Run from this folder.
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /O2 /MT /EHsc /DUNICODE /D_UNICODE /I..\build\_deps\openxr-src\include sf6vr_eyesize.cpp /link /SUBSYSTEM:CONSOLE /OUT:sf6vr_eyesize.exe
