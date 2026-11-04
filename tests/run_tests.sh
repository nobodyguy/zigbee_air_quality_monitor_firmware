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
OUT_DIR="${TWISTER_OUT:-/tmp/twister-out}"

source "$TESTS_DIR/../ncs_env.sh"

cd "$WORKSPACE"
exec python3 "$ZEPHYR_BASE/scripts/twister" \
	-T "$TESTS_DIR" \
	-p native_posix \
	-O "$OUT_DIR" --clobber-output \
	"$@"
