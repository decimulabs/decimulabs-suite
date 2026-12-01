@echo off
rem Compila CurvePrint (curva analógica de un juego de bandas, para comparar con mediciones en un DAW).
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d %~dp0
if not exist out mkdir out
cl /nologo /std:c++20 /O2 /EHsc /utf-8 /I ..\Source\dsp /Fo:out\ /Fe:out\CurvePrint.exe CurvePrint.cpp
