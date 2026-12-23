#!/usr/bin/env bash
# Builds the web version: Arcadian.cpp -> arcadian.js (the WebAssembly is embedded inside it,
# so index.html also works when you simply double-click it).
# Needs Emscripten (https://emscripten.org/docs/getting_started/downloads.html).
# Tested with emcc 3.1.6.
set -e
cd "$(dirname "$0")"
emcc -std=c++14 -O2 -Wno-unused-function Arcadian.cpp -o arcadian.js \
  -sSINGLE_FILE=1 -sALLOW_MEMORY_GROWTH=1 -sENVIRONMENT=web \
  -sEXPORTED_RUNTIME_METHODS=stringToUTF8,lengthBytesUTF8,UTF8ToString \
  -sEXPORTED_FUNCTIONS=_main,_malloc,_free,_web_key,_web_mouse,_web_blur
echo "Built arcadian.js - open index.html (or run: python -m http.server 8000)"
