#!/bin/bash
#
# Copyright (c) 2024 Jan Gnip
# SPDX-License-Identifier: Apache-2.0
#
# Run the unit tests with twister on native_posix. Meant to run inside the
# nRF Connect SDK v2.2 container (nordicplayground/nrfconnect-sdk:v2.2-branch),
# with the west workspace at /workdir. Extra arguments go to twister, e.g.
#   tests/run_tests.sh --inline-logs
#   tests/run_tests.sh -s app.co2_indicator
#
set -e

TESTS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WORKSPACE="${WORKSPACE:-/workdir}"
TOOLCHAIN="${NCS_TOOLCHAIN:-/root/ncs/toolchains/v2.2.0}"
OUT_DIR="${TWISTER_OUT:-/tmp/twister-out}"

# NCS toolchain environment, as listed in $TOOLCHAIN/environment.json
if [ -d "$TOOLCHAIN" ]; then
	export PATH="$TOOLCHAIN/bin:$TOOLCHAIN/usr/bin:$TOOLCHAIN/usr/local/bin:$TOOLCHAIN/opt/bin:$TOOLCHAIN/opt/zephyr-sdk/arm-zephyr-eabi/bin:$PATH"
	export LD_LIBRARY_PATH="$TOOLCHAIN/lib:$TOOLCHAIN/lib/x86_64-linux-gnu:$TOOLCHAIN/usr/local/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
	export PYTHONHOME="$TOOLCHAIN/usr/local"
	export PYTHONPATH="$TOOLCHAIN/usr/local/lib/python3.8/site-packages"
	export GIT_EXEC_PATH="$TOOLCHAIN/usr/local/libexec/git-core"
	export ZEPHYR_SDK_INSTALL_DIR="$TOOLCHAIN/opt/zephyr-sdk"
fi
export ZEPHYR_BASE="${ZEPHYR_BASE:-$WORKSPACE/zephyr}"

cd "$WORKSPACE"
exec python3 "$ZEPHYR_BASE/scripts/twister" \
	-T "$TESTS_DIR" \
	-p native_posix \
	-O "$OUT_DIR" --clobber-output \
	"$@"
