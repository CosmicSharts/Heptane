#!/bin/bash
set -euo pipefail
r=/build/root u=http://archive.ubuntu.com/ubuntu
export DEBIAN_FRONTEND=noninteractive
. /src/iso/lib.sh
mkdir -p /build/aptcache/partial; rm -rf $r
mmdebstrap --mode=root --variant=apt --format=directory --aptopt='APT::Install-Recommends "false"' \
  --include=ca-certificates,ubuntu-keyring resolute $r "deb $u resolute main universe restricted multiverse"
rm -f $r/etc/apt/sources.list $r/etc/apt/sources.list.d/* $r/etc/apt/apt.conf.d/99mmdebstrap
mkdir -p $r/etc/apt/keyrings
cp /build/dl/mozilla.asc $r/etc/apt/keyrings/mozilla.asc
cp /build/dl/mozillateam.asc $r/etc/apt/keyrings/mozillateam.asc
source() { printf 'Types: deb\nURIs: %s\nSuites: %s\nComponents: %s\nSigned-By: %s\n' "$2" "$3" "$4" "$5" > $r/etc/apt/sources.list.d/$1.sources; }
source ubuntu $u 'resolute resolute-updates resolute-security' 'main universe restricted multiverse' /usr/share/keyrings/ubuntu-archive-keyring.gpg
source mozilla https://packages.mozilla.org/apt mozilla main /etc/apt/keyrings/mozilla.asc
source mozillateam https://ppa.launchpadcontent.net/mozillateam/ppa/ubuntu resolute main /etc/apt/keyrings/mozillateam.asc
cp -r /src/system/etc/apt/. $r/etc/apt/; find $r/etc/apt -name '._*' -delete; rm $r/etc/apt/sources.list.d/heptane.sources
echo 'APT::Install-Recommends "false";' > $r/etc/apt/apt.conf.d/99build
printf '#!/bin/sh\nexit 101\n' > $r/usr/sbin/policy-rc.d; chmod 755 $r/usr/sbin/policy-rc.d
mkdir -p $r/tmp/debs /build/stub/DEBIAN; cp /build/debs/*.deb $r/tmp/debs/
{ printf 'Package: heptane-desktop\nVersion: 0\nArchitecture: amd64\nMaintainer: Heptane <packages@heptane.invalid>\nDescription: Heptane desktop\n'; dpkg-deb -f /build/heptane-desktop_*.deb Depends Provides; } > /build/stub/DEBIAN/control
dpkg-deb --root-owner-group -b /build/stub $r/tmp/debs/heptane.deb > /dev/null
enter $r apt-get update -q
enter $r apt-get -yq dist-upgrade
enter $r apt-get -yq install $(cat /src/iso/packages) $(cd $r && ls ./tmp/debs/*.deb | sed 's/^\.//')
rm -rf $r/tmp/debs $r/usr/sbin/policy-rc.d $r/etc/apt/apt.conf.d/99build
du -shx $r
