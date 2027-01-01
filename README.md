<div align="center">

# GZSelaco for Mac

**The engine of [Selaco](https://store.steampowered.com/app/1592280/Selaco/), running natively on Apple Silicon**

[![Platform: macOS on Apple Silicon](https://img.shields.io/badge/macOS-Apple%20Silicon-000000?style=for-the-badge&logo=apple&logoColor=white)](README.osx.md)
[![Renderer: Vulkan](https://img.shields.io/badge/Vulkan-MoltenVK-A41E22?style=for-the-badge&logo=vulkan&logoColor=white)](https://github.com/KhronosGroup/MoltenVK)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)](CMakeLists.txt)
[![License: GPL v3](https://img.shields.io/badge/License-GPLv3-3DA639?style=for-the-badge)](LICENSE)

[![Tested with Selaco v0.202](https://img.shields.io/badge/tested_with-Selaco_v0.202-8A7CFF)](README.osx.md#3-play)
[![Last commit](https://img.shields.io/github/last-commit/AHaPXu4/GZSelaco)](https://github.com/AHaPXu4/GZSelaco/commits)

[Quick start](#-quick-start) ·
[What's different](#-whats-different-here) ·
[Status](#-project-status) ·
[Other platforms](#-other-platforms) ·
[Development](#-development) ·
[FAQ](#-faq)

<img src="docs/images/selaco-macos.jpg" alt="Selaco running on an Apple M4 Pro: the Pathfinder Memorial level" width="800">

</div>

Selaco is a first-person shooter built on [GZDoom](https://github.com/ZDoom/gzdoom). Its developers publish the source of their engine, [GZSelaco](https://github.com/TheCockatrice/GZSelaco), but the game is only released for Windows and Linux. This project makes the current version of the game playable on a Mac, without Wine or a virtual machine.

> [!IMPORTANT]
> This repository contains the engine only. You need your own copy of [Selaco on Steam](https://store.steampowered.com/app/1592280/Selaco/). The project is unofficial and is not supported by the developers of Selaco, so please do not send them bug reports about the Mac build.

## 🚀 Quick start

You need a Mac with Apple Silicon, [Homebrew](https://brew.sh) and Apple's command line tools (`xcode-select --install`).

**1. Build the engine.**

```sh
git clone https://github.com/AHaPXu4/GZSelaco.git
cd GZSelaco
./build_osx.sh
```

The script installs the missing Homebrew packages and builds everything. It takes about a minute on an M4 Pro, plus the downloads.

**2. Download the game** with Valve's `steamcmd`. Replace `YOUR_LOGIN` with your Steam login; the password is asked for separately.

```sh
brew install --cask steamcmd
steamcmd +@sSteamCmdForcePlatformType windows +force_install_dir "$HOME/Games/Selaco" \
  +login YOUR_LOGIN +app_update 1592280 -beta public validate +quit

mkdir -p "$HOME/Library/Application Support/Selaco-EA"
ln -sf "$HOME/Games/Selaco/Selaco.ipk3" "$HOME/Library/Application Support/Selaco-EA/"
```

**3. Play.**

```sh
open build/Selaco.app
```

📖 Details, file locations and known limits are in the [Mac guide](README.osx.md).

## ✨ What's different here

Compared with the original GZSelaco:

| | Change | Result |
|---|---|---|
| 🍎 | Native arm64 app with one build script | No Wine, no Rosetta, no manual setup |
| ⚡ | Vulkan pipelines are created while a level loads | The pauses of up to half a second when something first appears on screen are gone for all known pipelines |
| 💾 | Savegames are compressed in the background | The pause on an autosave went from about 140 ms to about 50 ms |

Timings were measured on an Apple M4 Pro.

## 📋 Project status

Last checked in January 2027 with Selaco v0.202 (Steam build 27475575), on macOS 15 and an Apple M4 Pro.

| | Status |
|---|---|
| Starting, playing, saving and loading | ✅ Works |
| All 53 levels | ✅ Load without crashing (not played through) |
| Vulkan renderer | ✅ Default and recommended |
| OpenGL renderer | ⚠️ Missing textures on some Macs, [workaround](README.osx.md#opengl) |
| Large fights | ⚠️ Some frames take 20–28 ms |
| Gamepads, Steam achievements | ❔ Not tested |
| Other Apple chips and macOS versions | ❔ Not tested, reports are welcome |
| Intel Macs | ❌ Not supported by the build script |

## 🖥 Other platforms

On Windows and Linux, play the official Steam version. To build the engine yourself, use the setup scripts that come from GZDoom. They download vcpkg and ZMusic into `build/` and compile everything:

| Platform | Script |
|---|---|
| Windows x64 | `auto-setup-windows.cmd` |
| Windows ARM | `auto-setup-windows-arm.cmd` |
| Linux | `./auto-setup-linux.sh` |

These scripts have not been tested with the changes made here. Put `Selaco.ipk3` next to the built executable.

## 🛠 Development

After the first `./build_osx.sh`, incremental builds are quick:

```sh
cmake --build build                       # everything
cmake --build build --target gzdoom_pk3   # only scripts, shaders and engine data
```

Useful ways to start the game while working on it:

```sh
GAME=build/Selaco.app/Contents/MacOS/Selaco

$GAME +map SE_01b     # start on a level
$GAME -file mod.pk3   # load a mod
$GAME -norun          # initialize, compile all scripts and exit
```

There are no automated tests. `-norun` is a quick check that the engine starts and the scripts compile; it exits with code 57 on success.

<details>
<summary><b>Where things are</b></summary>

| Path | Contents |
|---|---|
| `src/common` | Game-independent engine code: rendering backends, script VM, filesystem, platform code |
| `src/playsim` | Game simulation |
| `src/maploader` | Level loading |
| `src/rendering` | Turns a level into draw lists |
| `src/common/rendering/vulkan` | Vulkan backend, including pipeline precaching (`vk_pipelinelist.cpp`) |
| `wadsrc/static` | Engine data packed into `gzdoom.pk3`: [ZScript](https://zdoom.org/wiki/ZScript), shaders, menus |
| `tools/scripts` | Packaging of the Mac app |
| `build_osx.sh`, `Brewfile.osx` | Mac build and its dependencies |

Changes made by the developers of Selaco are usually marked with `@Cockatrice`.

</details>

### Contributing

Reports from other Macs help the most. [Open an issue](https://github.com/AHaPXu4/GZSelaco/issues) and include the chip, the macOS version, the game version shown in the main menu and the steps to reproduce the problem. For code, keep pull requests small, and remember that the source is shared with Windows and Linux.

## ❓ FAQ

<details>
<summary><b>Is there a ready-made download?</b></summary>

No. Everyone builds the app on their own Mac with one script.
</details>

<details>
<summary><b>Can I build it in Docker?</b></summary>

No. Containers on a Mac run Linux, while the app needs Apple's compiler and SDK.
</details>

<details>
<summary><b>The engine cannot find <code>Selaco.ipk3</code></b></summary>

Check that the link from step 2 points to an existing file:

```sh
ls -lL "$HOME/Library/Application Support/Selaco-EA/Selaco.ipk3"
```
</details>

<details>
<summary><b>The first level takes long to load</b></summary>

That is expected once: the engine prepares all known Vulkan pipelines, and macOS caches them afterwards.
</details>

<details>
<summary><b>Will an update of the game break it?</b></summary>

It can. The game data has to match the engine source, so a new version may need newer source from the developers. The tested versions are listed in the [Mac guide](README.osx.md#3-play).
</details>

## 🙏 Credits

- [Altered Orbit Studios](https://store.steampowered.com/app/1592280/Selaco/) for Selaco, and [@TheCockatrice](https://github.com/TheCockatrice/GZSelaco) for GZSelaco
- [CrowEater](https://github.com/CrowEater/GZSelaco) for the Mac port this work is based on
- The [ZDoom and GZDoom teams](https://github.com/ZDoom/gzdoom) and contributors for the engine and [ZMusic](https://github.com/ZDoom/ZMusic)
- [MoltenVK](https://github.com/KhronosGroup/MoltenVK) for Vulkan on macOS
- id Software and Raven Software for the original Doom source

## 📄 License

The engine is licensed under the [GNU GPL v3](LICENSE). Licenses of individual components are in [`docs/licenses`](docs/licenses).

Copyright (c) 1998-2023 ZDoom + GZDoom teams, and contributors<br>
Doom Source (c) 1997 id Software, Raven Software, and contributors

Selaco, its game data and the screenshot above belong to their owners and are not covered by this license.
