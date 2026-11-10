#!/bin/bash
#
# Copyright (c) 2024 Jan Gnip
# SPDX-License-Identifier: Apache-2.0
#
# Run the unit tests with twister on native_sim. native_sim needs Linux: run
# it inside the devcontainer (ghcr.io/nrfconnect/sdk-nrf-toolchain), with the
# west workspace at /workdir, or on Linux with a workspace from setup_env.sh.
# Extra arguments go to twister, e.g.
#   tests/run_tests.sh --inline-logs
#   tests/run_tests.sh -s app.co2_indicator
#
set -e

TESTS_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
OUT_DIR="${TWISTER_OUT:-/tmp/twister-out}"

source "$TESTS_DIR/../ncs_env.sh"

cd "$WORKSPACE"
exec python3 "$ZEPHYR_BASE/scripts/twister" \
	-T "$TESTS_DIR" \
	-p native_sim \
	-O "$OUT_DIR" --clobber-output \
	"$@"
