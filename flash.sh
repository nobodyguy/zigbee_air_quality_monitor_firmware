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

BUILD_DIR=build
MERGED_HEX=$BUILD_DIR/merged_zigbee_nrf52840.hex
JLINK_DEVICE=nRF52840_xxAA
JLINK_SPEED=4000

# USB IDs. The application and MCUboot's recovery mode have their own
# run-time PIDs and both switch to the DFU mode PID for the download.
USB_VID=2fe3
APP_PID=0100
BOOTLOADER_PID=53a2
DFU_PID=53a1
# dfu-util device filter: any run-time PID of ours, then the DFU mode PID.
# Other DFU capable USB devices are ignored.
DFU_DEVICE="$USB_VID:*,$USB_VID:$DFU_PID"

# Seconds to wait for the device to show up, and for it to come back after
# an update. MCUboot's swap of a ~340 KB image takes about 40 s.
DEVICE_TIMEOUT=60
INSTALL_TIMEOUT=120

usage() {
    sed -n '2,8p' "$0" | sed 's/^# \{0,1\}//'
    exit 1
}

# Refuse to flash an outdated build by accident.
check_fresh() {
    local newer
    newer=$(find src include configuration boards sysbuild sysbuild.conf patches -type f \
        -newer "$1" 2>/dev/null | head -n 3)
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
    # Expand the name now: the local variable is gone when the EXIT trap runs
    trap "rm -f '$script'" EXIT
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

# usb_present <pid>...: is a USB device with our VID and one of the PIDs
# connected? On Linux this reads sysfs and doesn't talk to the device.
usb_present() {
    local pid dev
    if [[ -d /sys/bus/usb/devices ]]; then
        for dev in /sys/bus/usb/devices/*; do
            [[ -r "$dev/idVendor" && "$(<"$dev/idVendor")" == "$USB_VID" ]] || continue
            for pid in "$@"; do
                [[ "$(<"$dev/idProduct")" == "$pid" ]] && return 0
            done
        done
        return 1
    fi
    for pid in "$@"; do
        dfu-util -l -d "$DFU_DEVICE" 2>/dev/null | grep -q "\[$USB_VID:$pid\]" && return 0
    done
    return 1
}

# wait_for <timeout s> <pid>...: wait until usb_present succeeds
wait_for() {
    local timeout=$1 start=$SECONDS
    shift
    until usb_present "$@"; do
        (( SECONDS - start < timeout )) || return 1
        sleep 1
    done
}

flash_dfu() {
    # Sysbuild names the application's build directory after its source
    # directory, which differs between checkouts, domains.yaml has it.
    local app
    app=$(sed -n 's/^default: *//p' "$BUILD_DIR/domains.yaml" 2>/dev/null | tr -d '\r')
    [[ -n "$app" ]] || { echo "Missing $BUILD_DIR/domains.yaml, build first." >&2; exit 1; }
    local APP_UPDATE=$BUILD_DIR/$app/zephyr/zephyr.signed.bin
    [[ -f "$APP_UPDATE" ]] || { echo "Missing $APP_UPDATE, build first." >&2; exit 1; }
    command -v dfu-util >/dev/null || { echo "dfu-util not found (apt install dfu-util)." >&2; exit 1; }
    check_fresh "$APP_UPDATE"

    if ! usb_present "$APP_PID" "$BOOTLOADER_PID" "$DFU_PID"; then
        echo "Waiting for the device (connected over USB, still installing a previous update?)..."
        wait_for "$DEVICE_TIMEOUT" "$APP_PID" "$BOOTLOADER_PID" "$DFU_PID" || {
            echo "No device found within ${DEVICE_TIMEOUT} s." >&2
            exit 1
        }
    fi

    # The "Invalid DFU suffix signature" warning is harmless.
    dfu-util -d "$DFU_DEVICE" -a 1 -D "$APP_UPDATE"

    echo "Download done. The bootloader now installs the new firmware, which takes about 40 s."
    echo "USB stays disconnected meanwhile, don't unplug the device."
    local start=$SECONDS
    # Still in DFU mode until it reboots, then gone until the application runs
    if wait_for "$INSTALL_TIMEOUT" "$APP_PID"; then
        echo "Done, the device is back after $((SECONDS - start)) s."
    else
        echo "The device didn't come back within ${INSTALL_TIMEOUT} s, check its USB console." >&2
        exit 1
    fi
}

case "${1:-}" in
    swd) flash_swd ;;
    dfu) flash_dfu ;;
    *) usage ;;
esac
