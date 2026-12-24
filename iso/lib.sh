enter() {
  local r=$1; shift
  cp /etc/resolv.conf /build/resolv.conf
  unshare -m bash -euc 'r=$1; shift
    mkdir -p /build/aptcache/partial
    mount -t proc p $r/proc; mount -t sysfs s $r/sys; mount --rbind /dev $r/dev; mount -t tmpfs t $r/run
    mkdir -p $r/run/systemd/resolve; cp /build/resolv.conf $r/run/systemd/resolve/stub-resolv.conf
    [ -L $r/etc/resolv.conf ] || cp /build/resolv.conf $r/etc/resolv.conf
    mount --bind /build/aptcache $r/var/cache/apt/archives
    exec chroot $r env -i PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root LC_ALL=C.UTF-8 DEBIAN_FRONTEND=noninteractive "$@"' _ $r "$@"
}
