#!/usr/bin/env bash
# Build the firmware into ./build.
#
#   ./build.sh         incremental build
#   ./build.sh clean   pristine build, from scratch
#
# Arguments after that go to `west build`, e.g. ./build.sh -- -DCONFIG_X=y
# Applies the SDK patches first (see apply_patches.sh). Runs inside the
# nRF Connect SDK container; on the host it runs itself in the running
# devcontainer. Then flash with ./flash.sh swd or ./flash.sh dfu.
set -euo pipefail

cd "$(dirname "$0")"

IMAGE=nordicplayground/nrfconnect-sdk:v2.2-branch
# Where the devcontainer mounts this repo (.devcontainer.json)
CONTAINER_PROJECT=/workdir/project

# On the host: run in the devcontainer, or the container named in NCS_CONTAINER
if [[ ! -d /workdir/zephyr ]]; then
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

source ./ncs_env.sh
./apply_patches.sh
west build -b zigbee -d "$BUILD_DIR" -p "$pristine" "$@"

echo
echo "Built:"
echo "  $BUILD_DIR/zephyr/merged.hex      MCUboot + application, ./flash.sh swd"
echo "  $BUILD_DIR/zephyr/app_update.bin  application update, ./flash.sh dfu"
