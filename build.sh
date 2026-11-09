#!/usr/bin/env bash
# Build the firmware into ./build.
#
#   ./build.sh         incremental build
#   ./build.sh clean   pristine build, from scratch
#
# Arguments after that go to `west build`, e.g. ./build.sh -- -DCONFIG_X=y
# Applies the SDK patches first (west apply-patches). Runs with the west
# workspace and toolchain from ncs_env.sh: inside the nRF Connect SDK
# container, or natively when ncs_env.local.sh points to them (e.g. on
# Windows). Otherwise it runs itself in the running devcontainer.
# Then flash with ./flash.sh swd or ./flash.sh dfu.
set -euo pipefail

cd "$(dirname "$0")"

IMAGE=nordicplayground/nrfconnect-sdk:v2.2-branch
# Where the devcontainer mounts this repo (.devcontainer.json)
CONTAINER_PROJECT=/workdir/project

source ./ncs_env.sh

# No workspace here: run in the devcontainer, or the container named in NCS_CONTAINER
if [[ ! -d "$ZEPHYR_BASE" ]]; then
	command -v docker >/dev/null || { echo "docker not found." >&2; exit 1; }
	container="${NCS_CONTAINER:-$(docker ps -q --filter "ancestor=$IMAGE" | head -n 1)}"
	if [[ -z "$container" ]]; then
		echo "No running $IMAGE container, start the devcontainer first." >&2
		exit 1
	fi
	tty=()
	[[ -t 1 ]] && tty=(-t)
	exec docker exec "${tty[@]}" -e BUILD_DIR "$container" "$CONTAINER_PROJECT/build.sh" "$@"
fi

pristine=auto
if [[ "${1:-}" == clean ]]; then
	pristine=always
	shift
fi
BUILD_DIR="${BUILD_DIR:-build}"

west apply-patches
west build -b zigbee -d "$BUILD_DIR" -p "$pristine" "$@"

echo
echo "Built:"
echo "  $BUILD_DIR/zephyr/merged.hex      MCUboot + application, ./flash.sh swd"
echo "  $BUILD_DIR/zephyr/app_update.bin  application update, ./flash.sh dfu"
