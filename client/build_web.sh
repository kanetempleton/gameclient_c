#!/bin/bash
# Builds the browser (WebAssembly) version of the client with Emscripten.
#
#   brew install emscripten        # macOS, once
#   ./build_web.sh                 # from this folder
#
# Output goes to web/: game.js, game.wasm and game.data (the assets). Copy
# those three files to the website's static/game/ folder.
#
# Notes:
#  - SDL2, SDL2_image and SDL2_ttf are Emscripten "ports": emcc downloads and
#    builds them the first time (takes a few minutes, then they're cached).
#  - ASYNCIFY lets the existing game loop (with SDL_Delay) run in a browser
#    without rewriting it as a per-frame callback.
#  - The socket becomes a WebSocket; the page sets Module.websocket.url to the
#    website's relay (/game/ws).

set -e
cd "$(dirname "$0")"
mkdir -p web

SOURCES="*.c gfx/*.c gfx/ui/*.c gfx/text/*.c gfx/component/*.c gfx/state/login/*.c gfx/state/game/*.c gfx/state/game/builder/*.c gfx/state/game/infobox/*.c gfx/state/game/cpanel/*.c gfx/state/game/cpanel/cstate/*.c gfx/state/game/map/*.c gfx/state/game/hud/*.c gfx/state/game/hud/menus/*.c gfx/state/game/entity/*.c net/*.c net/communication/*.c util/*.c"

emcc -O2 -fcommon -w $SOURCES \
    -sUSE_SDL=2 -sUSE_SDL_IMAGE=2 -sSDL2_IMAGE_FORMATS='["png","bmp"]' -sUSE_SDL_TTF=2 \
    -sASYNCIFY -sASYNCIFY_STACK_SIZE=65536 \
    -sALLOW_MEMORY_GROWTH=1 -sINITIAL_MEMORY=67108864 \
    -sEXIT_RUNTIME=0 \
    --preload-file data \
    -o web/game.js

echo "built: $(ls -1 web | tr '\n' ' ')"
