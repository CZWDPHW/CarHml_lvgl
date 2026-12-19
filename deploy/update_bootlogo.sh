#!/bin/sh
# KickPi boot-resource. The application owns shutdown and reboot.
# 0 = written and verified, 10 = already installed, other = failure.
fail() { echo "boot logo: $*" >&2; exit 1; }
[ "$#" -eq 2 ] && [ "$1" = --no-reboot ] || fail "usage: $0 --no-reboot IMAGE"
image=$2
volume=/dev/ubi0_1
info=/sys/class/ubi/ubi0_1
size=17336832

[ -f "$image" ] && [ ! -L "$image" ] && [ "$(wc -c < "$image")" -eq "$size" ] ||
    fail "invalid local image"
[ -c "$volume" ] && [ "$(cat "$info/name")" = boot-resource ] &&
    [ "$(cat "$info/data_bytes")" = 17547264 ] || fail "unexpected UBI volume"

# A dynamic volume is larger than the FEX. Hash only the image bytes.
# Forward a failed read separately so a working md5sum cannot hide an I/O error.
volume_hash() {
    { head -c "$size" "$volume" || echo READ_ERROR >&3; } | md5sum
}
read_hash() {
    result=$(volume_hash 3>&1) || return 1
    case "$result" in *READ_ERROR*) return 1 ;; esac
    echo "${result%% *}"
}
expected=$(md5sum < "$image") || fail "cannot read local image"
expected=${expected%% *}
[ "${#expected}" -eq 32 ] || fail "invalid digest"
actual=$(read_hash) || fail "cannot read boot-resource"
[ "$actual" != "$expected" ] || exit 10

if grep -qs ' /mnt/boot-resource ' /proc/mounts; then
    umount /mnt/boot-resource || fail "boot-resource in use"
fi
if [ -b /dev/ubiblock0_1 ]; then
    ubiblock -r "$volume" || fail "cannot release ubiblock"
fi
ubiupdatevol "$volume" "$image" || fail "write failed"
sync || fail "sync failed"
actual=$(read_hash) || fail "readback failed"
[ "$actual" = "$expected" ] || fail "readback mismatch"
exit 0
