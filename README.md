# Half-Life Chosen

**Half-Life with online lobbies through your own server, a live game dashboard, and later bots and
an Android version with touch controls**: the idea of NotBlood Chosen and Duke Chosen, for Half-Life.

Half-Life isn't a Build engine game, so this doesn't build on EDuke32 or NBlood. It builds on:

- **[Xash3D FWGS](https://github.com/FWGS/xash3d-fwgs)** (`engine/`): an open source engine that runs
  Half-Life and its mods on Windows, Linux, macOS, Android and more. It already has touch controls,
  gamepads, an Android app and a dedicated server.
- **[hlsdk-portable](https://github.com/FWGS/hlsdk-portable)** (`game/`): Valve's Half-Life SDK (the
  game code of Half-Life deathmatch and single player), made portable by the same team.

You need your own Half-Life (Steam): its `valve` folder has all the game data.

> **Status: work in progress, not published.** The lobby code is done and tested, but the full game
> hasn't been built and played yet. The builds (`.github/workflows/build.yml`) run only when started by hand, and haven't been run yet.

## What's done

| | |
| --- | --- |
| Engine and game code imported at fixed versions; third-party libraries as submodules | done |
| Game libraries (`hl`, `client`) build on Linux with CMake | done, checked |
| **Online lobbies** through the relay server of NotBlood Chosen (no port forwarding), private lobbies, lobby chat, stats for the dashboard | done, tested with a local relay (see below) |
| Android: its own app ids (`com.adrianpol.halflifechosen`), the engine APK builds this `game/` | done, not built yet |
| Linux build script, CI workflow draft | written, not run |

## Online play

Half-Life's own multiplayer stays as it is; only its UDP packets travel through the relay
(`game/cl_dll/chosen/netrelay.cpp`, the same code as NotBlood Chosen's and Duke Chosen's). The host's
server gets remote players on its port, and a joining player connects to a local tunnel port.
Players can join a game that's already running, as Half-Life allows.

In the console (`~`):

```
online_server blood.pi-mole.com          the relay (any NotBlood Chosen server/; a public one needs no key)
online_key KEY                           its key, for a private server
online_password secret                   a private lobby (host and players set the same)
online_host "Friday frags" crossfire 8   opens a lobby and starts the map for up to 8 players
online_join "Friday frags"               joins it
online_list                              the open lobbies
online_say hi                            chat to everybody in the lobby
online_leave, online_status
```

Lobbies only match players with the same game folder (`valve`, or a mod's) and the same Half-Life
Chosen version. The host sends the dashboard names, frags, deaths, ping and positions; the
dashboard doesn't draw Half-Life maps yet.

**Test:** `game/cl_dll/chosen/test/run_test.sh` builds the real `online.cpp` and `netrelay.cpp`
against stand-in engine headers, runs a relay, a host and a player, and sends a datagram both ways
through the tunnel. It passes: list, host (`maxplayers 8; deathmatch 1; map crossfire`), join
(`connect 127.0.0.1:<port>`) and the round trip.

## Building

- **Linux:** `scripts/build-linux.sh` fetches the submodules and builds the engine (waf) and the
  game libraries (CMake) into `build/out`. Copy your `valve` folder there and run `build/out/xash3d`.
- **Game libraries only:** `cmake -S game -B build/game -D64BIT=ON && cmake --build build/game`
  (needs `game/freevgui`: `git submodule update --init game/freevgui`).
- **Android:** `cd engine/android && ./gradlew assembleContinuous`. This makes one APK with the
  engine, the menus and `game/`. Put Half-Life's `valve` folder into `xash` in the main storage.

## Next

1. **First full build and a real game.** Build the engine and play: host on one machine and join
   from another through the relay. Then check the dashboard on a relay started with `SITE=halflife`
   (that site name still has to be added to `relay.py`, like `SITE=duke`).
2. **Lobbies in the menus.** The menus are `engine/3rdparty/mainui` (FWGS' mainui_cpp, a submodule).
   An ONLINE page (server, host, join, list, password, chat) means making it our own copy instead
   of a submodule.
3. **Public server and website.** For example halflife.pi-mole.com: one more relay container on the
   Pi, like duke.pi-mole.com. Then `CHOSEN_PUBLIC_SERVER` in `online.cpp`.
4. **Bots** in the server library (`game/dlls`). Half-Life has none of its own; the bots of NotBlood
   Chosen show the behaviour to aim for: navigation from the map, weapon choice, aim with human
   errors, personalities.
5. **Android** release build, signing, and touch layout tuning. Xash3D already has touch controls.
6. Windows build in CI, release packaging, version in one place (`CHOSEN_VERSION`).

## Before publishing

- **Name:** "Half-Life" is Valve's trademark. Xash3D and hlsdk-portable avoid it in their own names.
  A public project may be better off with another name.
- **Licenses:** the engine is GPL 3; the game code is under Valve's Half-Life SDK license (free,
  non-commercial; its `LICENSE` has to stay with it). `netrelay.cpp` and `online.cpp` are linked into
  the SDK-licensed client library, so they need a license that fits next to the SDK license. They
  are your own code (from NotBlood Chosen), so a permissive license like MIT for these files would
  work. That is your call.
- **Game data:** never include anything from `valve`. Players bring their own Half-Life.

## Credits

Xash3D FWGS by Uncle Mike and the FWGS team (a1batross, mittorn and many others); hlsdk-portable by
FWGS; the Half-Life SDK and Half-Life by Valve. The online lobbies come from NotBlood Chosen.
