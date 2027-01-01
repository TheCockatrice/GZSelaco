# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

GZSelaco is the engine for the game Selaco: a fork of GZDoom (4.13pre, C++17, GPL v3). `README.md` is the landing page for the Mac port (status table, tested versions: update them when they change); `README.osx.md` is the detailed Mac guide. Engine changes specific to this fork are usually marked with an `@Cockatrice` comment; unmarked code is mostly stock GZDoom. Fork identity (game name, savegame signature, save/net/demo version numbers and when to bump them) is in `src/version.h`.

## Build

ZMusic is a required external dependency (`find_package(ZMusic)`); only MSVC falls back to the prebuilt copy in `bin/windows/zmusic`. CI (`.github/workflows/continuous_integration.yml`) downloads a prebuilt ZMusic into `build/zmusic`, then runs:

```sh
# Dependencies: macOS `brew install libvpx webp`; Linux `libsdl2-dev libvpx-dev libwebp-dev` + GTK
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo -DCMAKE_PREFIX_PATH=`pwd`/build/zmusic -DPK3_QUIET_ZIPDIR=ON .
cmake --build build --config RelWithDebInfo --parallel 3
```

- macOS (Apple Silicon): `./build_osx.sh` builds `build/Selaco.app` with the SDL backend; see `README.osx.md`. It installs the Homebrew packages from `Brewfile.osx` and builds ZMusic from a pinned commit in `build/zmusic-src`. After the first run `cmake --build build` is enough. People build the app themselves, no binaries are distributed.
- Without `CMAKE_BUILD_TYPE` the build is Debug.
- `auto-setup-linux.sh`, `auto-setup-windows.cmd` and `auto-setup-windows-arm.cmd` clone vcpkg and ZMusic into `build/` and build everything from scratch.
- The CMake target is `zdoom`, but the output executable is named `Selaco` (`ZDOOM_EXE_NAME`). Scripts and the CI packaging step still refer to `gzdoom`.
- Pk3 targets use underscores: `cmake --build build --target gzdoom_pk3` rebuilds only the engine's script/shader/data archive.
- Useful options: `HAVE_VULKAN`, `HAVE_GLES2`, `ZDOOM_ENABLE_SWR`, `DYN_OPENAL`, `OSX_COCOA_BACKEND` (macOS; otherwise SDL).
- New `.cpp` files must be added by hand to `src/CMakeLists.txt`: to `PCH_SOURCES` if they use the precompiled header (`g_pch.h`), otherwise to the non-PCH list. Files in `NOT_COMPILED_SOURCE_FILES` are listed for IDEs only and are not compiled on their own (some are `#include`d by other sources).

There is no test suite or linter for the engine. Running the executable needs Selaco game data (`selaco.wad` or `selaco.ipk3`, see `wadsrc/static/iwadinfo.txt`). `-norun` initializes everything, including script compilation, and exits with code 1337 (57 in a POSIX shell) before the game loop.

`LoadLightmap: subsector count for level doesn't match` is normal when the engine has a few more subsectors than the WAD: `FixHoles()` appends them after the nodes are loaded, so lightmap indices stay valid.

## Architecture

### Engine and data are built together

`wadsrc/static` is packed into `gzdoom.pk3`, which the engine cannot start without. It holds the engine's ZScript (`zscript.txt` lists the includes), GLSL shaders, menus and definitions, so many changes span both C++ and `wadsrc`. `wadsrc_lights` and `wadsrc_bm` build `lights.pk3` and `brightmaps.pk3`. `wadsrc_extra` and `wadsrc_widepix` are disabled in the root `CMakeLists.txt`.

### Source layers

- `src/common`: game-independent engine code (filesystem, console/CVARs, textures, render backends, script VM, platform code).
- The rest of `src`: Doom-specific code. `d_main.cpp` is startup and the main loop, `g_game.cpp` game state and saves, `playsim/` the simulation, `maploader/` level loading.
- `src/rendering/hwrenderer` turns the level into draw lists. It is backend-neutral and draws through the `FRenderState` and `DFrameBuffer` abstractions in `src/common/rendering`. `src/rendering/swrenderer` is the separate software renderer.

### Render backends

`gl/`, `gles/` and `vulkan/` under `src/common/rendering` each implement `DFrameBuffer` (`v_video.h`), reached through the global `screen`. A new virtual there usually needs matching OpenGL and Vulkan implementations. GL/Vulkan shaders are in `wadsrc/static/shaders`; GLES has its own copies in `wadsrc/static/shaders_gles`.

### Background loading (fork-specific)

Textures, models and sounds can load on worker threads. The base classes are `ResourceLoader` and `ResourceLoader2` in `src/common/utility/TSQueue.h`; the loaders are `GlTexLoadThread`/`GLModelLoadThread` (`gl_framebuffer.h`), `VkTexLoadThread`/`VkModelLoadThread` (`vk_renderdevice.h`) and `AudioLoadThread` (`s_loader.h`).

- Requests enter through `BackgroundCacheMaterial()` / `BackgroundLoadModel()`. Workers put results in output queues, and the main thread links them to textures in `UpdateBackgroundCache()`, which limits the work done per call unless flushing.
- A material may therefore not be ready on the frame it is first requested. `FlushBackground()` blocks until all loads finish; level setup calls it before precaching.
- GLES does not override this, so it loads synchronously. `gl_texture_thread` turns the system off and `gl_texture_thread_upload` controls uploading from the workers; despite the prefix, both also apply to Vulkan.
- `r_thread.cpp` is unrelated: it is the software renderer's drawer threads.

### Pipeline precaching (Vulkan, fork-specific)

Pipelines are created on first use in `VkRenderPassSetup::GetPipeline()`, which can block a frame for hundreds of milliseconds on macOS. `vk_pipelinelist.cpp` records each one as a line of text and creates all known ones on several threads in `PrecachePipelines()`, called from level setup.

- Known pipelines are `wadsrc/static/vkpipelines.txt` plus `pipelinelist.txt` in the user's cache directory. To extend the former, play with an empty cache directory and merge the new lines.
- A line describes the vertex format and user shader by content, because their indices depend on load order. When a field of `VkPipelineKey` or `VkRenderPassKey` changes, update `DescribePipeline()` and `ParsePipeline()` and raise the version in `PipelineListHeader`.
- Post-processing pipelines (`VkPPRenderPassSetup`) are not covered.

### Saving (fork-specific)

`G_DoSaveGame()` serializes the game state and renders the picture at once, then compresses both on another thread (`FPendingSave`). The main thread writes the file when that is done, normally a few tics later, from `G_Ticker()`. Code that reads, lists or deletes savegames must call `G_FinishPendingSave()` first.

### Scripting

ZScript is parsed by a Lemon grammar (`src/common/scripting/frontend/zcc-parse.lemon`), compiled through `backend/codegen.cpp` to VM bytecode, and then interpreted: the asmjit JIT supports only x86_64, so Apple Silicon always uses the interpreter. DECORATE (`src/scripting/decorate`) shares the same backend.

Exposing native code to scripts takes two matching halves: a `DEFINE_ACTION_FUNCTION*` or `DEFINE_FIELD*` macro in C++ (mostly `src/scripting/vmthunks*.cpp` and `src/common/scripting/interface/vmnatives.cpp`) and a `native` declaration in `wadsrc/static/zscript`.

Event handlers (`src/events.cpp`, `wadsrc/static/zscript/events.zs`) carry fork additions that let scripts veto saves, run code before a save, add savegame comments and handle fatal errors.

### Stats and achievements

`StatDatabase` (`src/common/thirdparty/statdb.cpp`) talks to an external process over a local pipe (`selacostats` on Windows, a Unix socket on Linux and macOS) from its own thread, and is exposed to ZScript. Setting stats is refused while `sv_cheats` is on.

### Generated files

`src/gitinfo.h` (git revision), the Lemon parsers and the re2c scanner (`sc_man_scanner.re`) are generated at build time by programs in `tools/`. Edit the `.lemon`, `.y` and `.re` sources, not the output.
