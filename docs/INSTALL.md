[Heptane](../README.md) · [Install](INSTALL.md) · [Features](FEATURES.md) · [Tour](TOUR.md) · [Shortcuts](SHORTCUTS.md) · [Build](BUILD.md)

# Install guide

## Before you start

- **Copy your files somewhere else.** Installing erases the partition or disk you pick.
- You need a 64-bit PC with 2 GB of memory (4 GB is comfortable) and 16 GB of disk, and a USB stick of 4 GB or more.
- Heptane does not run Windows programs. Check that you can do without them first.

## 1. Download

Get `heptane-1.2.1-amd64.iso` and `SHA256SUMS` from the [latest release](https://github.com/CosmicSharts/Heptane/releases/latest).

To check that the download is complete, compare its checksum with the one in `SHA256SUMS`:

| On | Type |
|---|---|
| Windows | `certutil -hashfile heptane-1.2.1-amd64.iso SHA256` |
| Mac | `shasum -a 256 heptane-1.2.1-amd64.iso` |
| Linux | `sha256sum heptane-1.2.1-amd64.iso` |

## 2. Write it to a USB stick

Use [balenaEtcher](https://etcher.balena.io), or Rufus with "DD image". This erases the stick. Copying the file onto the stick is not enough.

## 3. Start from the stick

Put the stick in, restart, and press the key for the boot menu while the computer starts. It is often F11, F12 or Esc; the maker's website says which. Secure Boot can stay on.

## 4. Try it first

<table><tr>
<td width="50%"><a href="../images/setup-1.jpg"><img src="../images/setup-1.jpg" alt="Choose the time format and keyboard"></a><br><sub>Choose the time format and keyboard</sub></td>
<td width="50%"><a href="../images/setup-2.jpg"><img src="../images/setup-2.jpg" alt=""Try Heptane without installing" is at the bottom left"></a><br><sub>"Try Heptane without installing" is at the bottom left</sub></td>
</tr></table>

**Try Heptane without installing** runs it from the stick and leaves your disk alone. Check the screen, sound, Wi-Fi and touchpad. There is an install icon on the desktop for when you are ready.

## 5. Install

<table><tr>
<td width="50%"><a href="../images/setup-3.jpg"><img src="../images/setup-3.jpg" alt="Choose the disk or partition"></a><br><sub>Choose the disk or partition</sub></td>
<td width="50%"><a href="../images/setup-4.jpg"><img src="../images/setup-4.jpg" alt="Copying"></a><br><sub>Copying</sub></td>
</tr></table>

Choose **Install now**, then where to put it. You can delete, format and make partitions here. **Everything on the one you pick is erased.**

If Setup finds another system on the computer, it adds it to a list you see each time the computer starts. This has had little testing, so have a full copy of that system first.

## 6. Set it up

After a restart, Setup asks for your name, a password, the date and time zone, any [optional features](FEATURES.md) you want, and a wireless network if there is no cable. Without a password, the computer goes straight to the desktop.

<table><tr>
<td width="50%"><a href="../images/setup-5.jpg"><img src="../images/setup-5.jpg" alt="Date and time"></a><br><sub>Date and time</sub></td>
<td width="50%"><a href="../images/setup-features.jpg"><img src="../images/setup-features.jpg" alt="Optional features"></a><br><sub>Optional features</sub></td>
</tr></table>

## 7. The first hour

- **NVIDIA driver.** If you have an NVIDIA graphics card, Setup installs its driver when it is online. Otherwise Heptane does it the next time it is, and tells you when to restart.
- **Updates** for Heptane, the Ubuntu system, Firefox and Thunderbird install by themselves. To look for them yourself, open Control Panel > System and Security > Check for updates.
- **Optional features** you picked in Setup are downloaded and installed in the background. A message by the clock says when they are ready.
- **Firewall.** It is on. To change that, open Control Panel > System and Security > Action Center > Firewall.
- **Themes.** Right-click the desktop and choose Personalize.
- **Dark mode.** Right-click the desktop, choose Personalize, then Window Color, and select Dark mode.

<a name="move-from-10-to-11"></a>
## Move from 1.0 to 1.2.1

Versions before 1.1 cannot update themselves. Do this once, and your files, programs and settings stay:

1. Get `heptane-desktop_1.2.1_amd64.deb` from the [latest release](https://github.com/CosmicSharts/Heptane/releases/latest).
2. Open it, and choose Install.
3. Restart the computer.
4. If you came from 1.0 or 1.0.1, turn the firewall on in Control Panel > System and Security > Action Center > Firewall. First allow what other computers use on this one, such as SSH.

Later versions arrive in Heptane Update.

## If something goes wrong

| | |
|---|---|
| The computer ignores the stick | Try another USB port, choose the stick in the boot menu, and write it again with "DD image" |
| No Wi-Fi in Setup | Connect a cable, or choose Skip and join a network later from the taskbar |
| Anything else | [Open an issue](https://github.com/CosmicSharts/Heptane/issues) with the make and model of the computer and what you saw |
