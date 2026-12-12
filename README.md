# Open Boardgames

A native, open-source board game collection written in C++20 with [raylib](https://www.raylib.com/): one application, one interface, multiple games. The games share an application shell, not a game engine. See [`ROADMAP.md`](ROADMAP.md) for the project's goals and guidelines. The collection includes 3D **Chess**, **Nine Men's Morris**, and **Checkers**, plus the card game **Mau-Mau**. The interface uses translucent, Neverball-style popups, and the assets are generated with Blender scripts.

## Chess

- **Game modes:** two players on the same computer, against the computer (5 levels from beginner to master), or over the network (TCP, IPv4/IPv6)
- **Full rules:** castling, en passant, promotion with a choice of piece, check, checkmate, stalemate, the fifty-move rule, threefold repetition, and insufficient material
- **Time controls:** no clock, bullet, blitz, rapid, and classical (with increment)
- **Network play:** chat, draw offers, resignation, rematches with colors swapped, and connection monitoring
- **Graphics:** board reflections, soft shadows, move animations, 4 board designs, and 4 piece sets
- **Controls:** mouse and keyboard menus, a move list with piece symbols, undo, and PGN export to `~/.local/share/openboardgames/games/chess/partien/`
- **Settings:** `~/.config/openboardgames/settings.ini` (application) and `~/.config/openboardgames/games/chess/settings.ini` (chess). Existing chess3d settings are imported on first launch.

## Nine Men's Morris

- **Game modes:** two players on the same computer or against the computer (5 levels)
- **Rules:** place and move pieces, or fly when down to three pieces (can be disabled). Pieces in completed mills are protected. A player loses if they have fewer than three pieces or no legal move. Threefold repetition or 50 moves without forming a mill results in a draw.
- **Graphics:** a board with routed lines, a piece tray built into the frame, 3 board designs, and a move list (`d2`, `d2-d3`, or `d2-d3xa1` for a capture)
- **Controls:** as in chess, click a piece or a point, or drag a piece. After forming a mill, click the piece you want to remove.
- **Network play:** host or join over TCP as in chess, with chat, draw offers, resignation, and rematches with colors swapped

## Checkers

- **Variant:** German checkers on an 8×8 board, with White moving first. Men move and capture only forward. Kings can move and capture any distance along a diagonal. Captures are mandatory. Once a capture sequence starts, it must be completed, but players do not have to choose the longest sequence. Promotion ends the turn.
- **Game modes:** two players on the same computer, against the computer (5 levels), or over the network with chat, draw offers, resignation, and rematches
- **End of game:** a player loses if they have no legal move. Threefold repetition or 40 moves without a capture or a move by an uncrowned piece results in a draw.
- **Graphics:** individual beveled tiles, ridged pieces, kings shown as two stacked pieces with a crown, trays for captured pieces, and 3 board designs
- **Controls:** select a piece, then click its destination or drag it there. If a capture sequence branches, click the landing squares in order. Pieces that can make a mandatory capture are highlighted.

## Mau-Mau

- **Rules:** two players use a 32-card deck. Match the suit or rank. A seven makes the next player draw two unless they pass it on with another seven. An eight skips the next player's turn. A jack can be played on any card and lets you choose the next suit. The starting hand size (5–7 cards) and whether a jack can be played on another jack are configurable. The score is the number of rounds won.
- **Game modes:** against the computer (3 levels) or over the network
- **Graphics:** a freely rotatable 3D board with 4 designs. Wedge-shaped rests built into the front and back of the frame hold the cards at an angle. You can look around the board, but your opponent's cards show question marks from the other side. Jacks, queens, and kings feature chess pieces from the collection.
- **Controls:** click a card in your hand to play it. Click the draw pile or press Space to draw or end your turn after drawing. Playable cards are highlighted.
- **Hidden cards in network play:** the host shuffles, deals, and validates moves. The guest sees only their own hand, the top card of the discard pile, and the number of cards in the opponent's hand.

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
./build/openboardgames
ctest --test-dir build          # Chess: perft + AI; Morris: rules + AI; Checkers: perft, rules + AI; Mau-Mau: rules + AI
```

CMake automatically downloads raylib 5.5 at configure time and links it statically.

## AppImage

```sh
packaging/build_appimage.sh            # Build in an Ubuntu 22.04 container (Podman/Docker); requires glibc 2.35 or later to run
packaging/build_appimage.sh --native   # Build without a container, using the host compiler
packaging/build_appimage.sh --assets   # Regenerate the models and icon in Blender first
```

Output: `dist/OpenBoardgames-x86_64.AppImage`

## Windows

The Windows builds are cross-compiled on Linux from the same source with MinGW-w64. Two builds are available:

| Archive | Target | Graphics |
|---|---|---|
| `dist/OpenBoardgames-windows-x86_64.zip` | 64-bit Windows 7 or later | OpenGL 3.3, as on Linux |
| `dist/OpenBoardgames-windows-x86.zip` | Windows XP through 11, including older hardware | OpenGL 2.1 |

```sh
packaging/build_windows.sh             # Build both in an Ubuntu 24.04 container (Podman/Docker)
packaging/build_windows.sh --64        # Build only 64-bit (--32: build only 32-bit)
packaging/build_windows.sh --native    # Build without a container, using the host's MinGW-w64
packaging/build_windows.sh --icon      # Regenerate the icon from assets/icon.png first
```

Each archive contains a folder with `OpenBoardgames.exe` and `assets/`. You can run it from any location without installing it. The executable needs no additional DLLs.

Windows-specific code lives in `src/shell/platform_windows.cpp` and `packaging/windows/`. Settings are stored in `%APPDATA%\Open Boardgames`; saved games go in `Saved Games\Open Boardgames` (`Gespeicherte Spiele\Open Boardgames` on German Windows), or `My Documents\Open Boardgames` (`Eigene Dateien\Open Boardgames`) on XP. The controls and visuals match the Linux version. The 32-bit build uses the same shaders as Android because OpenGL 2.1 supports their shader language version.

### Windows XP

The 32-bit build also runs on Windows XP SP3 with a graphics driver that supports OpenGL 2.1. At runtime, it falls back to functions available on XP. It also provides replacements for two functions that toolchain libraries would otherwise import directly from Vista (`src/shell/platform_windows_xp.c`). All builds can play together over the network because they use the same source code.

A script checks that the executable imports only functions available on XP. Use system DLLs copied from `C:\WINDOWS\system32` on a real XP installation; Wine's DLLs are not suitable for this check.

```sh
packaging/windows/check_xp_imports.py build-windows-i686/OpenBoardgames.exe <folder-with-xp-dlls>
```

## Android

The Android app uses the same source code (`src/`) and assets (`assets/`) as the desktop version. The `android/` directory contains only the packaging files (Gradle project, manifest, activity, and icon). The platform layer (`src/shell/platform_android.cpp`) handles touch controls with dedicated buttons, portrait and landscape layouts, and text input through the on-screen keyboard. Network games stay connected when you switch to another app.

```sh
cd android && gradle assembleDebug     # Output: android/build/openboardgames-<version>-debug.apk
```

See [`android/README.md`](android/README.md) for requirements and details.

## Assets

All models are generated with Blender scripts, one per game:

```sh
blender --background --factory-startup --python blender/make_chess_assets.py -- .   # Staunton-style pieces and board frame
blender --background --factory-startup --python blender/make_mill_assets.py -- .    # Piece, routed board, inlay, and frame with tray
blender --background --factory-startup --python blender/make_checkers_assets.py -- . # Man, king, tiles, and frame with trays
blender --background --factory-startup --python blender/make_maumau_assets.py -- .   # Card atlas (one render pass, about 30 s), board, inlays, and frame with card rests
blender --background --factory-startup --python blender/make_icon.py -- .            # App icon from the finished assets: chess king, checker, and ace
```

The font is DejaVu Sans Bold (see `assets/fonts/DejaVu-LICENSE.txt`).

## Controls (Chess)

| Input | Action |
|---|---|
| Left-click / drag | Select and move a piece |
| Right or middle mouse button, arrow keys, WASD | Rotate the camera |
| Mouse wheel, Page Up/Page Down | Zoom |
| F / C | Flip the board / reset the camera |
| U, Ctrl+Z | Undo a move (not available in network play) |
| M | Toggle the move list |
| Enter, T | Open chat (network play) |
| Esc | Open the menu |

## Network protocol

The collection uses a line-based TCP protocol on port 5555 by default. Each game has its own protocol: `src/games/chess/protocol.hpp` (still version 1 and compatible with chess3d clients), `src/games/mill/protocol.hpp`, `src/games/checkers/protocol.hpp`, and `src/games/maumau/protocol.hpp`. The shared lobby (`src/shell/lobby.*`) handles connection setup, heartbeats (`PING`), `CHAT`, `BYE`, and `ERROR`. Each game handles the rest. The handshake identifies the game and protocol version. If they do not match, the host rejects the connection with an explanation. Incoming moves are always checked for legality. In board games, both sides maintain the game state and exchange moves. In Mau-Mau, the host maintains the game state and sends the guest only what they are allowed to see.

## Project structure

```
src/main.cpp              Application entry point
src/shell/                Application shell: window, game selection, settings, dialogs, notifications
  game_module.hpp         Interface between the application and games (lifecycle, settings tabs)
  shell.*                 Main loop, game selection, and shared services for games
  gui.*                   Neverball-style immediate-mode GUI
  render3d.*              Lighting shader, orbit camera, and highlight textures for 3D games
  hud.*                   HUD components: player panels, status line, move list, hints, chat input
  lobby.*                 Network lobby: connection menu, waiting/connecting, monitoring, chat
  audio.*  net.*  ini.*   Sound effects, line-based TCP transport, and key=value files
  platform.*              Asset, settings, and data paths (one platform_*.cpp per platform)
src/games/games.cpp       List of games
src/games/chess/          Self-contained chess module
  chess.*                 Rules, move generation, SAN/PGN
  ai.*                    Alpha-beta search (PVS, TT, quiescence) on a background thread
  render.*                3D scene, shaders, reflections, animations, camera
  module.*                Screens, gameplay, HUD, network play
  protocol.hpp            Network protocol
src/games/mill/           Self-contained Nine Men's Morris module
  mill.*                  Board, move rules, game progression, notation
  ai.*                    Alpha-beta search on a background thread
  view.*                  3D board, pieces, tray, highlights, animations
  module.*                Screens, gameplay, HUD, network play
  protocol.hpp            Network protocol
src/games/checkers/       Self-contained checkers module
  checkers.*              Board, move rules (capture sequences), game progression, notation
  ai.*                    Alpha-beta search on a background thread
  view.*                  3D board, pieces, trays, highlights, animations
  module.*                Screens, gameplay, HUD, network play
  protocol.hpp            Network protocol
src/games/maumau/         Self-contained Mau-Mau module
  maumau.*                Cards, move rules, player-specific view of the table
  ai.*                    Computer opponent (sees only what a player can see)
  view.*                  3D board with card rests, two-sided cards from the atlas, animations
  module.*                Screens, gameplay, HUD, network play
  protocol.hpp            Network protocol
assets/fonts, icon.png    Application assets
assets/games/<id>/        Models and textures for each game
```

To add a game, create an asset script in `blender/` and a directory under `src/games/<id>/` with a `GameModule` class. Register the game in `src/games/games.cpp` and add its source files to `CMakeLists.txt`. Each game defines its own internal structure.

For development, `openboardgames [--game <chess|mill|checkers|maumau>] [--scene <name>] --shot bild.png [--frames N]` renders a scene in a hidden window and saves a screenshot. Available scenes:

- Chess: `newgame game pause mate promo closeup black network host join help`
- Nine Men's Morris: `newgame game pause mill moving closeup network host join help`
- Checkers: `newgame game pause kings closeup network host join help`
- Mau-Mau: `newgame deal game many wish behind side closeup pause won network host join help`
- `autohost` and `autojoin` let two instances play several rounds over the network automatically. `settings` is available for all games.

Use `--game <id>` on its own to launch directly into that game.

### Language

The display settings offer System (Auto), Deutsch and English. Auto uses the local device's UI locale (German if available, English otherwise). A manual choice is stored in `settings.ini` and takes precedence over the device locale. Network commands and saved game formats are unchanged. Existing player names are preserved. Already displayed notifications and generated player labels may retain their previous language until a new game is started.
