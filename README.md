# Multiplayer C Game: Client

**▶ Play it in your browser: [kanetempleton.com/play](https://kanetempleton.com/play)**

This is the client for a small 2D multiplayer game I wrote from scratch in C with SDL2 in 2019. The same C code builds as a desktop app and, compiled with Emscripten, as WebAssembly in a web page. Since 2026 it's a free-for-all world builder:

- anyone can build on blank parts of the map
- players draw their own tiles and NPCs in a pixel art editor
- players write what their NPCs say
- every player designs their own character, and there are private messages, a minimap and RuneScape-style menus

The server is in [gameserver_c](https://github.com/kanetempleton/gameserver_c).

![Screenshots: talking to an NPC, the map editor, the pixel art editor and the world map](docs/screenshots.png)

![Screenshots: the character creator, chat above heads with the inventory, private messages, and the equipment tab](docs/interface.png)

> All of the client's code is in the `client/` folder. The files at the top level of this repo were uploaded there by mistake in 2019 and aren't used.

## Playing

| | |
|--|--|
| Log in | type a username, press **Tab** or **Enter**, type a password, press **Enter**. A new username creates an account, and you design your character before you start. |
| Move | arrow keys, or click where you want to go. Your character finds a way around walls, or gets as close as it can. At the edge of the map, click the yellow arrow beside you to step into the next area. |
| Chat | type, then **Enter**. Players in the same chunk see it in the chat box and in yellow above your head. |
| See who someone is | hover the mouse over them |
| Talk to an NPC | click it. You walk up to it first. |
| Fight | click a creature that can't talk, or right click one you can attack. You walk up to it and keep attacking until one of you wins. |
| Pick up an item | click it on the ground |
| Minimap | bottom right: your chunk and the eight around it. Click it for the world map. |
| World map | the map icon (top right). Click a chunk, then **Travel here** |

### Menus

The icons at the top right open these tabs:

| Icon | Tab |
|--|--|
| Sword | **Combat Options:** Punch or Kick, and how fighting works |
| Sack | **Inventory:** 40 slots. Everyone starts with $25. Click an item to wear or wield it. |
| Helmet | **Equipment:** head, torso, legs, feet, hands, weapon and shield slots, and your damage, accuracy and DEF bonuses. Click a worn item to take it off. |
| Graph | **Stats:** level and XP, health, power and Cardio. Click a stat to see what it does. When you level up, click the skill you want to raise: Health (live longer), Power (hit harder) or Cardio (swim longer). |
| Book | **Quest Book:** red = not started, yellow = started, green = done |
| Map | the world map |
| Chat bubble | **Messages:** private messages. Click **Message player** and type a name, or click a conversation. Unread messages show as a red badge. |
| Note | **Music Player** (no songs yet) |
| Wrench | **Settings:** the map editor and **Change appearance** |
| "i" | **Information:** your account, change your password, and the game version |
| Exit | **Log out** |

### On a phone

The website version detects phones and tablets and switches to touch controls:

- **Moving:** tap to walk, and tap the yellow edge arrows to change area.
- **Typing:** tap the chat box, or any text box, to bring up the keyboard.
- **NPCs:** tapping an NPC that can both talk and fight asks which you want.
- **Players:** tapping a player shows their name.
- **Lists:** drag to scroll.

### Building

Open the wrench tab (top right) and click **Open Map Editor** or **Open NPC Editor**.

- **Map Editor**
  - Pick a tile from the drop-down list. You can type to search it.
  - Then paint: click or drag to **Paint** (1×1, 2×2 or 3×3 brush), **Fill** an area, or **Pick** a tile from the map.
  - **Save** sends the chunk to the server. **Revert** throws your changes away.
- **Who can build where.** The banner at the top of the map tells you whether you can edit the chunk you're in:
  - **Blank:** anyone can build here.
  - **Yours:** you built it.
  - **Admin:** you're an admin.
  - **Locked:** built by someone else.
- **Create Tile** opens the pixel art editor:
  - 32×32 pixels and a 64-colour palette
  - pencil, fill, eraser and colour picker tools, brush sizes 1–4
  - undo (Ctrl+Z), flip, and a tiled preview
  - "start from an existing tile", which copies one in to edit
  - Tile settings:
    - **Walkable** or solid.
    - **Slowness** 0–9: slowness 1 walks at half speed, 2 at a third, and so on.
    - **Damage/sec** while standing on it, e.g. lava.
    - **Swimming:** uses up your Cardio; once it runs out you take 1 damage a second.
- **Edit Tile** changes a tile's picture, name or settings. Admins can edit any tile; players can edit the ones they made.
- **NPC Editor**
  - Pick an NPC from the list, then click the map to place it. Talking NPCs offer the dialogue editor.
  - **Create NPC** / **Edit NPC** set its picture, name, level (0 hides it), hitpoints, options, max hit, DEF, respawn time (default 60 seconds), and movement:
    - **Wanders N:** walks around within N tiles of where it was placed (0 stays put).
    - **Walks through N:** can cross tiles up to slowness N, e.g. 1 lets a seagull cross slowness-1 water. Solid tiles never.
  - **Remove NPCs:** click an NPC to remove it. Admins can remove any NPC, players the ones they placed.
  - Click an NPC you placed to edit what it says.

### The tutorial

Talk to the Tour Guide and ask for a tutorial. He explains building, gives you a sword, and sends you to defeat the raccoon in the chunk south of him. Bring him its tail and he makes you a Raccoon Tail Hat.

### Health and combat

- Fighting works like RuneScape's: 0.6 second ticks, and an attack every 4 ticks while you stand next to (or diagonal to) what you're fighting.
- Hits show as red hitsplats and misses as blue ones, and a health bar appears over anyone in a fight.
- Defeated creatures drop their item and come back after their respawn time.
- Health comes back slowly when you're safe. At 0 you see "You died." and return to the spawn point with full health.

## Building the client

All the code is in `client/`.

**Desktop** (macOS or Linux, needs SDL2, SDL2_image and SDL2_ttf):

```
brew install sdl2 sdl2_image sdl2_ttf          # macOS
sudo apt-get install libsdl2-dev libsdl2-image-dev libsdl2-ttf-dev   # Debian/Ubuntu

cd client
./compile.sh
GAME_HOST=127.0.0.1 GAME_PORT=10000 ./main
```

Run a [server](https://github.com/kanetempleton/gameserver_c) first.

**Browser** (WebAssembly):

```
brew install emscripten     # once
cd client
./build_web.sh              # writes web/game.js, web/game.wasm, web/game.data
```

The page sets `Module.websocket.url`. Emscripten turns the game's TCP socket into a WebSocket to that URL, and the website relays it to the game server. See [`/play`](https://kanetempleton.com/play) for a working page.

## How the code is laid out

```
client/
  main.c                     connect, then run the GUI loop
  net/client.c               socket I/O, polled once per frame, '\0'-framed messages
  net/communication/         message parsing (HandleReplies.c) and sending
  gfx/GUI.c                  SDL window, event loop
  gfx/state/login/           login screen
  gfx/state/game/            the game screen: map, HUD, chat box
  gfx/state/game/builder/    map editor, pixel art editor, NPCs, dialogue, world map
  gfx/ui/                    small immediate-mode UI toolkit, palette and art, tile/NPC library
  data/assets/               PNGs and fonts (bundled into game.data for the web)
```

Some notes on how it works:

- **Networking.** The game is single-threaded. The GUI loop calls `clientPoll()` every frame, so network replies can safely change what's on screen. This is also how it runs in the browser, which has no threads.
- **Builder windows.** These use a small immediate-mode toolkit (`gfx/ui/UI.c`): buttons, text fields, drop-down lists, toasts and overlays. A widget draws itself and reports clicks in the same call.
- **Player-made pixel art** travels as 1024 characters, one per pixel, each naming one of 64 palette colours. The palette was taken from the colours in the original hand-drawn tiles and sprites.
- **Art is fetched on demand** and cached. Requests are batched and throttled, because the website's relay disconnects clients that send more than 60 messages a second.

## History

I started this in May 2019 to get good at C. The development blog is on [kanetempleton.com/gamedevc](https://kanetempleton.com/gamedevc).

In 2026 I brought it back:

- **Browser build:** a WebAssembly version with a WebSocket connection.
- **Bug fixes:** memory and crash bugs, such as buffer overflows in text rendering and the login screen.
- **New features:**
  - the builder, the NPC art and dialogue, and the world map
  - a character creator: body, skin, hair, shirt, legs and colours, drawn in layers
  - items, equipment, combat, XP, and a tutorial quest
  - chat above heads, names on hover, a minimap, private messages and the menu tabs
  - touch controls and an on-screen keyboard for phones
