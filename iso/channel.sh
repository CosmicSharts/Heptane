#!/bin/bash
# channel.sh < private.asc    make the files that Heptane Update reads, in /build/channel
set -euo pipefail
umask 077
export GNUPGHOME=$(mktemp -d /dev/shm/key.XXXX); trap 'gpgconf --kill all; rm -rf "$GNUPGHOME"' EXIT
gpg -q --batch --import
umask 022
v=$(< /src/VERSION) out=/build/channel
rm -rf $out; mkdir $out; cd $out
cp /build/heptane-desktop_"$v"_amd64.deb .
apt-ftparchive packages . > Packages; gzip -9nk Packages
o=APT::FTPArchive::Release
apt-ftparchive -o $o::Origin=Heptane -o $o::Label=Heptane -o $o::Suite=stable -o $o::Codename=heptane -o $o::Architectures=amd64 release . > "$GNUPGHOME/Release"
gpg -q --batch --digest-algo SHA512 --clearsign -o InRelease "$GNUPGHOME/Release"
gpgv --keyring /src/system/usr/share/keyrings/heptane.gpg InRelease 2>&1 | grep Good
ls -la
