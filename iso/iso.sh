#!/bin/bash
[ "${INSIDE:-}" ] || INSIDE=1 exec unshare -m "$0" "$@"
set -euo pipefail
. /src/iso/lib.sh
b=/build/image r=$b/root m=/build/iso k=$(ls /build/root/usr/lib/modules)
v=$(< /src/VERSION) label=HEPTANE; out=${1:-/build/heptane-$v-amd64.iso} build=${BUILD:-/build/desktop}
rm -rf $b/upper $b/work; mkdir -p $b/{upper,work} $r
mount -t overlay image -o lowerdir=/build/root,upperdir=$b/upper,workdir=$b/work $r

printf '#!/bin/sh\nexit 101\n' > $r/usr/sbin/policy-rc.d; chmod 755 $r/usr/sbin/policy-rc.d
cp /build/heptane-desktop_*.deb $r/tmp/heptane.deb
enter $r apt-get -yq --no-install-recommends -o Dpkg::Options::=--force-confnew install /tmp/heptane.deb > /build/image.log 2>&1 || { tail -20 /build/image.log; exit 1; }
enter $r apt-get -yq purge notification-daemon >> /build/image.log 2>&1 || true
rm $r/usr/sbin/policy-rc.d $r/tmp/heptane.deb
DESTDIR=$r cmake --install $build --component setup --strip > /dev/null
cp -r /src/iso/live/. $r/; find $r/usr/lib/heptane $r/etc/sudoers.d $r/usr/share/applications -name '._*' -delete
chmod 755 $r/usr/lib/heptane/*; chmod 440 $r/etc/sudoers.d/*; chmod 644 $r/usr/lib/systemd/system/heptane-live.service $r/usr/share/applications/heptane-setup.desktop

s() { systemctl --root=$r "$@" -q 2> /dev/null || true; }
s enable heptane-live.service
for u in NetworkManager-wait-online.service openvpn.service ssl-cert.service e2scrub_reap.service e2scrub_all.timer xfs_scrub_all.timer dpkg-db-backup.timer motd-news.timer \
  cups.service wpa_supplicant.service blueman-mechanism.service accounts-daemon.service udisks2.service power-profiles-daemon.service setvtrgb.service getty@tty1.service unattended-upgrades.service; do s disable $u; done
sed -i 's/^ENABLED=.*/ENABLED=yes/' $r/etc/ufw/ufw.conf; grep -qx ENABLED=yes $r/etc/ufw/ufw.conf
s enable ufw.service cups.socket cups.path avahi-daemon.service avahi-daemon.socket
echo "Heptane $v Professional "'\n \l' > $r/etc/issue; echo "Heptane $v Professional" > $r/etc/issue.net; rm -f $r/etc/legal
echo heptane > $r/etc/hostname; printf '127.0.0.1 localhost\n127.0.1.1 heptane\n::1 localhost ip6-localhost ip6-loopback\n' > $r/etc/hosts
: > $r/etc/machine-id; rm -f $r/var/lib/dbus/machine-id $r/etc/ssh/ssh_host_* $r/etc/resolv.conf
ln -s ../run/systemd/resolve/stub-resolv.conf $r/etc/resolv.conf
enter $r fc-cache -s > /dev/null
enter $r locale-gen en_US.UTF-8 > /dev/null; echo LANG=en_US.UTF-8 > $r/etc/locale.conf
enter $r ldconfig; enter $r /usr/lib/systemd/systemd-update-done

rm -rf $m; mkdir -p $m/{LiveOS,live,.disk,EFI/BOOT,boot/grub/i386-pc}
enter $r dracut --force --no-hostonly --add 'dmsquash-live dmsquash-live-ntfs' --omit 'network network-manager iscsi nfs lvm mdraid multipath crypt' --compress 'zstd -15 -T0' --kver $k /boot/live.img > /build/dracut.log 2>&1
mv $r/boot/live.img $m/live/initrd; cp $r/boot/vmlinuz-$k $m/live/vmlinuz; rm -f $r/boot/initrd.img-$k
rm -rf $r/var/lib/apt/lists/* $r/var/cache/apt/*.bin $r/var/cache/debconf/*-old $r/var/log/*.log $r/var/log/apt $r/var/log/journal $r/var/lib/dpkg/*-old $r/tmp/* $r/root/.cache
mkdir -p $r/var/lib/apt/lists/partial $r/var/log/apt
mksquashfs $r $m/LiveOS/squashfs.img -noappend -quiet -no-progress -comp zstd -Xcompression-level ${LEVEL:-3} -b 1M -wildcards -e 'proc/*' 'sys/*' 'dev/*' 'run/*' 'var/cache/apt/archives/*'

echo "Heptane $v Professional ($(date +%Y%m%d))" > $m/.disk/info
g=/build/root/usr/lib
cp $g/shim/shimx64.efi.signed.latest $m/EFI/BOOT/BOOTX64.EFI 2> /dev/null || cp $g/shim/shimx64.efi.signed $m/EFI/BOOT/BOOTX64.EFI
cp $g/grub/x86_64-efi-signed/gcdx64.efi.signed $m/EFI/BOOT/grubx64.efi; cp $g/shim/mmx64.efi $m/EFI/BOOT/mmx64.efi
cp -r $g/grub/i386-pc/*.mod $g/grub/i386-pc/*.lst $m/boot/grub/i386-pc/
cp /src/iso/{grub,setup}.cfg $m/boot/grub/; cp /usr/share/grub/unicode.pf2 $m/boot/grub/ 2> /dev/null || cp /build/root/usr/share/grub/unicode.pf2 $m/boot/grub/
efi=/build/efi.img; rm -f $efi; truncate -s 12M $efi; mkfs.vfat -n EFI $efi > /dev/null
mcopy -s -i $efi $m/EFI ::/
grub-mkimage -d $g/grub/i386-pc -O i386-pc-eltorito -p /boot/grub -o $m/boot/grub/i386-pc/eltorito.img biosdisk iso9660 search normal
xorriso -as mkisofs -quiet -r -J -joliet-long -iso-level 3 -V $label -o $out \
  --grub2-mbr $g/grub/i386-pc/boot_hybrid.img --protective-msdos-label -partition_offset 16 --mbr-force-bootable \
  -append_partition 2 0xef $efi -appended_part_as_gpt \
  -c boot.catalog -b boot/grub/i386-pc/eltorito.img -no-emul-boot -boot-load-size 4 -boot-info-table --grub2-boot-info \
  -eltorito-alt-boot -e --interval:appended_partition_2:all:: -no-emul-boot $m
ls -la $out $m/live $m/LiveOS
