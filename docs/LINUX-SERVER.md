# MPFever dedicated server on Linux, without Docker (experimental)

`MPFever --server --config server.json --nogui` hosts a world without a player: it starts the **real Transport Fever 3** (the Windows game, under Proton or
Wine), has it load a savegame, saves it regularly, starts the game again when it crashes. Players join its address with the usual MPFever.

> **NOT TESTED with the real game.** The program was tested on Linux against a small test double of the game under Wine 9 (`tests/test_linux_server.py`:
> start, console, save, crash, stop). Nobody has yet run it with Transport Fever 3 itself, with Proton, with a real savegame, or with players. The
> [Docker server](DOCKER-SERVER.md) is the one that was run with the real game: prefer it for a server that has to work today.

## Server or relay

| | Dedicated server (this page, or Docker) | Relay ([RELAY.md](RELAY.md)) |
|---|---|---|
| Runs the game and the world | yes | **no**: the PC of the player who hosts does |
| The world is there while nobody plays | yes | no |
| Needs | the game, a Steam account that owns it, about 12 GB of memory | nothing: a small program |

The relay only passes on a session that a player's game hosts. It is not a game server.

## Requirements

- Linux on x86-64.
- Transport Fever 3, its **Windows** version, and a Steam account that owns it (one that nobody plays on at the same time).
- About 12 GB of memory for the game (measured with the Docker server on a small world), and the disk space of the game.
- Proton (Steam) or Wine (64 bits).
- **An X server, even for a server without a screen**: the game opens a window although it draws nothing. Without `DISPLAY`, MPFever starts its own `Xvfb`
  (`apt install xvfb`, `dnf install xorg-x11-server-Xvfb`) and ends it with the server.
- Vulkan: a graphics card, or Mesa's software driver (`mesa-vulkan-drivers`). NOT TESTED here.
- The same MPFever version for the server and every player.

The native Linux version of the game does not compute the world as the Windows one does: players on Windows or Proton cannot join a server that runs it.

`MPFever --check` tells what is found: game, Steam, Proton, prefix, and what is missing.

## Setup with Steam and Proton

1. In Steam, as the user that will run the server: install Transport Fever 3, choose Proton (Properties > Compatibility), start it once up to its main menu (it makes
   its prefix and its folders), and close it.
2. Put the savegame (`.sav` and the files beside it) into `<Steam>/userdata/<account>/3493540/local/save/`.
3. Write `server.json` (example: `server/linux/server.json`), at least `world`.
4. Steam must be running and signed in, as the same user: the game asks it for the licence.
5. `MPFever --server --config server.json --nogui`

Steam installed as a flatpak cannot be used for this: MPFever cannot start its Proton from outside.

## Setup with plain Wine

```json
{
  "world": "my world",
  "gameDir": "/srv/tf3/prefix/drive_c/Program Files (x86)/Steam/steamapps/common/Transport Fever 3",
  "steamDir": "/srv/tf3/prefix/drive_c/Program Files (x86)/Steam",
  "wineBin": "/usr/bin/wine",
  "winePrefix": "/srv/tf3/prefix"
}
```

The Windows Steam must run, signed in, in that same prefix before the server starts. A copy from another store keeps its savegames elsewhere: name their folder with
`saveDir`. One prefix per server: at its end a server closes the Wine processes it started, which another one in the same prefix may be using.
Wine without `WINEDEBUG=-all` writes much into the log; set it in the environment.

## Settings

`server.json` is one flat object. A setting that does not exist or a value that cannot be used stops the start with exit code 2, every mistake listed at once. Names may be
written `maxPlayers` or `max-players`. A name that starts with `//` or `$` is a comment. Paths start at the folder of the file; `~/` is the user's folder.

Of this machine:

| Setting | Default | |
|---|---|---|
| `gameDir` | found | the folder of `TransportFever3.exe`. Written but wrong: exit code 3, never another copy |
| `steamDir` | found | Steam's folder (the one with `steamapps` and `userdata`) |
| `saveDir` | | a further folder with savegames |
| `wineBin`, `winePrefix` | Proton for Steam's copy, else `wine` of the `PATH` | the Wine to use, and its prefix (made when missing) |
| `start` | `headless` | `headless`: the game draws nothing; `display`: its window shows the world; `no`: wait for `start` on the console |
| `passwordFile` | | a file with the password, instead of `password` (an empty file is refused) |

Of the server (the same as `mpfever_server.properties` of the Windows server, see SERVER.txt):

| Setting | Default | |
|---|---|---|
| `world` | required | the savegame, by its name in the load list. The server saves under this name |
| `serverName`, `motd` | `MPFever Server`, empty | name; message to every player who joins |
| `port` | `28090` | TCP, 1024 to 65535. MPFever asks the router to open it (`upnp=0` in `mpfever_settings.txt` turns that off) |
| `password`, `maxPlayers` | empty, `8` | |
| `public`, `publicAddress` | **`true`**, empty | shown in the public server list; the address shown there. Set `false` for a private server |
| `companyMode` | `shared` | `separate`: one company per player; then `owner`, `startMoney`, `bankruptcyMonths` (0, 3, 6, 12, 24), `aiCompanies`, `sharingRules` |
| `gameOptions` | empty | the game options, as a host's lobby writes them |
| `startSpeed` | `1` | 1, 2 or 4 |
| `pauseWhenEmpty` | `true` | the world waits while nobody is connected |
| `playerSpeedControl`, `speedVote` | `true`, `false` | players may pause and change the speed; by a vote |
| `shutdownWarning` | `0` | seconds of warning in the chat before a stop, when players are connected |
| `autosaveMinutes`, `backups` | `10`, `10` | 0: none |
| `restartOnCrash` | `true` | at most 3 times in 15 minutes, then the server ends with exit code 1 |
| `watchdogSeconds` | `180` | without a sign of life from the game, it is started again (0: never) |
| `relay`, `relayHostKey`, `relayPassword` | empty | host through a relay instead of a port of this machine |

The password can also come from the variable `MPFEVER_SERVER_PASSWORD`, which wins over the file.

From this file MPFever writes `server-<name>.generated.properties` at each start (readable by its user only: it has the password). Change `server.json`, not that one. A
`mpfever_server.properties` of your own is neither read nor changed with `--config`.

`--start headless|display|no` on the command line wins over `start`.

**Files**: `MPFEVER_DATADIR` names the folder for settings (`mpfever_settings.txt`), `logs/` and `server/backups/`. Without it: beside the program when that can be written, else
`~/.local/share/MPFever`. Each server of one machine needs its own data folder, port and prefix.

**Updates**: a new release is announced in the log and never installed by a server without a window. Install it yourself, at the same time as the players.

## Console

Commands are lines on the standard input: `help`, `status`, `say <text>`, `save`, `pause`, `resume`, `speed <1|2|4>`, `kick <player>`, `resync`, `restart`, `stop`, `exit`. Without a window
`stop` and `exit` are the same: save, tell the players, end. The end of the input (`/dev/null`, a closed pipe) changes nothing. To run it in the background of a shell, give it
`</dev/null`.

A service has no standard input. With `MPFEVER_CMDDIR=<folder>`, each file `*.cmd` that appears there is one command, once the world is being hosted (about one second); `<name>.done` follows. The answer is in the log:

```
echo "say Restart in five minutes" | sudo -u mpfever tee /var/lib/mpfever/cmd/1.tmp >/dev/null
sudo -u mpfever mv /var/lib/mpfever/cmd/1.tmp /var/lib/mpfever/cmd/1.cmd
journalctl -u mpfever-server -n 20
```

## Stopping, exit codes

`SIGTERM`, `Ctrl+C` and `SIGHUP` do what `exit` does: warn the players (`shutdownWarning`), save, close the game, Wine and Xvfb. Give it time; `SIGKILL` loses what was built
since the last save.

| Code | |
|---|---|
| 0 | stopped as asked, the world saved (or no world was loaded yet) |
| 1 | an error: the port is in use, the game cannot be started or keeps closing, **the last save failed** |
| 2 | wrong settings, or the world's savegame was not found |
| 3 | no Transport Fever 3 |
| 4 | Proton or Wine is missing or not ready |
| 5 | no X server: neither `DISPLAY` nor `Xvfb` |

## systemd

`server/linux/mpfever-server.service` runs `/opt/mpfever/MPFever` as the user `mpfever` with `/etc/mpfever/server.json`; the commands are in `server/linux/README.md`. What matters in it when you
write your own: `KillMode=mixed` (the default sends the stop signal to the game too, before the world is saved), a `TimeoutStopSec` longer than the save plus `shutdownWarning`, and
`Restart=on-failure`. With `restartOnCrash=false` the server ends with code 1 when the game closes, and this service starts it again after 30 s.

The file was checked with `systemd-analyze verify`; the service was NOT TESTED running, neither its hardening with Proton. With Proton, Steam must run signed in for that same user, which a service does not
arrange: until that is solved for your machine, use the Docker server, which signs in without a desktop.

## Docker

[DOCKER-SERVER.md](DOCKER-SERVER.md) (`server/`): the same server in a container, with Wine, Xvfb, a software Vulkan driver, the sign-in to Steam without a desktop, and the making of new worlds
(`new-world`, which exists there only).

## Not tested

- Transport Fever 3 itself: start, load, save, headless mode, memory, how long it runs.
- Proton and the Steam Linux Runtime started from here; Steam in a Wine prefix; copies from other stores.
- Players joining this server.
- Distributions other than Ubuntu 24.04. Its Wine 9.0 aborts at once (`free(): invalid pointer`) when `TMPDIR` is set: MPFever starts Wine without that variable.
