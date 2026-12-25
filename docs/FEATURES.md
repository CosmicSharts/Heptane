[Heptane](../README.md) · [Install](INSTALL.md) · [Features](FEATURES.md) · [Tour](TOUR.md) · [Shortcuts](SHORTCUTS.md) · [Build](BUILD.md)

# Optional features

These are not on the disc. You can pick them during Setup, or turn them on and off later. They are downloaded from Ubuntu, so the computer has to be online.

<table><tr>
<td width="50%"><a href="../images/setup-features.jpg"><img src="../images/setup-features.jpg" alt="In Setup"></a><br><sub>In Setup</sub></td>
<td width="50%"><a href="../images/features.jpg"><img src="../images/features.jpg" alt="In Control Panel"></a><br><sub>In Control Panel</sub></td>
</tr></table>

| | Feature | |
|---|---|---|
| Network | **SSH Server** | Sign in to this computer from another one, and copy files, over an encrypted connection. Opens port 22 in the firewall. |
|  | **Web Server** | Publish web pages from this computer with nginx. Opens port 80 in the firewall. |
|  | **OpenVPN Connections** | Connect to a private network that uses OpenVPN. |
|  | **Telnet Client** | Connect to old devices and servers by typing commands. |
| Programming | **Development Tools** | C and C++ compilers, Git, CMake and a debugger. |
|  | **Python Tools** | Install Python packages, and keep projects apart from each other. |
|  | **Node.js** | Run JavaScript outside the browser, with the npm package manager. |
| Virtual computers | **Virtual Machine Manager** | Run other systems in a window. The processor needs virtualization, switched on in its firmware settings. |
|  | **Docker** | Run containers from the command line. |
| Programs | **VLC Media Player** | Play nearly any film or song, and DVDs without copy protection. |
|  | **GIMP** | Edit photos and paint with layers. |
|  | **Inkscape** | Draw logos, diagrams and illustrations. |
|  | **Audacity** | Record and edit sound. |
|  | **KeePassXC** | Keep passwords in one locked file. |
|  | **Timeshift** | Save restore points of the system, and go back to one. |

## Turning them on and off

Open Control Panel > Programs > **Turn Heptane features on or off**, or press Win+R and type `optionalfeatures`. Select or clear the check boxes, and then click OK.

If you pick features in Setup, they are installed in the background after you first log on. A message by the clock says when they are ready.

Turning a feature off removes its programs. Your own files stay.

## About the SSH server

With it on, you can sign in from another computer on your network:

    ssh name@computer

`name` is the name of your folder in `C:\Users`, and `computer` is the address shown by `ipconfig`. An account without a password cannot sign in this way. Choose a good password, because anyone who can reach the computer can try to guess it.

## Anything else

Heptane can install nearly everything in Ubuntu's archive:

- **By picking from a list:** Control Panel > Programs > Uninstall a program > Get more programs.
- **By typing:** open Terminal and type, for example, `sudo apt install htop`.
- **From a `.deb` file:** double-click it.
