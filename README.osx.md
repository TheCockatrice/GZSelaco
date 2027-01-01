# Selaco engine for Apple Silicon Macs

An unofficial native macOS build of GZSelaco, based on the port by CrowEater. It is not affiliated with or supported by the developers of Selaco, and it needs the data of a purchased copy of the game.

It runs natively on Apple Silicon and renders with Vulkan through MoltenVK. There is no ready-made download: you build the app on your own Mac with one script. Tested on macOS 15 with an Apple M4 Pro. Intel Macs are not supported by the script.

## 1. Build the engine

You need Apple's command line tools and [Homebrew](https://brew.sh):

    xcode-select --install

Clone this repository, open a terminal in its folder and run:

    ./build_osx.sh

The script installs the missing Homebrew packages from `Brewfile.osx`, builds [ZMusic](https://github.com/ZDoom/ZMusic) from a fixed version of its source, then builds the engine. The result is `build/Selaco.app`. After updating the source, run the script again.

The build cannot run in a Docker container: containers on a Mac run Linux, while the app needs Apple's compiler and SDK.

## 2. Download the game from Steam

Steam does not install Selaco on a Mac, but Valve's `steamcmd` can download the Windows files of a game you own:

    brew install --cask steamcmd
    steamcmd +@sSteamCmdForcePlatformType windows +force_install_dir "$HOME/Games/Selaco" \
      +login YOUR_LOGIN +app_update 1592280 -beta public validate +quit

Replace `YOUR_LOGIN` with your Steam login. `steamcmd` asks for the password and the Steam Guard code itself, so do not put them in the command. Run the same command again to update the game.

Then link the game file to where the engine looks for it:

    mkdir -p "$HOME/Library/Application Support/Selaco-EA"
    ln -sf "$HOME/Games/Selaco/Selaco.ipk3" "$HOME/Library/Application Support/Selaco-EA/"

## 3. Play

    open build/Selaco.app

You can also move `Selaco.app` to the Applications folder. Saves are in `~/Documents/Selaco-EA/Savegames`, settings in `~/Library/Preferences/selaco-ea.ini`.

The version of the game has to match the engine source. This source (upstream, November 2026) was tested with the default Steam version (build 27475575, December 2026) and the older branch `v201_patched_chapter2` (v0.201a). Both ship the same `SELACO.exe` and `gzdoom.pk3`. Other versions may not work.

## Stutter when something appears for the first time

Metal needs up to half a second to compile a pipeline (a shader combined with its render state), and the engine used to do that on the frame that first needed it. Now it creates all known pipelines while a level loads. The very first load therefore takes a few seconds longer; after that macOS has them cached.

The initial list is `wadsrc/static/vkpipelines.txt`. Pipelines that are missing from it still cause one pause, and are then remembered in `~/Library/Application Support/zdoom/cache/pipelinelist.txt`. Set `vk_precache_pipelines` to `false` to turn this off.

## OpenGL

Use Vulkan, which is the default. Selaco has BC7 compressed textures, and the macOS OpenGL driver does not support them on every Mac: the menu background is black then. `Contents/Scripts/build_dxt_wad.py` inside the app converts the textures to a supported format and adds the result to the configuration. It needs ImageMagick and the Python packages from `requirements.txt` next to it. This path is not maintained.

## Script JIT

The JIT compiler for ZScript only supports x86_64, so scripts are interpreted on Apple Silicon.

## Packaging

`tools/scripts/package_selaco_osx.py` runs at the end of the build. It copies the libraries into the app, rewrites their paths and signs them ad hoc. That is enough for the Mac that built it, but not for giving the app to others: it is not notarized, and the Homebrew libraries need the same macOS version or a newer one.
