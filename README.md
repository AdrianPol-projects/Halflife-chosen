# Half-Life Chosen

**Half-Life with online lobbies through a server of its own (no port forwarding), bots, a live game
dashboard and an Android version with touch controls**: the idea of NotBlood Chosen and Duke Chosen,
for Half-Life.

Half-Life isn't a Build engine game, so this doesn't build on EDuke32 or NBlood. It builds on:

- **[Xash3D FWGS](https://github.com/FWGS/xash3d-fwgs)** (`engine/`): an open source engine that runs
  Half-Life and its mods on Windows, Linux, macOS, Android and more. It already has touch controls,
  gamepads, an Android app and a dedicated server.
- **[hlsdk-portable](https://github.com/FWGS/hlsdk-portable)** (`game/`): Valve's Half-Life SDK (the
  game code of Half-Life deathmatch and single player), made portable by the same team.

You need your own Half-Life (Steam): its `valve` folder has all the game data.

> **Status: test builds.** Windows, Linux and Android build on every push
> (`.github/workflows/build.yml`); tagged versions are on the
> [Releases](https://github.com/AdrianPol-projects/Halflife-chosen/releases) page. The lobbies are
> tested against a relay with a stand-in engine, the bots and the ONLINE page only compiled: none of
> it has been played with real Half-Life files yet. Reports welcome.

## Playing

- **Windows / Linux:** unpack the zip / tarball from Releases, copy the `valve` folder of your
  Half-Life (Steam: `steamapps/common/Half-Life/valve`) next to `xash3d`, keep the `valve` folder's
  `cl_dlls` and `dlls` from the download (they have the lobbies and bots), and start `xash3d`. Linux
  needs SDL2 installed (`sudo apt install libsdl2-2.0-0` or your distribution's package).
- **Android:** install the APK and put the `valve` folder into `xash` in the main storage.

**Online:** Multiplayer → **Online**. Host a lobby (name, map, players, bots, password) or pick one
from the list and join it. Games go through the public server **halflife.pi-mole.com**, which also
shows a live view of the games at https://halflife.pi-mole.com.

**Match types and mutators:** *Match* and *Mutator* on the Online page, or the server's console:
`mp_match 1` Gun Game (every kill gives the next weapon: pistol, .357, shotgun, MP5, crossbow, RPG, gauss, egon,
hornets, then the crowbar; a crowbar kill wins the map), `mp_match 2` Last Man Standing (3 lives each, the
last one left wins the round), `mp_match 3` Juggernaut (the first to score becomes it: 300 health, bigger;
whoever kills the juggernaut becomes it; 10 kills as the juggernaut win), `mp_mutator 1` low gravity, `2` vampire (a kill
heals 25, up to 200), `3` one-hit kills. The server runs them, so bots play them too.

**Bots:** the Bots field on the Online page and on Multiplayer → LAN game → Create game, or in the
console: `bot_quota 4` keeps 4 bots in the game (also after a map change), `addbot [skill] [name]`
adds one, `kickbots` removes them, `bot_skill 1-5` sets how good new bots are (default 3).


## Public online lobbies

Anybody can play online, with no account, no key and no port forwarding: the public server
**[halflife.pi-mole.com](https://halflife.pi-mole.com/)** keeps a list of lobbies that everyone sees and can join. Desktop, Android and browser
players play together (everybody needs the same version).

- **Host a lobby:** Multiplayer › **Online** › *Host lobby* (map, players, bots, match, mutator, password and *Join during game* on
  the same page), or the console: `online_host "name" [map] [players] [bots]`. In a web browser: open **https://halflife.pi-mole.com/play/**, pick your game files once
  (they stay in the browser), then host the same way.
- **Join a lobby:** Multiplayer › Online, pick a lobby, *Join lobby* (or `online_list`, `online_join "name"`). Or open **https://halflife.pi-mole.com/**, the live page with every lobby, and click
  **Join in browser** under one: the game starts in the browser and goes straight into that lobby.
- **Lobby settings** (the host):
  - **Password** (optional): makes the lobby private: only players who type the same password get in.
  - **Join during game:** *anybody* can join the running game, *the host lets them in* (each player waits until
    you answer: Multiplayer › Online › *Let in* / *Turn away*, or `online_allow` / `online_deny`), or *locked* (nobody new gets in).
    Console: `online_join_policy open|ask|closed`.
- **Limits:** the server is a small Raspberry Pi, so it runs at most **4 public lobbies of this game at once**
  (and a limited number of players). When they are all taken, a new lobby says the server is busy: try again later.
  Whoever has the server's **key** (`online_key KEY`) can always host and connect, even when the public slots are full.
  On the server's page the small **Key** button at the top takes the key: the page then also lists the priority
  lobbies (hosted with the key), and the browser game started from that page uses the key too.


## In a web browser

Every Half-Life Chosen server (the relay) serves the game at `/play/`: Xash3D FWGS built for WebAssembly
(software renderer), with the engine's libraries and the Half-Life game code as WebAssembly side modules,
started by the Chosen web launcher (`web/`). Pick your `valve` folder once; it stays in the browser, nothing
is uploaded, and saves are kept there too. Online lobbies work in the browser too: the engine's UDP sockets are
the page's in-memory sockets (`engine/engine/platform/emscripten/webnet.cpp`), and the relay tunnel carries them
over the server's WebSocket, so browser and desktop players meet in the same lobbies. Built by
`scripts/build-web.sh`.

## What's done

| | |
| --- | --- |
| Engine and game code imported at fixed versions; third-party libraries as submodules | done |
| Windows x64, Linux x86_64 and Android builds in CI; a `v*` tag makes a release with all three | done |
| **Online lobbies** through the relay server of NotBlood Chosen (no port forwarding), private lobbies, lobby chat, stats for the dashboard | done, tested with a local relay (see below) |
| **Public server** halflife.pi-mole.com (relay `SITE=halflife` on the Pi), the default for `online_server` | done, live |
| **ONLINE page** in the menus (Multiplayer → Online), Bots field in Create game | done, compiled, not played |
| **Bots** (`game/dlls/chosen/bot.cpp`): roam without waypoints, steer around walls, drops and lava, pick up weapons/ammo/health, choose a weapon for the distance, aim with skill-based error and reaction time, strafe, respawn | done, compiled, not played |
| **Match types and mutators** (`game/dlls/chosen/modes.cpp`): gun game, last man standing, juggernaut, low gravity, vampire, one-hit kills; Match and Mutator on the ONLINE page | done, compiled, not played |
| Android: its own app ids (`com.adrianpol.halflifechosen`), the engine APK builds this `game/` | done |

## Online play in the console

Half-Life's own multiplayer stays as it is; only its UDP packets travel through the relay
(`game/cl_dll/chosen/netrelay.cpp`, the same code as NotBlood Chosen's and Duke Chosen's). The host's
server gets remote players on its port, and a joining player connects to a local tunnel port.
Players can join a game that's already running, as Half-Life allows.

```
online_server halflife.pi-mole.com         the relay (empty: the public one; any NotBlood Chosen server/ works)
online_key KEY                             its key, for a private server
online_password secret                     a private lobby (host and players set the same)
online_host "Friday frags" crossfire 8 2   opens a lobby, starts the map for up to 8 players and adds 2 bots
online_join "Friday frags"                 joins it
online_list                                the open lobbies
online_say hi                              chat to everybody in the lobby
online_leave, online_status
```

Lobbies only match players with the same game folder (`valve`, or a mod's) and the same Half-Life
Chosen version. The host sends the dashboard names, frags, deaths, ping and positions; the
dashboard doesn't draw Half-Life maps yet. The ONLINE page runs these commands and reads the
client library's `online_state` and `online_lobbies` cvars.

**Test:** `game/cl_dll/chosen/test/run_test.sh` builds the real `online.cpp` and `netrelay.cpp`
against stand-in engine headers, runs a relay, a host and a player, and sends a datagram both ways
through the tunnel. It passes: list, host, join (`connect 127.0.0.1:<port>`) and the round trip.

## Building

- **Linux:** `scripts/build-linux.sh` fetches the submodules and builds the engine (waf) and the
  game libraries (CMake) into `build/out`. Copy your `valve` folder there and run `build/out/xash3d`.
- **Game libraries only:** `cmake -S game -B build/game -D64BIT=ON && cmake --build build/game`
  (needs `game/freevgui`: `git submodule update --init game/freevgui`).
- **Android:** `cd engine/android && ./gradlew assembleContinuous`. This makes one APK with the
  engine, the menus and `game/`. Put Half-Life's `valve` folder into `xash` in the main storage.
- The menus (`engine/3rdparty/mainui`, FWGS' mainui_cpp) are part of this repository so they can have
  Half-Life Chosen's pages (`menus/Online.cpp`); only its `miniutl` is a submodule.

## Next

1. **Play it:** a real online game between two machines, with bots, and fix what that shows.
2. **Bots:** ladders, lifts and buttons (they don't use them yet), team games, chat.
3. **Android:** signed release build and touch layout tuning (Xash3D already has touch controls).
4. Half-Life maps on the dashboard.

## Licenses

- `engine/`: GPL 3 (Xash3D FWGS); the menus (`engine/3rdparty/mainui`): GPL, see their file headers.
- `game/`: Valve's Half-Life SDK license (free, non-commercial; `game/LICENSE`).
- Half-Life Chosen's own code: MIT, see `game/cl_dll/chosen/LICENSE` (the lobbies in
  `game/cl_dll/chosen/`, the bots in `game/dlls/chosen/`, the ONLINE page `menus/Online.cpp`).
- No game data: players bring their own Half-Life `valve` folder.

Half-Life is a trademark of Valve; this project isn't made or endorsed by Valve.

## Credits

Xash3D FWGS and mainui_cpp by Uncle Mike and the FWGS team (a1batross, mittorn and many others);
hlsdk-portable by FWGS; the Half-Life SDK and Half-Life by Valve. The online lobbies come from
NotBlood Chosen.
