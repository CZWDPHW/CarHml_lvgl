#!/bin/sh
# Exercise only regular fixture files. No board commands or devices are used.
set -eu
dir=$(mktemp -d "${1:-/tmp}/logo.XXXXXXXX")
sed -e 's|/dev/ubi0_1|./volume|g' -e 's|/sys/class/ubi/ubi0_1|./info|g' \
    -e 's|/dev/ubiblock0_1|./block|g' -e 's|/proc/mounts|./mounts|g' \
    -e 's/\[ -c /[ -f /' -e 's/^size=.*/size=6/' \
    deploy/update_bootlogo.sh > "$dir/script"
cd "$dir"
mkdir info bin
printf boot-resource >info/name
printf 17547264 >info/data_bytes
printf oldoldpadding >volume
printf newnew >image
: >mounts
cat >bin/ubiupdatevol <<'STUB'
#!/bin/sh
[ "$1" = ./volume ] && [ "$2" = image ] || exit 99
echo write >>trace
case "$MODE" in
    fail) exit 1 ;;
    corrupt) printf broken >volume ;;
    *) cat image >volume && printf padding >>volume ;;
esac
STUB
printf '#!/bin/sh\nexit 0\n' >bin/sync
printf '#!/bin/sh\necho unexpected >>rebooted\nexit 99\n' >bin/reboot
chmod +x bin/*
PATH=$PWD/bin:$PATH
export PATH
run() {
    code=0
    MODE=$2 sh script --no-reboot image || code=$?
    [ "$code" = "$1" ] && [ ! -f rebooted ] || exit 1
}
printf boot >info/name
run 1 ok
printf boot-resource >info/name
printf 123 >info/data_bytes
run 1 ok
printf 17547264 >info/data_bytes
[ ! -f trace ]
run 0 ok
run 10 ok
[ "$(cat trace)" = write ]
printf second >image
run 1 fail
run 1 corrupt
run 0 ok
run 10 ok
[ "$(wc -l <trace)" -eq 4 ]
echo 'Boot-resource script fixture passed'
