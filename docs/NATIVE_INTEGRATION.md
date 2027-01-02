# Native integration

MPFever needs code inside the game's process for what the game's Lua cannot do. There are two modules, for two kinds of game.

| | `winhttp.dll` | `libmpfever.so`, `libmpfever.dylib` |
|---|---|---|
| Game | the Windows build: on Windows, Proton, Wine, CrossOver | a native Linux or macOS build |
| Format | PE32+ x86-64, no C runtime | ELF x86-64 (ARM64 builds too), Mach-O ARM64 or x86-64 |
| Loaded by | the game's import table: it imports `WINHTTP.dll`, and its own folder comes first. Wine needs `WINEDLLOVERRIDES=winhttp=n,b`, which the launcher sets | the system's loader: `LD_PRELOAD`, `DYLD_INSERT_LIBRARIES`, set by the launcher for the game only |
| Files of the game changed | `winhttp.dll` added to its folder | none |
| Wakes up when | `MPFEVER_DIR` is set (a session), or an invitation started the game | `MPFEVER_DIR` is set **and** the program is the game |
| Engine hooks | yes: detours and import patches at places known per build or found by signatures | one, in ARM64 builds: `lua_load`, for the multiplayer page in the menu (`lua_hook.cpp`); and one constant, Lua's hash seed, found the same way |
| Mathematics | 30 imports of `api-ms-win-crt-math` replaced | the same functions, and `sincos`, by symbol names |
| Tells | `native.log`, `native_state.txt`, `native_fx.txt` in the session folder | `native.log` only, so the mod reports "native module: off" to the host |

## Why the hooks are not ported

`mpfever_native.cpp` patches the machine code of one compiler's build of the engine: places by relative address, byte signatures,
structure offsets, MSVC's layout of `std::` types, Windows' x64 calling convention, thread-local storage through `gs:[..]`. In an
ELF or Mach-O build every one of these is different. Finding them needs that build, and proving them needs the running game. This
port had neither when it was written, so it contains one hook only, which needs no address (next section). The Windows game under Proton keeps all of them, unchanged.

## The multiplayer page in the menu

The main menu runs in a Lua state no mod reaches, so on every system the native module puts it there: it wraps `lua_load`, and the
game's `gui/menu/main_menu.tl` gets one statement in front. `native/unix/lua_hook.cpp` does it in ARM64 builds. It has no address:
`lua_load` is recognised by its own code (`if (!chunkname) chunkname = "?"`, what follows, and who calls it). Unless exactly one
function is like that, nothing is touched. `native.log` and MPFever's own log say what happened (`lua_load: ...`, `main menu: ...`).
`MPFEVER_MENUHOOK=0` turns it off. `native/tests/test_luahook.py` proves it in programs with a real Lua 5.2 (five ways of compiling);
**in the real Mac game (build 40464, macOS 26.3.1) a player saw the entry in the menu and opened the page on 2026-12-31.** The build before did not recognise `lua_load`: the compiler had built `luaZ_init` and `luaH_getint` into it. That form is known since then;
on the code of build 40464, read with `tools/mac/find-lua.pl`, the finder names the right function (`0x104bd4ab0`, ten calls). (The attempt before, `mac-0.9.17-3`, was the Intel package on Apple silicon: macOS ended the
game with exit code 134, "incompatible architecture". MPFever says so itself now and does not start the game. While looking for that
two weaknesses were found and removed: the library had no unwind tables, and the game was given the file inside the application,
which can carry the mark of a download.)

## Steam in a native game

`native/unix/steam.cpp` does what the Windows module's `SteamThread` does, with the Steam library the game itself has loaded and
started (functions found by name; nothing linked, nothing initialised twice): `steam_id.txt`, the presence friends can join from, the
invitations, and `steam_join.txt` when a friend accepts. `native/mpf_steamnet.cpp`, MPFever's connections over Steam, is the same
source as in `winhttp.dll`; `native/unix/win_unix.*` gives it files, threads and sockets.

* Steam draws its overlay only in games it starts itself, and on a Mac MPFever has to start the game. `IsOverlayEnabled` is asked;
  without an overlay the friends who are online are listed on MPFever's page (`steam_friends.txt`), and a click sends the invitation as a
  Steam message (`InviteUserToGame`).
* Steam's structures are those of Windows but for its callbacks, packed to 4 bytes there: checked with the SDK's headers. The names of the
  functions were checked in the arm64 `libsteam_api.dylib` of two SDK versions, one with `SteamFriends_v017`, one with `v018`.
* The game's `SteamAPI_Shutdown` is led through MPFever (its import pointer on macOS, the name on Linux), so that the connections
  close first. Without it, connections over Steam stay off.
* An invitation accepted while the game is closed: Steam starts the game without MPFever, and nothing happens. On Windows the module in
  the game's folder catches that.
* Tested with a stand-in for Steam only (`native/tests/test_steam.py`, `native/steamnet_test.py`). **With the real Steam on a Mac it has
  not run yet**, nor has a session between two Macs.

## What is known of the Mac build

The branch `mac-wine-support` of this repository holds probes that ran in the real game (build 26129055, Apple Silicon, macOS
26.3.1) and their notes, `mac/native/PORTING.md`. Taken from there:

* The Mac game is a plain Mach-O program in Steam's folder, signed ad hoc, **without** Hardened Runtime and entitlements. So
  `DYLD_INSERT_LIBRARIES` works when MPFever starts the game itself, with `SteamAppId` and `SteamGameId` set; the launcher does both.
  Steam's launch options do not work for this on macOS.
* Lua's string hash seed at one place: libmpfever makes it constant, the same `0x4D504656` as the Windows module, so
  that `pairs()` takes tables with string keys in one order on both. `lua_newstate` is found by what it does (`FixLuaSeed` in
  `lua_hook.cpp`), in any ARM64 build; if it is not certain, nothing is changed and `native.log` has the code there.
  `MPFEVER_LUASEED=0` turns it off. Tested with a real Lua 5.2 built in six ways; **not yet in the real game**.
* Places of the simulation thread, of `GameState::Replicate` and of a few more functions are noted there. They are **not** used: holding
  back, ordering and replaying commands needs `CommandList::Add` and the command's layout, which were not found.

* The game has been updated since: build 27439096 (seen on 2026-12-31, macOS 26.3.1) is still a plain arm64 Mach-O, signed ad hoc
  without Hardened Runtime, but the instructions of the hash seed are not at the old address. The addresses above are not valid there.
  `tools/mac/find-places.pl` reads a build's program and writes what is needed to find them again (the code around the engine's
  command list, its callers, the seed); it changes nothing.
* Found with it in build 27439096 (UUID `70a1052008dc3f2ab339c17d98fe7661`), read from the machine code:
  * `CommandList::Add` at `100baee88`: `x0` = the list, `x1` = the entry (0x38 bytes), `x2` = the function called when it is done,
    `x3` = the progress, `x8` = the handle returned. 44 places call it, among them the street, track, stop, module and lane tools and
    the bulldozer, as on Windows.
  * `CommandList::Swap` at `100bb100c`, called once, by `CGame::Sync` (`1000e92e4`). Applying one command is `100bb4f54`.
  * The first word of an entry points to the command. Its kind is the 32 bit word at `+0x958` (Windows: a byte at `+0x9b8`), so the
    command's layout differs from the Windows build and has to be worked out for itself.
  * `10473fe68`, noted here before as a place for the hash seed, is far from Lua's code and almost certainly not it. Nothing uses it.
  * First session of the Mac game (host) with a Windows game, over Steam (2026-12-31): joining, loading and starting worked. All 32
    measures were the same right after loading; from the next check on, after about a second of game time, the towns differed
    (constructions, town buildings, later persons). A resynchronisation took 39 s and the worlds were the same again, for a while.
    Lua's seed was not yet constant on the Mac then: the likely cause, not a proven one. The game's hello now has `ord`, the order
    of three tables, in the host's log, to compare the two games.
  * The next session, with the seed constant (the log: `fixed at program+0x4c00228`): the towns no longer differ in the first second.
    After 10 s one junction's configuration differed, after 31 s one segment (402 / 403), later persons and vehicles; no reload in the
    90 s the log covers. Not proven yet, but fitting: the Windows module changes how a town's new street is bent (`TownField464`), and
    sorts several lists; the Mac game does neither. `tools/mac/find-sim.pl` reads the Mac build for those places, and counts the
    instructions that multiply and add in one step, which round otherwise than a PC's two.
  * Its report: `StreetField::At` is `104288eac`. The found path of its lookup ends in `tbnz w9,#7,104288fa4` at `104288f8c`; made a plain
    `b`, every call computes the answer at the point asked, as with the Windows module. GameTime has its frames (`tickCount`) at `+3c` and its
    steps (`updateCount`) at `+40`, in records of 72 bytes, read inline. About 17,500 instructions multiply and add in one step;
    `tools/count-fma.ps1` counts those of the Windows game: about 20,500, so it is built that way too, and the Mac's are left alone.
    `tools/mac/find-engine.pl` reads which functions take the frames as a seed.
    Changed since (`native/unix/engine_fixes.cpp`, build 40464 only, each word compared first; loaded in the real game on 2026-12-31): the
    street field, the seven seeds, the free ids' order, the persons leaving
    buildings and arriving, the animals in one piece. Not on the Mac: tick epochs
    (`1025918b0`, taken for the place, only names them for Lua). `MPFEVER_NOORDER=1` (on every game) turns the orders and seeds off, `MPFEVER_NOTOWNFIELD=1` the
    field, `MPFEVER_NOANIMALSERIAL=1` the animals.
  - **The game's scripts one after the other** (`script_pool.cpp`, Windows `PatchScriptPool`). The drift files of the first long session
    with a Mac host (2026-12-31) show it: at check 3 the Windows game had run every script in two Lua states that take the steps in
    turn, the Mac game had spread one step over up to five of twelve states, in an order of its own; the trees were planted in other
    steps, and town ratings were stored unrounded by states MPFever's draws had not reached yet. The engine gives the scripts a pool
    of their own with fewer than 8 threads: its two questions for the number of threads (`std::thread::hardware_concurrency`, replaced by
    dyld's interposing) are answered with 2, every other caller gets the processor's number. The place is known by what it does with
    the answer; native.log says "game scripts one after the other" when the game has asked. `MPFEVER_SCRIPTPOOL=0`: off.
    Seen in the real game (2026-12-31): two Lua states, as on Windows.
  - **The random numbers themselves.** Both games have the same generator (`minstd_rand`: x * 48271 modulo 2^31-1), but the Windows
    game makes its draws with Microsoft's library, the Mac game with Apple's: a `float` is `(r/127) * 2^-24`, with every `r` above
    `0x7effffff` drawn again, not `r * 2^-31`; a `double` is two numbers divided by 511; a number of a range is a product's upper bits;
    `std::shuffle` goes the other way through the list. Each was read from the Windows game (`tools/dump-win.ps1`) and the Mac's
    (`find-engine.pl draws`); the functions of the two were matched by the line numbers of their checks.
    `native/unix/engine_draws.cpp` gives the Mac game Microsoft's draws in the simulation: 66 places, the shuffles, and three library
    functions replaced whole; land vehicles are sorted by id before their shuffle, as with the Windows module. All or nothing, build
    40464 only, `MPFEVER_NODRAWS=1` turns it off. Tried outside the game: our draws and the Windows game's own code give the same
    for 10 million draws and 20,000 shuffles; 56 of the places were run inside the Mac game's own code and give the Windows numbers.
    In the real game since 2026-12-31 (82 places); persons who chose a new destination still went their own way, see the next point.
    Left as they are: the making of maps and the interface.
  - Read since (`find-engine.pl rest`), at the same kind of places: the shuffles left (`100782748`, `100a7ff0c`, `100a91e9c`,
    `100a92a5c`; the last three are the Windows game's `d45a40`, `d5d1a0`, `d5e0c0`, the first one's was not read), and three lists the
    Windows module keeps in the ids' order: the places a person may go to (`100a89a4c`, Windows `d546a0`), the vehicles at a stop
    (`100d4db84`, `1099580`), the roads' entries (`EdgeUseManager`, `1039a3868` and `1039a3eb8`; `MPFEVER_NOROADORDER`).
  - **The start values of the random numbers.** The generator is started anew for each draw's purpose, with a number made by
    `hash_combine` over `std::hash` of (which draw, the simulation's step, whose draw). Microsoft's `std::hash` is FNV-1a over the
    number's bytes, Apple's is the number itself: every start value differed, and with it every choice of a destination, a means of
    transport or a parcel, whatever the draws did. Shown by the constants the two compilers left in the code: for the purposes 3, 4,
    7, 9, 10, 13 and 33 they are the same numbers, hashed one way and the other. `engine_draws.cpp` makes them as Windows does at 19
    places (persons, vehicles, destinations, town buildings, the ornaments along streets), and at the four start values of a tree,
    made of its position as two `float`; the trees' 13 draws (15 places) follow. 120 places now. `MPFEVER_NOSEEDS=1` leaves the
    start values alone. The counterparts of `100a782dc` and `100bbf128` in the Windows game were not read: they follow the same
    scheme. Tried outside the game only: **not yet in the game**.
  - **Fresh ids** (Windows: `InstallFreshIds464`). In the session of 2027-01-01 the two worlds were alike in every measure until 21
    buses were bought: they were 58505 and on in the Windows game, 32703, 32754, ... (ids freed before) in the Mac's. AddEntity
    (`1042c80a8`) now passes the queue of freed ids over for a vehicle bought (`103b1a608`), an entity of its own (`100bb5c00`) and a
    line (`100bbae54`) made by a command, and in the other copy of the world (`1042d03d8`) when the id recorded is its count.
    native.log: "fresh id: a vehicle bought gets ...". `MPFEVER_FRESHIDS=0` on every game: off. Seen in the real
    game (2027-01-01): 15 vehicles bought got the same ids in both games, and the vehicles were alike at the checks looked at.
  - **The order of two draws in one call.** Where a call's arguments are draws (`Vec2(rand(), rand())`), C++ leaves their order open:
    the Windows game makes them from the last to the first, the Mac game from the first to the last. Both take the same numbers, each
    for the other thing. All functions with more than one draw were compared with their Windows counterparts
    (`find-engine.pl forest`, `tools/dump-win2.ps1`); the order differs at five places, now as on Windows:
    a tree's cell and its position in it (`1004de558`, `1004df4fc`; Windows `630a00`), the offset of a tree (`1004d1394`, `61e620`),
    turn and size of an object on a town's parcel (`100ae3720`, `dc83d0`), and through which of a building's edges a person leaves,
    and where on it (`100d754d8`, `10c8590`). 121 places now.
  - **Still different** in the session of 2027-01-01 (four resynchronisations in 12 minutes), before that order was known: the trees
    of `reforestation.script.tl` were planted in other steps, which it explains. Persons chose a new destination in only one of the
    games, or another one, almost only in towns with lines. The code of that choice (`100a8cea8`, `d578e0`) is the same in both games;
    that the persons start from another edge may be the cause, which is a guess.
    In the next one (0.9.18.3, 121 places) the trees no longer differed; still eight resynchronisations in 21 minutes, from persons.
  - **Each person's own start value.** Where a person goes and which way they take is drawn with a number of their own, made of their id
    and how often that id was given away. It is computed in line on the Mac, so the search for the draws had passed it over: for the
    destination at `100d7b6e0` (Windows: `10cfa80` calls `dcb150`, the same over Microsoft's hash), for the way at `100a78578`, and from
    the latter, at four places, how the person weighs a walk, the roads and a line (`100a78740`, `100a78814`, `100a78a88`,
    `100a78c38`: 0.5 to 1.5). 127 places now. All 1270 functions read were searched for more; what is left is hash tables, map making and the animals.
    `find-engine.pl seeds` lists such places in the whole game. Played on 2027-01-01 (0.9.18.4): still a resynchronisation about every
    2:50 minutes, from persons, and town buildings with other ids. That list (1146 places) shows what was missed: the same weights are
    made again where the travel times to the places are compared, in functions called through tables only (`100a8b2f4`, `100a8c850`, and
    `100a79608`, `100a8c000`, which add an id and the 16 bits behind it). With a building made by a command or a script (`100bb5674`,
    `10390ac8c`) and the animals: 134 places. The rest of the list is hash tables, map making, founding a town (`100ab63c0`) and
    `100638f14`, whose use is not known. The Windows counterparts of the weights were read since (`tools/dump-win3.ps1`): `d3a550` (the four
    in `100a782dc`), `d563c0`, `d57090` and `d3c700`, which hashes the id's four bytes and then the index's two: as made here.
  - **The animals' numbers.** Where the game takes `std::default_random_engine`, Windows has `mt19937` and the Mac `minstd_rand`.
    AnimalMoveSystem (`100ca1784`, Windows `feee20`) draws from one. That is more than a matter of looks: an animal that walks into another
    part of the map makes and frees nodes of the octree, which are entities, so every later entity, a town building say, gets another id
    (the Windows module's notes on #150 say the same). The Mac's animals now have a `mt19937` with Windows' start value, and their
    draws are made of it as on Windows. Their cached figures are made again as with `InstallAnimCache464`, here at every step
    (`MPFEVER_ANIMALCACHE=0` on every game: off). Of the two numbers of a new place the first is x in both games (`100e1c1ac`, Windows
    `1176d70`). Played on 2027-01-01 (0.9.18.5): at speed 1 persons and town buildings stayed the same in both games for minutes, but
    still a resynchronisation about every 2:45 minutes.
  - **Wear and shared maintenance.** Three of five resynchronisations of that session began with road vehicles alone: a bus had 4.72 m/s
    times 0.90 as its top speed on Windows, times 0.85 on the Mac, the steps of a vehicle's condition. Two rules of the Windows module were
    missing in the maintenance update (`100de8c04`, Windows `114cb70`): every company's vehicles wear, not only the savegame's company's
    (`100dea1fc`; `MPFEVER_ALLWEAR=0`: off), and a depot its company opened maintains everybody's (`100de9294`;
    `MPFEVER_SHAREDMAINT=0`: off). Which depots are open the simulation's script says through `os.getenv`, replaced by dyld's interposing for names
    that begin with `\1MPFM`; native.log: "shared maintenance: table ...". As on Windows a new table counts from the next batch of steps
    on, and the table of the game before is refused during a load. Played on 2027-01-01 (0.9.18.6), by the
    Windows game's log: three resynchronisations at speed 1 in 25 minutes, the last after 12 minutes, none in 5 at speed 2, one at speed 4.
  - Batches of steps, in 0.9.18.7 (`native/unix/batches.h`, `StepsForBatch` of the Windows module; `MPFEVER_STOPPOINT=0`: off): not
    everything is copied between the engine's two worlds, so every game must cut the simulation into the same batches (`batch_align.h`).
    `GameSim::Step` is `10011a080`, the number of steps is decided at `10011a6b8` and `10011a860`. The mod's stop points are kept there
    too, exactly and without a pause, and the batch made as a game is loaded makes no step. native.log: "batches: at step ...". Whether
    this was the cause of the last resynchronisations is a guess. Tried outside the game only: **not yet in the game**.
  - **Not on the Mac yet**: the guard of 0.9.20 against a station that lays the same path twice (#724, `InstallDupEdgeGuard464` of the
    Windows module). Such a station built on the Mac still stops the game of every player, as before 0.9.20.
  - Known and left: the look of town buildings (`100f5b220`, `13e9820`) is drawn from `mt19937` on Windows and still differs.
  * `tools/mac/trace` watches these three functions in the running game (`trace-game.sh`). CI runs it on a Mac against a stand-in
    for the game.
  * First start in the real game (2026-12-31, macOS 26.3.1): the library was loaded, then the game ended before its menu, "Installed
    Vulkan Portability library doesn't implement the VK_KHR_surface extension". The crash dump lists the game's `libvulkan` but no
    MoltenVK. Given the game's `libkosmickrisp_icd.json` in
    `VK_DRIVER_FILES`, it found the graphics card and ended at "Couldn't find extension VK_EXT_calibrated_timestamps". With the
    game's `MoltenVK_icd.json` it runs; the launcher names that one now (`GameRuntime.MacGraphics`).
  * Then 202 s in the real game, a new map with building, buying, demolishing and saving: the three hooks held, no event was lost,
    the game ended normally. What it showed:
    * The kinds are those of the Windows build 40464, which this build is too: 53 a build, 28 a script event.
    * `Add` was called 24 times, always from the main thread, and only for what the player did: from the construction builder
      (`100571edc`), the stop tool (`1006227b8`), the street tool (`1005fe854`), the bulldozer (`10050ec1c`), the interface's Lua
      (`103cbfa04`; kinds 17, 25, 27, 28, 43, 48) and saving (`1010ccb74`; kind 13).
    * What `Add` queued is applied from `1000ef29c` on the simulation's thread, once each, in the same order, within 0.2 s. The
      engine's own commands are applied from `1000ecb48` and `100cca1a0` and never pass `Add`.
    * `Swap` runs every 200 ms on the main thread while the game runs.
  * So a player's builds can be held at `Add`, as on Windows. That is not written yet.

The facts above come from those probes, not from this library.

## Unknown builds

* `winhttp.dll`: a build it does not know is searched by `mpfever_sigs.txt`; if one of the core places is not found exactly once, the
  hooks stay off ("hooks off" in `native.log`). Unchanged.
* `libmpfever`: `native/mpfever_sigs_unix.txt` names a build by its ELF build-id or Mach-O UUID and says `validated` or
  `unvalidated`. Only a validated one is searched, and a place counts only when its signature is there exactly once. The file has no
  build today. Even then nothing is patched: this version has no hook to install.

## Mathematics

Lockstep needs the same bits on every PC, and `pow`, `exp`, `sin` differ in their last digit between C libraries (on Linux also
between processors: glibc chooses versions with fused multiply-add). `native/mpf_math.cpp` (fdlibm's algorithms, double-double
`pow`) is compiled for every platform without contraction (`-ffp-contract=off`), so each operation is one IEEE 754 operation on
x86-64 and ARM64. `native/tests/math_golden.txt` holds the hashes of 31 functions over 60,000 inputs each, which all builds must give.

What the game's compiler inlined or linked statically cannot be reached by names. The replacement narrows the differences between two
Linux PCs; it does not make a native game compute like the Windows one.

## macOS

Interposing (`__DATA,__interpose`) is dyld's own mechanism and changes no code page. It works only when dyld accepts
`DYLD_INSERT_LIBRARIES`, which the Hardened Runtime refuses without the game's own entitlement. MPFever then runs without the library;
it does not ask to weaken the system's protections and does not re-sign the game.

## Sources

| File | |
|---|---|
| `native/CMakeLists.txt` | all modules; `native/build.bat` remains the Windows release's build |
| `native/unix/mpfever_unix.cpp` | start, log, signatures; no system-specific code |
| `native/unix/platform_linux.cpp`, `platform_macos.cpp` | the program's image, its id, its code (ELF, Mach-O) |
| `native/unix/math_exports.cpp` | the mathematics under the C library's names |
| `native/mpf_math.cpp` | shared by all modules |
| `native/tests/` | a stand-in for the game and the tests that load the modules into it |
