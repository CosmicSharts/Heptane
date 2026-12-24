<p align="center"><img src="images/logo.png" width="96" alt=""></p>

# Heptane

A free computer system for people who miss Windows 7. Underneath it is Ubuntu 26.04 LTS, with security updates until 2031.
On top is a desktop made from scratch to look, feel and work like 7 Professional, and to stay fast.

![The Start menu and Control Panel](images/start.jpg)

| | |
|---|---|
| ![Pictures in a folder](images/explorer.jpg) | ![Solitaire](images/solitaire.jpg) |

## Download

**[Get the latest version](https://github.com/CosmicSharts/Heptane/releases/latest)**, about 2 GB.

1. Write the `.iso` file to a USB stick of 4 GB or more with [balenaEtcher](https://etcher.balena.io) or Rufus (in Rufus, choose "DD image"). This erases the stick.
2. Start the computer from the stick. On most computers you press F11, F12 or Esc while it starts.
3. Choose **Try Heptane without installing** first, and check that the screen, sound, Wi-Fi and touchpad work.
4. Then choose **Install now**. **Everything on the partition or disk you pick is erased**, so copy your files somewhere else first.

It needs a 64-bit PC, 2 GB of memory (4 GB is comfortable) and 16 GB of disk. UEFI, Secure Boot and older BIOS computers all work.

## What is in it

- The Start menu with search, the taskbar with previews and jump lists, Snap, Peek, Shake and Flip 3D
- Explorer: libraries, the command bar, details and preview panes, search
- Control Panel, Task Manager, gadgets, themes, screen savers, UAC prompts, On-Screen Keyboard, Magnifier and Narrator
- Notepad, WordPad, Paint, Calculator, Snipping Tool, Sticky Notes, Media Player, Photo Viewer, Command Prompt
- Solitaire, FreeCell, Spider Solitaire, Minesweeper and Mahjong
- LibreOffice, [WordCraft](https://github.com/storytold/wordcraft), [GridCraft](https://github.com/storytold/gridcraft), [DeckCraft](https://github.com/storytold/deckcraft) and [RattleCraft](https://github.com/codejunkie99/rattlecraft)
- Firefox and Thunderbird

## What it does not do

- It does not run Windows programs.
- It is new. So far it has been tested on virtual machines only, not on real computers. Please [say what happened on yours](https://github.com/CosmicSharts/Heptane/issues).
- The desktop is in English only.

## Say thank you

Heptane is free, and every part of it works whether you pay or not. If it's useful to you, you can
**[pay what you like for it by card](https://buy.stripe.com/7sY9AU05e2sGfv57ge6g801)**. The payment page is run by Stripe.
It shows the names Taleform and Papermoth, another free program from the same maker, so you know you are in the right place.

Or with crypto. Please send only the coins named, on the network named; anything else may be lost.

| Network | Coins | Address |
| --- | --- | --- |
| Bitcoin | BTC | `bc1q486jkaep9cjgvyp7rwn0g5f9r0zcdqcfcv67ht` |
| Ethereum | ETH, USDT (ERC-20) | `0x90183D6908d71e5cBDe53da3AD175Ae2974378Ef` |
| Tron | TRX, USDT (TRC-20) | `TVHN8NK5Yc2WmqJWqx2hpYbt5vsA9wmDe5` |
| BNB Smart Chain | BNB | `0x69fAdeaa2Bb606c4B4161ff9DC466eb43B170519` |
| Solana | SOL | `4D3SNoeKMJE2kirRt6hA6hMzwWTmeQX7XcvVPoLiWdUk` |

## Build it

| Folder | |
|---|---|
| `desktop/` | shell, programs, window frames, glass, logon, setup |
| `system/` | settings files |
| `art/` | icons, wallpapers, sounds, cards |
| `iso/` | build scripts |
| `rounds/` | log and pictures of every round of work |

As root in an Ubuntu 26.04 container with this folder at `/src`:

    iso/fetch.sh
    iso/rattlecraft.sh
    art/build.sh
    iso/deb.sh
    iso/root.sh
    BUILD=/build/release LEVEL=19 iso/iso.sh

RattleCraft was built from commit `c01f1d7`.

## Licence

Heptane's own code and artwork: [GNU General Public License, version 3 or later](LICENSE). [NOTICES.md](NOTICES.md) names the work of others.

Heptane is not made, approved or supported by Microsoft, Canonical, Mozilla or The Document Foundation. Windows is a trademark of Microsoft, Ubuntu of Canonical, and Firefox and Thunderbird of the Mozilla Foundation. No Microsoft code, pictures or sounds are in it.
