# Heptane

A desktop system on Ubuntu 26.04 LTS that looks, feels and works like Windows 7 Professional.

`out/heptane-1.0-amd64.iso` starts from a DVD, a USB stick (write it as an image) or a virtual machine, on UEFI (Secure Boot included) and BIOS. 16 GB disk, 2 GB memory; 4 GB or more is comfortable.

| Folder | |
|---|---|
| `desktop/` | shell, programs, window frames, glass, logon, setup |
| `system/` | settings files |
| `art/` | icons, wallpapers, sounds, cards |
| `iso/` | build scripts |
| `rounds/` | log and pictures of every round |

Build, as root in an Ubuntu 26.04 container with this folder at `/src`:

    iso/fetch.sh
    iso/rattlecraft.sh
    art/build.sh
    iso/deb.sh
    iso/root.sh
    BUILD=/build/release LEVEL=19 iso/iso.sh

Court cards: KDE "Paris" deck, LGPL-2.0. All other artwork is original.

RattleCraft was built from commit `c01f1d7`.
