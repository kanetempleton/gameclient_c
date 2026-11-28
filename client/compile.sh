#!/bin/bash
# Builds the desktop client: ./compile.sh  ->  ./main
# Needs SDL2, SDL2_image and SDL2_ttf
#   macOS:  brew install sdl2 sdl2_image sdl2_ttf
#   Debian: sudo apt-get install libsdl2-dev libsdl2-image-dev libsdl2-ttf-dev
# Run it with GAME_HOST / GAME_PORT pointing at a game server (default 127.0.0.1:10000).
set -e
cd "$(dirname "$0")"
SOURCES="*.c gfx/*.c gfx/ui/*.c gfx/text/*.c gfx/component/*.c gfx/state/login/*.c gfx/state/game/*.c gfx/state/game/builder/*.c gfx/state/game/infobox/*.c gfx/state/game/cpanel/*.c gfx/state/game/cpanel/cstate/*.c gfx/state/game/map/*.c gfx/state/game/hud/*.c gfx/state/game/hud/menus/*.c gfx/state/game/entity/*.c net/*.c net/communication/*.c util/*.c"
CFLAGS="$(pkg-config --cflags sdl2 SDL2_image SDL2_ttf 2>/dev/null || true)"
LIBS="$(pkg-config --libs sdl2 SDL2_image SDL2_ttf 2>/dev/null || echo -lSDL2 -lSDL2_image -lSDL2_ttf)"
# pkg-config gives .../include/SDL2; the code includes "SDL2/SDL.h", so add the parent too
INC="$(echo "$CFLAGS" | tr ' ' '\n' | grep '^-I' | sed 's|/SDL2$||' | tr '\n' ' ')"
gcc -O2 -fcommon -w $CFLAGS $INC -pthread -o main $SOURCES $LIBS -lm
echo "built ./main"
