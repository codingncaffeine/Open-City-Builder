# Open City Builder

![Open City Builder](art/banner.jpg)

A decompilation of a classic 2003 city-building game, rebuilt in C++ so it runs natively on Linux at any resolution
and is easy to mod. Windows and Mac builds will be available once the project reaches its pre-release.

## Status

The whole retail game runs natively on Linux. Everything a player reaches in the PC release has been ported from that
release's own code, and its behavior is checked against it: the intro, the region screen with new regions and
imported cities, and every city in it. The game loads the PC release's saved cities and regions, plays them and
saves them back, and the PC release opens the saves Open City Builder writes.

In the city, that covers:

- growth and decline with abandonment, farms and their fields, lots that merge and split, and ground leveled for new
  buildings
- traffic with cars, buses, trains, subways, ferries and boats, highways, bridges, tunnels, one-way roads and
  construction crews
- power, water with its pipes, landfills, airports, seaports and neighbor deals
- the budget and taxes, ordinances, advisors and their advice, the news ticker, data views, graphs and query dialogs
- fires, crime, riots, toxic spills, every disaster, and the emergency services dispatched to them
- personal sims who move in, commute and give their opinions, and driving any vehicle with its missions
- the game's own sound engine with the radio, city ambience, placed effects and the audio options
- the tutorials, cheats, snapshots and their album, and the loading screen

The display runs at any window size and interface scale, windowed, borderless fullscreen or fullscreen.

## Mods

The Mods section of the options turns on changes the retail game never had. Out of the box the game plays as retail.

- Built-in mods, among them 512x512 cities (with combining and splitting large region tiles), auto save, and growth,
  demand and workforce rules in the spirit of the Colossus Addon Mod.
- The Network Addon Mod (version 50) installs from its own installer and plays as on Windows: what its NAM.dll adds is
  written natively.
- A player's own Colossus Addon Mod install works: SC4SIM.dll and the other DLLs it needs are written natively.
- Plug-in folders load as in the PC release, including loose advisor scripts.

## Not done yet

- Releases: there is no release yet. Linux packages come first, then the Windows and Mac builds.
- Replacing or adding buildings, props and textures from a model, a picture and a short text file.
- A web build.

## You need your own copy

Open City Builder contains no game data, art, sound, text or executable code from the original. To play it you need
your own legally purchased copy of the game (the PC release, version 1.1.641, the current digital edition). The build
reads that copy's data folder and never changes it. Nothing from that copy may ever be added to this repository.

## Building and running (Linux)

Needs clang with libc++, SDL3, libepoxy, FreeType, libpng, libjpeg-turbo and libmpg123. FFmpeg is optional (the intro
movies play when it is installed).

```bash
native/scripts/build_linux_game.sh          # incremental; installs bin/open-city-builder
bin/open-city-builder /path/to/game/folder   # the install folder: its .dat files, Fonts/, Regions/ ...
```

## Documentation

Architecture, graphics settings, the keyboard map, modding, testing, the roadmap and what has been checked against the
PC release are in the [wiki](https://github.com/codingncaffeine/Open-City-Builder/wiki).

## Layout

- `native/`: the playable native build, a decompilation of the PC release. See [native/README.md](native/README.md).
  The project got off the ground with the help of [DeSCAi4](https://github.com/CadenKalez/DeSCAi4) by CadenKalez and
  contributors (GPLv3).
- `src/`, `hook/`, `tools/`: the first route, a byte-exact rewrite of the PC release, since retired; the compare and
  inventory tools are still used, along with the seam and naming tools in `tools/`.
- `third_party/`: the open-source libraries the original was built with (STLport 4.6, Lua 5.0.2), each under its own
  license.

## License

GNU General Public License v3.0 (see `LICENSE`), as `native/` is GPLv3.
