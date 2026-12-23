@echo off
rem Builds the web version: Arcadian.cpp -> arcadian.js (WebAssembly embedded inside).
rem Needs Emscripten: run emsdk_env.bat first so that emcc is on the PATH.
rem Tested with emcc 3.1.6.
cd /d "%~dp0"
call emcc -std=c++14 -O2 -Wno-unused-function Arcadian.cpp -o arcadian.js -sSINGLE_FILE=1 -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=web -sEXPORTED_RUNTIME_METHODS=stringToUTF8,lengthBytesUTF8,UTF8ToString -sEXPORTED_FUNCTIONS=_main,_malloc,_free,_web_key,_web_mouse,_web_blur
if errorlevel 1 (echo Build failed & exit /b 1)
echo Built arcadian.js - open index.html
