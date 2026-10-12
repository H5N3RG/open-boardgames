# Open Boardgames — Roadmap

## Vision

Open Boardgames is a native, open-source collection of board games distributed as **one application**.

The user should experience the project as a coherent game collection:

- one application
- one visual identity
- one navigation system
- one settings system
- one input model
- one HUD language
- one audio/theme system
- multiple games

Internally, however, **each game remains an independent implementation**.

Chess does not need to work like Mill.
Mill does not need to work like Checkers.
Different games may use completely different:

- rules engines
- board representations
- AI implementations
- rendering approaches
- state machines
- networking logic
- persistence formats
- algorithms
- internal architectures

The common architecture exists primarily to integrate games into the application shell and provide a consistent user experience.

> **The games share a roof, not an engine.**

---

# 1. Architecture

The application consists of two conceptual layers.

```text
┌─────────────────────────────────────────────────────┐
│                 OPEN BOARDGAMES                     │
│                                                     │
│  Application Shell                                  │
│  ├── Main menu / game selection                     │
│  ├── Navigation                                      │
│  ├── Global settings                                 │
│  ├── Theme / visual identity                         │
│  ├── Audio                                            │
│  ├── Input abstraction                                │
│  ├── Window / platform integration                    │
│  ├── Common HUD components                            │
│  └── Game lifecycle                                  │
│                                                     │
│                    Game Modules                      │
│                                                     │
│   ┌───────────┐   ┌───────────┐   ┌───────────┐     │
│   │   Chess   │   │   Mill    │   │ Checkers  │ ... │
│   │           │   │           │   │           │     │
│   │ own core  │   │ own core  │   │ own core  │     │
│   │ own rules │   │ own rules │   │ own rules │     │
│   │ own AI    │   │ own AI    │   │ own AI    │     │
│   └───────────┘   └───────────┘   └───────────┘     │
└─────────────────────────────────────────────────────┘
```

## 1.1 Application Shell

The shell owns functionality that should feel consistent across the collection.

Potential responsibilities:

- application startup/shutdown
- game selection
- game lifecycle
- common navigation
- global settings
- input routing
- window management
- fullscreen handling
- theme handling
- audio management
- common dialogs
- common HUD widgets
- localization
- save/profile infrastructure where appropriate
- platform integration

The shell must **not** contain game-specific rules.

---

## 1.2 Game Modules

Every game is an independent module.

A game module may contain whatever architecture makes sense for that game.

Example:

```text
games/
├── chess/
│   ├── core/
│   ├── ai/
│   ├── notation/
│   ├── networking/
│   ├── rendering/
│   └── frontend/
│
├── mill/
│   ├── core/
│   ├── ai/
│   ├── rendering/
│   └── frontend/
│
└── checkers/
    ├── core/
    ├── ai/
    ├── rendering/
    └── frontend/
```

These structures are illustrative, not mandatory.

A game may organize itself differently if that produces a cleaner implementation.

### Important rule

**Do not create artificial abstractions merely to make all games structurally identical.**

Abstraction should be introduced only when there is a real shared requirement.

---

# 2. User Experience Goal

The collection should feel like a single polished application rather than several unrelated games bundled together.

For example:

```text
Open Boardgames
│
├── Chess
├── Mill
├── Checkers
└── ...
```

Entering any game should preserve the application's visual language:

- menus behave consistently
- navigation behaves consistently
- settings behave consistently
- HUD components share a visual vocabulary
- typography follows the same design system
- audio feedback follows the same conventions
- controller/mouse/touch interaction follows the same principles

However, the **game-specific UI remains free to adapt to the game**.

For example:

Chess may require:

- clocks
- move list
- captured pieces
- promotion UI
- notation
- engine controls

Mill may require:

- phase indicator
- remaining pieces
- mill indicators
- placement/movement controls

The shell provides the language.

The game decides what it needs to say.

---

# 3. Phase 1 — Stabilize Chess

Chess is the first production game and the reference implementation.

Before introducing major architectural changes:

- preserve existing chess functionality
- preserve existing AI functionality
- preserve networking functionality
- preserve PGN functionality
- preserve existing game rules
- preserve Android functionality
- document important existing interfaces
- identify which code is genuinely chess-specific

The goal is **not** to rewrite Chess.

The goal is to make Chess capable of living inside the future application shell.

### Deliverable

Chess can run as the first game module of Open Boardgames without losing existing functionality.

---

# 4. Phase 2 — Create the Application Shell

Extract the genuinely application-wide functionality from the current Chess application.

Introduce the collection-level concepts:

```text
Application
GameRegistry
GameSession
GameModule
Theme
Input
Audio
Settings
Navigation
```

These names are conceptual. Exact APIs should be chosen based on the existing codebase.

The shell should be able to:

1. start
2. display the game collection
3. select a game
4. initialize the selected game
5. run the game
6. return to the collection
7. switch to another game

### Deliverable

The application behaves as a game collection even if Chess is initially the only available game.

---

# 5. Phase 3 — Game Module Boundary

Define the minimum contract between the shell and a game.

The contract should answer only questions such as:

- What is this game?
- How is it started?
- How is it stopped?
- Which UI/frontend does it provide?
- Which resources does it need?
- How does it receive application-level input?
- How does it interact with common services?

Avoid imposing rules-engine requirements.

A Chess core and a Mill core do **not** need to expose the same internal data model.

### Deliverable

Chess is cleanly separated into:

```text
Application Shell
        │
        ▼
    Chess Module
        │
        ├── Chess Core
        ├── Chess AI
        ├── Chess UI
        └── Chess-specific services
```

---

# 6. Phase 4 — Shared UX Framework

Build the reusable visual language of the collection.

Potential components:

- main menu
- pause menu
- settings
- confirmation dialogs
- buttons
- panels
- notifications
- player indicators
- timers
- status displays
- HUD containers
- navigation
- common overlays

The framework should be **composable**, not restrictive.

A game should be able to use common components while still creating custom UI where necessary.

### Principle

```text
Shared UX ≠ Shared Game UI
```

The shell supplies reusable building blocks.

Games decide how to compose them.

---

# 7. Phase 5 — Second Game: Mill

Mühle is the first major architectural test.

It should be implemented as an independent game module.

Do not force Chess abstractions onto Mill.

Mill should be allowed to develop its own:

- board representation
- rules
- state machine
- move representation
- AI
- game-specific UI
- rendering logic

Only integrate it with the collection shell where necessary.

### Success criterion

The user can launch Chess and Mill from the same application and experiences both as parts of the same product.

Internally, their implementations may be radically different.

---

# 8. Phase 6 — Validate the Architecture

After Chess and Mill work inside the same application, review the architecture.

Ask:

- Which abstractions are genuinely useful?
- Which interfaces exist only because we expected them to?
- Which shell functionality is actually shared?
- Which game-specific functionality was incorrectly generalized?
- Are game modules sufficiently independent?
- Can one game evolve without breaking another?
- Can a game have a completely different internal architecture?
- Does adding a new game remain straightforward?

**Only after this validation should additional abstractions be introduced.**

---

# 9. Phase 7 — Additional Games

Potential future modules:

- Checkers / Draughts
- Solitaire variants
- Reversi
- Connect Four
- Go
- other suitable open board games

Each new game should be treated as an independent implementation.

The process should be:

```text
New Game
   │
   ├── implement its own rules
   ├── implement its own state
   ├── implement its own AI if applicable
   ├── implement its own game UI
   │
   └── integrate with Application Shell
```

Do not redesign the entire framework for every game.

---

# 10. Rendering Strategy

The collection should maintain a consistent visual language while allowing games to render their actual boards differently.

The application may provide:

- common rendering helpers
- materials/themes
- fonts
- UI primitives
- camera conventions where useful
- asset management

But games may implement their board rendering independently.

For example:

```text
Chess
 └── 3D board + pieces

Mill
 └── geometric board + stones

Solitaire
 └── card-focused presentation
```

The user should perceive these as different games inside the same product, not as unrelated applications.

---

# 11. Networking

Networking should be divided into two categories.

### Application-level networking

Potentially shared:

- connection management
- discovery
- lobby infrastructure
- transport abstraction
- common connection UI

### Game-level networking

Game-specific:

- move synchronization
- game state synchronization
- validation
- protocol semantics
- turn handling

The shell must not assume that every game synchronizes state in the same way.

---

# 12. Persistence

Shared infrastructure may provide:

- profile/settings storage
- application preferences
- recent games
- common save locations

Individual games remain responsible for their own game state and formats.

For example:

```text
profile/
├── settings
├── preferences
└── ...

games/
├── chess/
│   └── saves / PGN
│
├── mill/
│   └── saves
│
└── solitaire/
    └── saves
```

---

# 13. Android / Platform Support

Platform-specific code should remain isolated from game-specific logic where practical.

Target platforms may include:

- Linux
- Android
- Windows
- other platforms as feasible

The application shell owns platform lifecycle integration.

Game modules should not need to know whether they are running on Linux, Android, or another supported platform unless genuinely necessary.

---

# 14. Testing

Testing should happen at two levels.

### Game-level tests

Each game independently tests:

- rules
- state transitions
- legal moves
- win/loss conditions
- draws
- AI where applicable
- serialization

### Application-level tests

The shell tests:

- game discovery
- loading/unloading
- navigation
- settings
- input routing
- lifecycle
- resource management

A failure in one game's rules should not require testing every other game.

---

# 15. Current Priority

The immediate priority is **not adding many games**.

The immediate priority is proving the architecture with:

```text
Chess
  +
Application Shell
  +
Mill
```

The desired milestone is:

> **Two fundamentally different games running inside one coherent application without forcing their internal implementations to become alike.**

If that works, the architecture has proven itself.

---

# 16. Architectural Guardrails

These rules should be treated as project-level constraints.

### DO

- keep game cores independent
- share application UX
- share visual language
- share infrastructure where genuinely useful
- allow different algorithms
- allow different internal representations
- allow game-specific UI
- keep platform code isolated
- prefer composition over forced inheritance
- validate abstractions with real games

### DO NOT

- build a universal boardgame engine
- force every game to use the same board representation
- force every game to use the same move representation
- force every game to use the same AI architecture
- put game rules into the application shell
- create abstractions solely because two games happen to have a superficially similar concept
- rewrite working Chess functionality merely to satisfy an abstraction

---

# 17. Long-Term Vision

The final application should feel conceptually similar to a **native open-source game collection**:

```text
                    OPEN BOARDGAMES
                           │
              ┌────────────┴────────────┐
              │    Application Shell    │
              │                         │
              │ UX · Themes · Settings  │
              │ Input · Audio · Menu    │
              │ Platform · Lifecycle    │
              └────────────┬────────────┘
                           │
        ┌──────────────────┼──────────────────┐
        │                  │                  │
     ┌──▼───┐           ┌──▼───┐           ┌──▼───┐
     │Chess │           │ Mill │           │Dame  │
     │      │           │      │           │      │
     │ Core │           │ Core │           │ Core │
     │ AI   │           │ AI   │           │ AI   │
     │ UI   │           │ UI   │           │ UI   │
     └──────┘           └──────┘           └──────┘

       Completely independent internal implementations
       unified by one application and one UX language.
```

The collection is therefore **one product, not one engine**.
