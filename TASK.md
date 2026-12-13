# TASK — OpenBoardgames: Domino assets for Claude Code

**Project:** H5N3RG/open-boardgames
**Branch:** feature/domino-module
**Goal:** Build reproducible Blender assets for a new Domino module. Work only on this feature branch; do not merge to main.

## Repository context (verified)
- C++20, CMake, raylib 5.5; existing games: chess, mill, checkers, maumau.
- src/shell/game_module.hpp defines start(), stop(), update(), draw() and game-local settings.
- src/games/games.cpp registers game modules; CMakeLists.txt explicitly lists module sources.
- Blender scripts: blender/make_maumau_assets.py, make_mill_assets.py, make_chess_assets.py, make_checkers_assets.py.
- Game-specific models live in assets/games/<game>/models; raylib loads GLB, and Mau-Mau also uses a generated PNG atlas.
- Inspect src/games/maumau/view.cpp, src/shell/render3d.* and existing Blender scripts to match coordinates/materials/scale.

## Assignment (Blender / visual assets only)
1. Create blender/make_domino_assets.py and make it runnable headlessly:
   blender --background --python blender/make_domino_assets.py -- "$(pwd)"
2. Generate exactly 28 unique double-six domino faces, one for each unordered pair (a,b), 0 <= a <= b <= 6. Use conventional accurate 0–6 pip layouts on both halves. Deterministic tile IDs and a documented face mapping are mandatory.
3. Build efficient assets using a reusable subtly-bevelled tile mesh and either a PNG atlas (preferred) or another documented compact solution. Avoid 28 heavyweight redundant geometry files. Visual style: classic ivory tiles, dark pips, readable middle separator, polished but understated tabletop, optional unobtrusive frame.
4. Save generated assets in assets/games/domino/ (e.g. models/tile.glb, models/table.glb, domino_atlas.png). Ensure GLB compatibility with raylib and no exotic shader dependencies. Respect raylib/glTF coordinate orientation, file paths and existing model scale.
5. The logical domino chain is dynamic. Do NOT bake fixed positions into the tabletop or game rules. The future domino::TableView handles tile placement/rotation, corner turns, camera and hit testing.
6. Plan for Android and desktop: small geometry, appropriate texture sizes/filters, readable pips on mobile, theme color configurability. No external proprietary assets.
7. Document integration details in docs/DOMINO_ASSETS.md: axes, units, origins, aspect ratio, materials, UV atlas formula/table, file list, face orientation, tinting strategy and expected raylib loading/unloading.
8. Produce at least one representative Blender preview/render and validate pip ordering, UVs and tile readability. Document exact Blender version, run commands, results, asset size and limitations.

## Boundaries
- Do not refactor or alter existing four games without an independently justified compatibility fix.
- Do not modify the GameModule contract or shared shell architecture unless absolutely required.
- Do not prematurely extract common primitives; report concrete duplication first.
- Gameplay, AI, network, player counts and rules are outside this Blender task.
- Avoid temporary/cache files and machine-specific paths in git.
- Make incremental, reviewable commits to feature/domino-module; no force pushes, no direct commits to main.

## Definition of done
- Blender script reproducibly exports documented GLB/PNG assets.
- Exactly 28 double-six face combinations appear once, with correct conventional pips.
- A raylib developer can load/position/rotate the mesh and select a face without reverse-engineering dimensions or UVs.
- Existing assets remain unchanged, no regressions introduced in existing games.
- Tests and preview actually run; any skipped checks clearly reported, never claimed as passed.
- Deliver script, distributable assets, documentation, preview artifact and a handoff note for C++ implementation.
