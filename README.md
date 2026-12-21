# Fishtank

A fixed, hand-laid sea to swim through as a fish, built in Unreal Engine 5.

The first section is a cove shaped like Matheson Bay at Leigh, made into a warm-water bay: sand shallows behind a sheltered outer reef, rocky points with weed at each side, a gentle slope out to about 30 metres with an old wooden scow and a pinnacle, then a drop-off to about 50 metres where the sharks are. Every creature and colour scheme is our own design.

## Swim in it (Windows, on a PC with Unreal installed)

1. Close the Unreal editor if it's open.
2. Double-click `game\build.cmd`. It fetches the latest version, compiles the game, then makes the materials and the sea's meshes (a few minutes the first time).
3. Answer **Y** to "Swim in the cove now".

Controls: mouse to look, **W A S D** to swim, **Space** up, **C** or **Ctrl** down, **Shift** to sprint, **Esc** to quit.

On a phone: put a finger down anywhere and drag. Left or right turns, up or down climbs or dives, and the further you drag the faster you swim; let go to glide to a stop. The camera follows behind by itself. Tap the map, View, help or boat boxes as before. `bTouchSticks=True` in `Config/DefaultGame.ini` (or `-FTSticks`) brings back the two thumb sticks.

If something fails, the window opens the log; copy all of it and send it to Claude.

## Play without Unreal

Each release on GitHub has `Fishtank-windows-<version>.zip`, which Maijel's Fishtank project offers as Download for Windows. Unzip it anywhere and double-click `Fishtank\Fishtank.exe`. It needs a graphics card that runs DirectX 12.

## Make a standalone game

Double-click `game\package.cmd`. The game lands in `game\Packaged\Windows\Fishtank.exe`. If Inno Setup is installed, it also makes `game\Packaged\Fishtank-Setup-<version>.exe`.

Releases go out by themselves: Ernest builds every pushed change ("Built on Ernest"), and a merge into main publishes that build as the release for its version ("Release from Ernest"). See `docs/ERNEST_RUNNER.md`. By hand: `game\Tools\build-unattended.ps1`, then `game\Tools\package-unattended.ps1` and `game\Tools\package-android.ps1`.

## Change the sea

Everything in the sea comes from one file: `game\Content\Layout\sea.json` (metres; x across the bay, y out to sea, z up from the surface). It lists the shape of the floor, the reef ridges, rocks, arches, the swim-through, the wreck, weed, coral, urchins, crayfish and crabs, and every species with its look, speed and where its group lives. After editing it, run `game\Tools\build-assets.cmd` (or `build.cmd`) to remake the meshes.

Which fish you are is set in `game\Config\DefaultGame.ini` (`Species=`).

## Check how it looks without playing

`game\Tools\shot.ps1 -Out shots\reef.png -At "0,20,-8" -Yaw 90 -Pitch -10` saves one screenshot from that spot and closes.

## Layout of the code

- `game/Source/Fishtank`: the game. `SeaLayout` reads sea.json; `SeaMesh` makes every shape (rocks, arches, tunnels, kelp, coral, fish, rays, the wreck) from code; `SeaWorld` places the sea; `SeaLife` runs the fish schools; `FishPawn` is you; `FishtankGameMode` sets up the water, light and fog.
- `game/Source/FishtankEditor`: the `FishtankAssets` commandlet that saves the materials and meshes (Nanite, with collision) under `/Game/Fishtank/Generated`. Those files are made on each PC and aren't kept in git.

See `docs/PLAN.md` for what's planned next.
