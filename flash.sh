#!/usr/bin/env bash
# Flash the firmware built in ./build.
#
#   ./flash.sh swd   MCUboot + application over SWD (J-Link). Needed for the first flash
#                    and after changing the signing key or the partition layout.
#   ./flash.sh dfu   application only over USB DFU (dfu-util), bootloader stays untouched.
#
# Zigbee network data is kept in both modes.
set -euo pipefail

cd "$(dirname "$0")"

MERGED_HEX=build/zephyr/merged.hex
APP_UPDATE=build/zephyr/app_update.bin
JLINK_DEVICE=nRF52840_xxAA
JLINK_SPEED=4000

usage() {
    sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//'
    exit 1
}

# Refuse to flash an outdated build by accident.
check_fresh() {
    local newer
    newer=$(find src include configuration patches -type f -newer "$1" 2>/dev/null | head -n 3)
    if [[ -n "$newer" ]]; then
        echo "WARNING: $1 is older than these sources, rebuild first:" >&2
        echo "$newer" | sed 's/^/  /' >&2
        read -r -p "Flash anyway? [y/N] " answer
        [[ "$answer" == [yY] ]] || exit 1
    fi
}

flash_swd() {
    [[ -f "$MERGED_HEX" ]] || { echo "Missing $MERGED_HEX, build first." >&2; exit 1; }
    command -v JLinkExe >/dev/null || { echo "JLinkExe not found in PATH." >&2; exit 1; }
    check_fresh "$MERGED_HEX"

    local script
    script=$(mktemp)
    trap 'rm -f "$script"' EXIT
    cat >"$script" <<EOF
connect
r
h
loadfile $PWD/$MERGED_HEX
r
g
exit
EOF
    JLinkExe -device "$JLINK_DEVICE" -if SWD -speed "$JLINK_SPEED" -autoconnect 1 \
        -NoGui 1 -ExitOnError 1 -CommandFile "$script"
}

flash_dfu() {
    [[ -f "$APP_UPDATE" ]] || { echo "Missing $APP_UPDATE, build first." >&2; exit 1; }
    command -v dfu-util >/dev/null || { echo "dfu-util not found (apt install dfu-util)." >&2; exit 1; }
    check_fresh "$APP_UPDATE"

    # The "Invalid DFU suffix signature" warning is harmless.
    dfu-util -a 1 -D "$APP_UPDATE"
    echo "Done. The bootloader installs the new image after the reboot, wait a few seconds."
}

case "${1:-}" in
    swd) flash_swd ;;
    dfu) flash_dfu ;;
    *) usage ;;
esac
