MPFever @VERSION@ for Linux (x86-64) - EXPERIMENTAL
====================================================

NOT TESTED WITH THE GAME. What was tested for this package, and what was not:
@TESTED@

START
  ./MPFever                 the launcher
  ./MPFever --check         what it finds on this computer (game, Steam, Proton)
  ./MPFever --help          the other commands (Steam's launch option, dedicated server)
  ./add-to-menu.sh          puts it into the application menu (--remove takes it out)

To play with players on Windows, the WINDOWS version of Transport Fever 3 is needed: in Steam, Properties >
Compatibility, choose a Proton version. The native Linux version of the game computes differently and cannot play
with them.

NEEDS: glibc 2.27 or later, ICU (libicu), OpenSSL, X11 or XWayland, fontconfig. On Debian and Ubuntu:
  sudo apt install libicu-dev libfontconfig1 libx11-6 libice6 libsm6

FILES: settings and logs are in this folder when it can be written, else in ~/.local/share/MPFever.
UPDATES: MPFever installs a new release by itself when this folder can be written (autoupdate=0 in mpfever_settings.txt: never).
SHA256SUMS on the release's page: sha256sum -c --ignore-missing SHA256SUMS

README.txt, INSTALL.txt: written for the Windows program; the way a session works is the same.
BUILD-INFO.txt: what this package was built from. LICENSE.txt, NOTICE.txt, licences/: GPL-3.0-or-later, and the parts of others.
