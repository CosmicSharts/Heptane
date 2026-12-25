[Heptane](../README.md) · [Install](INSTALL.md) · [Features](FEATURES.md) · [Tour](TOUR.md) · [Shortcuts](SHORTCUTS.md) · [Build](BUILD.md)

# Build it yourself

## How it fits together

| Part | What it is |
|---|---|
| Base | Ubuntu 26.04 LTS packages, chosen one by one in [`iso/packages`](../iso/packages) |
| Window manager | KWin on Wayland, with Heptane's own frames, effects and window script. The glass is KWin's blur effect, changed |
| Desktop and programs | C++ and Qt 6, in [`desktop/`](../desktop) |
| Start-up | GRUB, Plymouth with Heptane's animation, then greetd with Heptane's logon screen |
| Pictures and sounds | Modelled in Blender or drawn and mixed by the scripts in [`art/`](../art) |
| Setup | A Qt program in [`desktop/setup`](../desktop/setup), which hands the work on the disk to [one script](../iso/live/usr/lib/heptane/setup) |

## Folders

| Folder | |
|---|---|
| `desktop/shell` | Taskbar, Start menu, Explorer, Control Panel, notifications, permission prompt |
| `desktop/apps` | Notepad, WordPad, Paint, Media Player, Photo Viewer and the other programs |
| `desktop/games` | Card games and Minesweeper |
| `desktop/cmd` | Command Prompt |
| `desktop/gadgets`, `desktop/saver`, `desktop/osk` | Gadgets, screen savers, On-Screen Keyboard |
| `desktop/logon`, `desktop/setup`, `desktop/splash` | Logon screen, Setup, start-up animation |
| `desktop/deco`, `desktop/glass`, `desktop/style`, `desktop/theme` | Window frames, glass, buttons and menus, settings for Qt programs |
| `system/` | Settings files, copied as they are |
| `art/` | Icons, wallpapers, sounds, cards |
| `iso/` | Build scripts |
| `rounds/` | [Log](../rounds/LOG.md) and pictures of every round of work |

## Make the disc

As root in an Ubuntu 26.04 container with this folder at `/src`:

    iso/fetch.sh
    iso/rattlecraft.sh
    art/build.sh
    iso/deb.sh
    iso/root.sh
    BUILD=/build/release LEVEL=19 iso/iso.sh

| Script | |
|---|---|
| `fetch.sh` | Downloads the Craft programs, checks their signatures, and gets the font, Mozilla's keys and the KWin source |
| `rattlecraft.sh` | Builds RattleCraft |
| `art/build.sh` | Makes the icons, sounds and start-up pictures |
| `deb.sh` | Builds the desktop and packs it as `heptane-desktop` |
| `root.sh` | Puts together the Ubuntu system |
| `iso.sh` | Makes the `.iso`, which starts from USB or DVD on UEFI and BIOS computers |

The disc ends up at `/build/heptane-1.2.1-amd64.iso`. The container needs to be allowed to mount file systems.

RattleCraft in versions 1.0.1 to 1.1 was built from commit `c01f1d7`; the script takes the newest one.

## Updates

The version number is in [`VERSION`](../VERSION). Installed copies look for `heptane-desktop` in the files of the latest release, and accept it only when Heptane's key signed the list. `iso/channel.sh`, given the private key, makes those files in `/build/channel`: the package, `Packages`, `Packages.gz` and `InRelease`. Every release needs all four.

To run your own version with its own updates, put your key in `system/usr/share/keyrings/heptane.gpg` and your address in `system/etc/apt/sources.list.d/heptane.sources`.

## Add an optional feature

Each one is a line in [`system/usr/share/heptane/features`](../system/usr/share/heptane/features): id, group, name, Ubuntu packages, port to open in the firewall or `-`, and what it does. Setup and Control Panel both read that file.

## Send a change

Open an [issue](https://github.com/CosmicSharts/Heptane/issues) first if it is a big one. For a change you can see, add a picture from before and one from after. Heptane follows 7 Professional: when in doubt, do what 7 did.
