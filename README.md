NOTE: ALL CODE AND FILES FOR THIS PROJECT ARE LOCATED INSIDE OF THE "client" DIRECTORY. IGNORE THE OTHER FILES AND DIRECTORIES IN THE MAIN DIRECTORY BECAUSE THEY WERE UPLOADED THERE BY MISTAKE.

# client_c
multiplayer game client written in C using SDL2



to run:

open terminal/command prompt

0. run the server first (see readme file in the server folder)
1. cd to this directory (ex: "cd user/desktop/client")
2. type "./compile.sh" (or copy and paste the entire file into the terminal window)
3. type "./main" to run the server

* server must be online before the client can run, so run this program first!
* note that if using a windows computer, you may need to change all forward slashes '/' to back slashes '\' in compile.sh

** YOU MAY NEED THE SDL2 LIBRARY INSTALLED ON YOUR COMPUTER TO SUCCESSFULLY COMPILE THIS
- try skipping step 2 if you are on a mac and see if the already-compiled output files will run fine
- if this doesn't work and you're determined to run it, google how to intsall SDL2


## Browser version (2026 update)

The client also builds to WebAssembly with Emscripten and runs in a web page
(kanetempleton.com/play):

```
brew install emscripten     # once
cd client
./build_web.sh              # writes web/game.js, game.wasm, game.data
```

In the browser the socket becomes a WebSocket to the URL the page sets in
`Module.websocket.url`; the website relays it to the game server. Networking
runs on the main loop instead of a thread there (see `net/client.c`).

The native build still works (`./compile.sh`, needs SDL2, SDL2_image and
SDL2_ttf, e.g. `brew install sdl2 sdl2_image sdl2_ttf`). Set `GAME_HOST` /
`GAME_PORT` to connect somewhere other than 127.0.0.1:10000.
