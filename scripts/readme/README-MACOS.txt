MPFever @VERSION@ for macOS (@ARCH@) - EXPERIMENTAL
====================================================

NOT TESTED WITH THE GAME. What was tested for this package, and what was not:
@TESTED@

INSTALLATION
1. Drag MPFever.app to the Applications folder (started from the disk image, it cannot update itself; started from the download folder, macOS runs it from a hidden copy).
2. Signature of this package: @SIGNED@
   Without Apple's notarisation, macOS refuses the first start. Then: System Settings > Privacy & Security, "Open Anyway".
   Nothing else is needed: never switch off System Integrity Protection for MPFever.
3. macOS asks whether MPFever may use the local network: needed to play with someone on it.

In a terminal: /Applications/MPFever.app/Contents/MacOS/MPFever --check (what it finds), --help (the other commands).

THE GAME: the native Mac version of Transport Fever 3, from Steam. Playing together with players on Windows is a test:
both need this same MPFever, resynchronisations are likely, and no savegame that matters should be used.

NEEDS: macOS @MIN_MACOS@ or later (what .NET 10 supports).
FILES: settings and logs are in ~/Library/Application Support/MPFever.
UPDATES: MPFever installs a new release by itself when it can write to its place (autoupdate=0 in mpfever_settings.txt: never).
SHA256SUMS on the release's page: shasum -a 256 -c --ignore-missing SHA256SUMS

README.txt, INSTALL.txt: written for the Windows program; the way a session works is the same.
BUILD-INFO.txt: what this package was built from. LICENSE.txt, NOTICE.txt, licences/: GPL-3.0-or-later, and the parts of others.
