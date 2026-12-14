# <img src="Assets/logo.png" width="24"/> StarEngine

<p align=center>
    <img src="https://github.com/SirDiabo/StarEngine/blob/main/Assets/Branding/StarEngineLogo.png?raw=true" alt="StarEngine Logo" width="500">
</p>

<p align="center">
    <a href="https://github.com/SirDiabo/StarEngine/commits">
        <img src="https://img.shields.io/github/last-commit/SirDiabo/StarEngine?color=green&style=for-the-badge" alt="Last Commit" />
    </a>
    <a href="https://github.com/SirDiabo/StarEngine/releases/latest">
        <img src="https://img.shields.io/github/v/release/SirDiabo/StarEngine?color=orange&style=for-the-badge" alt="Latest release" />
    </a>
    <a href="https://github.com/SirDiabo/StarEngine/releases">
        <img src="https://img.shields.io/github/downloads/SirDiabo/StarEngine/total?color=olive&style=for-the-badge" alt="Downloads" />
    </a>
</p>
<p align="center">
    <a href="LICENSE">
        <img src="https://img.shields.io/github/license/SirDiabo/StarEngine?color=white&style=for-the-badge" alt="LICENSE" />
    </a>
    <a href="https://ko-fi.com/sirdiabo">
        <img src="https://img.shields.io/badge/Ko--fi-support-FF5E5B?logo=kofi&logoColor=white&style=for-the-badge" alt="Ko-fi" />
    </a>
    <a href="https://discord.com/invite/whKrADRjG4">
        <img src="https://img.shields.io/discord/1299326837557821460?color=7289da&style=for-the-badge" alt="Discord" />
    </a>
</p>

StarEngine is a free and open source 3D game engine that uses [raylib](https://github.com/raysan5/raylib) as its base framework. It features a modular design that allows rendering, scripting and other systems to be added, replaced or turned off without touching the engine core, so your project only includes what it needs.

> **StarEngine is in early development!** APIs, file formats and editor behavior are subject to change, and projects made with one version may need migrating for the next.

<p align="center">
    <img src="Assets/Branding/starengine.png" width="720"/> 
</p>

## Features

- Level editor with a viewport, gizmos, grid snapping, an outliner and a place-actors panel
- Actors built from components: mesh, camera, light, audio, collision, physics, input and widget. Components can be nested under each other
- Quick actors for meshes, lights, cameras, audio and trigger volumes. They are ordinary actors with their components already added, and an empty actor is available for building your own
- Promote To Class turns a placed actor into a reusable actor asset
- Placed actors can override component properties, component transforms and exposed variables without changing their class
- Variables can be exposed on spawn, so each placed actor gets its own value
- Actors can be attached to other actors, components can be re-parented, and a component can be detached into a new actor while the game runs
- Two programming interfaces, a visual one and a text one, that you pick per actor and per widget
- Widget system for UI, with its own editor tab and hierarchy
- Skeletal animation, plus OBJ and GLB model import
- Collision with named collision layers
- Frustum and distance culling for meshes
- Audio mixer on its own thread, with buses, effects and distance attenuation
- Sequencer for music, with a piano roll, MIDI and SoundFont import
- Save slots and input mappings, configured once per project
- Actors and components are referenced by stable IDs, so renaming one does not break maps, instance overrides, saves or graph references
- Actor replication for multiplayer, including actors spawned at runtime
- Packaging to a standalone game, with compression, integrity checks and obfuscation
- In-editor profiler
- Modules: rendering, scripting and more can be added, replaced or turned off without touching the engine core

## Building

StarEngine uses CMake, and raylib is included as a git submodule, so clone recursively:

```
git clone --recursive https://github.com/SirDiabo/StarEngine.git
cd StarEngine
cmake -S . -B build
cmake --build build --config Release
```

If you already cloned without `--recursive`, run `git submodule update --init` first.

This builds the editor as `StarEngine`. A runtime-only build, used for packaged games, is available with `-DSTARENGINE_BUILD_GAME=ON`.

On Debian and Ubuntu, install the X11 and OpenGL development packages before building:

```
sudo apt-get install build-essential cmake libx11-dev libxcursor-dev libxrandr-dev libxinerama-dev libxi-dev libxext-dev libxfixes-dev libwayland-dev libxkbcommon-dev libgl1-mesa-dev
```

Unit tests are built with `-DSTARENGINE_BUILD_TESTS=ON` and run with `ctest --test-dir build`.

Prebuilt editor builds for Windows, Linux and macOS are attached to each [release](https://github.com/SirDiabo/StarEngine/releases).

## Projects

Projects are stored as `.starproject` files in `Documents/StarProjects/`.

Each project contains:
- `Content/` - Assets managed by the content browser
- `Config/` - Project configuration files
- `Saved/` - User settings, logs, the build cache and other temporary data

New projects include a `.gitignore` that excludes `Saved/` and `Packaged/`. `Config/` is meant to be committed.

A new project opens with an empty map that has not been saved yet. You can build in it right away. The first save, with the save button or Ctrl+S, asks for a name and a folder. Maps are `.starmap` files.

One engine unit is one centimeter.

## Programming Interfaces

Actor and widget logic is written through a programming interface. Each one is a module, you can use several in the same project, and the core engine does not depend on any of them.

### Stargraph
<p align="center"> 
    <img src="Assets/Branding/stargraph.png" width="720"/> 
</p>

A node based visual scripting system.

- **Nodes** - Building blocks with input/output pins. Long nodes can be collapsed, and reroute nodes keep links tidy
- **Links** - Connections between node pins
- **Variables** - Graph-local and object properties. A variable can be exposed on spawn, which shows its value in the details panel of every placed actor instance
- **Functions** - Your own nodes, edited as their own graphs. A function can be pure, which makes its call node a data only node without exec pins

### Starscript
<p align="center"> 
    <img src="Assets/Branding/starscript.png" width="720"/> 
</p>

A small, Python-like text language with its own code editor, including completion, diagnostics and undo.

```
# My Player Actor
var speed = 250.0
var jumps: int = 0
var grounded = true

event BeginPlay():
    print("Hello from Starscript")

event Input("Jump"):
    if grounded:
        self.add_impulse(Vec3(0, 5, 0))
        jumps += 1

event Tick(dt: float):
    if input_pressed("W"):
        self.position += self.forward * speed * dt
    if input_pressed("S"):
        self.position += self.forward * speed * -dt
```

Widgets can be scripted the same way, reacting to element events such as `event StartButton.Clicked():`.

Variables take annotations such as `@replicated`, `@server_only`, `@save("File")` and `@expose_on_spawn`. Variables of type bool, int, float, string, Vec3 and Rotator can be exposed, and so can arrays of them.

## Audio

Sounds are `.starsound` assets. Each one has a loading mode, a bus, a list of effects, a volume and a pitch.

The mixer runs on its own audio thread. There is a Master bus and project level buses, with SFX and Music provided by default. Every bus has volume and mute controls.

Effects can be placed on sounds and buses: Reverb, Chorus, Delay, Filter, 3 Band EQ, Compressor and Distortion.

Attenuation settings control how a sound behaves in the world:
- Volume falloff with a Linear, Inverse, Logarithmic or Smooth curve, an inner radius and a falloff end
- Spatialization, with a blend between 2D and 3D and a pan strength
- Occlusion, with the collision layers that block the sound, a reduced volume and an optional effect for occluded sound

### Sequencer
<p align="center"> 
    <img src="Assets/Branding/starseq.png" width="720"/> 
</p>

The Starsequence module adds `.starseq` files for sequenced music. A sequence has instruments, layers, a tempo and meter that can change over time, and markers. Instruments use `.starsound` files as samples or can be created through importing a SoundFont. The sequence editor has a piano roll with full playback, like a small DAW.

Dropping a MIDI file into the content browser converts it into a `.starseq` with all notes, tempo and meter carried over. Which sounds play for which instrument has to be configured manually afterwards.

Markers are Cue, Start, End or Jump To, which allows transitions between pieces and horizontal mixing. Sequences are an audio source type, so they go through the same mixer and buses as sounds. Effects on layers and instruments can be added, removed and adjusted at runtime.

## Packaging

The packaging tab builds a standalone game for Windows, Linux or macOS. A package carries its content in one pak, compressed and checked with a CRC32 per entry. A loose folder format is available for debugging.

Packaged content is always obfuscated. The pak is encrypted with ChaCha12, including its index and the boot config. The key is built into the game executable in scrambled pieces. Assets are decrypted into memory one at a time when they are used and are never written to disk. Scripts are stored in a non plain text form, and symbols are stripped from the executable.

Obfuscation raises the effort needed to extract a game's assets and scripts. It cannot stop a determined person, because the game has to decrypt them to run.

## Modules

Core functionality is separated into loadable modules. Each module extends the engine:

- Stargraph - Visual scripting system
- Starscript - Text scripting language
- BlobShadows - Simple projected blob shadows
- ShadowMap - Real-time shadow mapping
- Starsequence - Sequenced music

Modules can be browsed and toggled from inside the editor. A module is code that gets compiled and run, so the editor asks once per project whether to trust it before building its modules.

## Project Structure

```
src/
  Core/             - Core application framework
  Editor/           - Editor framework and panels
  Modules/          - Loadable engine modules
  Runtime/          - Runtime components
tests/              - Unit tests
```

## Design Principles

- All asset formats are plain text, git-diffable and mergeable, unless there's a hard technical reason otherwise.
- Project-level named registries (Input Mappings, Save Files, Languages) share one pattern: configured once at the project level, referenced by dropdown wherever needed. New systems needing this shape should reuse it.
- Saved data refers to actors and components by stable IDs wherever it can, so renaming something does not break what points at it.
- The core engine knows nothing about specific modules. Modules plug in through registries and hooks.
- raylib is the only third-party dependency of the engine itself. Anything that needs another library becomes an external module.

## Editor Layout

The main editor window consists of tabbed panels:
- Viewport - Scene preview and editing
- Outliner - Every actor in the open map
- Details - The selected actor, its component list and the properties of the selected component
- Place Actors - Quick actors to drag into the level
- Content Browser - Asset management
- Logs - Output console
- Modules - Browse and toggle modules
- Profiler - Frame timings
- Actor, widget and sequence editors - Scripting, components, UI design and music

## Community

For direct help or to show off your StarEngine Games, join the [Digital Arson Community Discord Server](https://discord.com/invite/whKrADRjG4).
Questions, feedback, bug reports and ideas are all welcome.

Pull requests are turned off for now.

## Ownership

Games and other content created with StarEngine are the sole property of their respective creators.
StarEngine is a tool, the output you create with it is not a derivative work of the engine, and you retain full ownership and rights over anything made with it.

## Support

If you find StarEngine useful, consider [supporting me on Ko-fi](https://ko-fi.com/sirdiabo).

## License

StarEngine is released under the [MIT License](LICENSE).

The MIT License applies to StarEngine’s source code. Unless otherwise stated, assets in the repository, including images, logos, branding, and other artwork, are © SirDiabo and are not licensed under the MIT License. Third party assets and components remain subject to their own licenses.

See [THIRD_PARTY_LICENSES](THIRD_PARTY_LICENSES) for licenses of included third-party components (raylib).
