#!/bin/bash
set -euo pipefail
v=$(< /src/VERSION) r=/build/pkg b=/build/release lto=ON
[ "${1:-}" = fast ] && b=/build/desktop lto=OFF
cmake -S /src/desktop -B $b -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/usr -DLTO=$lto > /build/cmake.log
python3 /src/iso/check-gtk.py source
ninja -j4 -C $b > /build/ninja.log || { grep -m9 -E 'error' /build/ninja.log; exit 1; }
rm -rf $r; mkdir -p $r/DEBIAN
DESTDIR=$r ninja -C $b install/strip > /build/install.log
cp -r /build/art/root/. $r/; cp -r /src/system/. $r/
find $r -name '._*' -delete -o -name .DS_Store -delete
find $r -type d -exec chmod 755 {} +; find $r -type f -exec chmod 644 {} +
sed -i "s/@VERSION@/$v/" $r/usr/lib/os-release
chmod 755 $r/usr/bin/* $r/usr/lib/heptane/*; chmod 600 $r/etc/netplan/*
install -Dm644 -t $r/usr/share/fonts/truetype/selawik $(find /build/dl/selawik -name '*.ttf')
mkdir -p $r/usr/lib/x86_64-linux-gnu/libexec $r/var/lib/heptane
mkdir -p $r/etc/systemd/user; for a in blueman 'print\x2dapplet' org.gnome.SettingsDaemon.DiskUtilityNotify orca\\x2dautostart; do ln -s /dev/null "$r/etc/systemd/user/app-$a@autostart.service"; done
ln -sf /usr/bin/heptane-logon $r/usr/lib/x86_64-linux-gnu/libexec/kscreenlocker_greet
. /etc/os-release; echo "$PRETTY_NAME" > $r/etc/heptane-base

cd /build && mkdir -p sub/debian && cd sub
printf 'Source: heptane\n\nPackage: heptane-desktop\nArchitecture: amd64\n' > debian/control
libs=$(find $r/usr -type f \( -path '*/bin/*' -o -path '*/lib/heptane/*' -o -name '*.so*' \) -exec sh -c 'file -b "$1" | grep -q ELF && echo "$1"' _ {} \; | xargs dpkg-shlibdeps --ignore-missing-info -O 2> /dev/null | sed 's/^shlibs:Depends=//')
need='kwin-wayland, kwin-common, xwayland, qt6-wayland, qml6-module-org-kde-kirigami, qml6-module-qtquick, qml6-module-qtquick-window, greetd, plymouth, kio6, kio-extras, xdg-desktop-portal, xdg-desktop-portal-kde, dbus-user-session, polkitd, pkexec, accountsservice, udisks2, upower, power-profiles-daemon, network-manager, pipewire-pulse, wireplumber, pulseaudio-utils, libarchive-tools, xdg-utils, libkf6config-bin, hicolor-icon-theme, adwaita-icon-theme, oxygen-icon-theme, fonts-comic-neue, fonts-dejavu-mono, fonts-inconsolata, fonts-liberation, fonts-crosextra-carlito, fonts-crosextra-caladea, fonts-noto-core, fonts-noto-color-emoji, fonts-symbola, gsettings-desktop-schemas, dconf-gsettings-backend, libglib2.0-bin, qt6-svg-plugins, qt6-image-formats-plugins, kimageformat6-plugins, ufw, earlyoom, systemd-zram-generator'
cat > $r/DEBIAN/control <<C
Package: heptane-desktop
Version: $v
Architecture: amd64
Maintainer: Heptane <packages@heptane.invalid>
Installed-Size: $(du -sk $r | cut -f1)
Depends: $libs, $need
Provides: notification-daemon, polkit-1-auth-agent, xdg-desktop-portal-backend
Section: x11
Priority: optional
Description: Heptane desktop
C
(cd $r && find etc -type f | sed 's|^|/|') > $r/DEBIAN/conffiles
cat > $r/DEBIAN/preinst <<'C'
#!/bin/sh
set -e
for f in /usr/lib/x86_64-linux-gnu/libexec/kscreenlocker_greet /usr/lib/os-release /etc/xdg/user-dirs.defaults; do
  dpkg-divert --quiet --package heptane-desktop --divert $f.ubuntu --rename $f
done
C
cat > $r/DEBIAN/postinst <<'C'
#!/bin/sh
set -e
[ "$1" = configure ] || exit 0
chown _greetd: /var/lib/heptane
systemctl disable -q greetd.service 2> /dev/null || true
systemctl enable -q heptane-logon.service heptane-drivers.service heptane-features.service
systemctl set-default -q graphical.target
plymouth-set-default-theme heptane 2> /dev/null || update-alternatives --quiet --install /usr/share/plymouth/themes/default.plymouth default.plymouth /usr/share/plymouth/themes/heptane/heptane.plymouth 200
update-alternatives --quiet --install /usr/bin/x-terminal-emulator x-terminal-emulator /usr/bin/heptane-cmd 90
gtk-update-icon-cache -qf /usr/share/icons/Heptane 2> /dev/null || true
if [ -n "$2" ] && [ -d /run/systemd/system ]; then touch /run/reboot-required; echo heptane-desktop >> /run/reboot-required.pkgs; fi
C
cat > $r/DEBIAN/postrm <<'C'
#!/bin/sh
set -e
[ "$1" = remove ] || exit 0
for f in /usr/lib/x86_64-linux-gnu/libexec/kscreenlocker_greet /usr/lib/os-release /etc/xdg/user-dirs.defaults; do
  dpkg-divert --quiet --package heptane-desktop --remove --divert $f.ubuntu --rename $f
done
C
chmod 755 $r/DEBIAN/p*
rm -f /build/heptane-desktop_*.deb
dpkg-deb --root-owner-group -Zzstd -z${LEVEL:-3} -b $r /build/heptane-desktop_${v}_amd64.deb > /dev/null
ls -la /build/heptane-desktop_*.deb | awk '{print $5,$9}'
