# The dedicated server on Linux, without Docker

| | |
|---|---|
| `server.json` | example settings |
| `mpfever-server.service` | the systemd service |

**The guide is [docs/LINUX-SERVER.md](../../docs/LINUX-SERVER.md)**: requirements, Steam or Wine, every setting, exit codes, what is not tested.

As a service, in short (the files of the release in `/opt/mpfever`):

```
sudo apt install xvfb
sudo useradd --system --create-home --shell /usr/sbin/nologin mpfever
sudo install -d -m 0750 -o root -g mpfever /etc/mpfever
sudo install -m 0640 -o root -g mpfever server.json /etc/mpfever/server.json      # then edit it
sudo install -m 0600 /dev/null /etc/mpfever/server.env                            # MPFEVER_SERVER_PASSWORD=...
sudo install -m 0644 mpfever-server.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now mpfever-server
journalctl -u mpfever-server -f
```

The game, Steam's folder and the Wine or Proton prefix must belong to the service's user: MPFever puts its mod and its module into them.
