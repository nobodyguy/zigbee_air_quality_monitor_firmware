# Source this to use the nRF Connect SDK toolchain and west workspace. Needed
# in shells that don't have them on PATH yet, e.g. `docker exec` or Git Bash.
#
# Uses ncs_env.local.sh, written by setup_env.sh (not in git), if there is one.
# Otherwise the ghcr.io/nrfconnect/sdk-nrf-toolchain container (the
# devcontainer), with the override WORKSPACE (west workspace, /workdir).

_ncs_repo="$(dirname "${BASH_SOURCE[0]}")"

if [ -f "$_ncs_repo/ncs_env.local.sh" ]; then
	# shellcheck source=/dev/null
	. "$_ncs_repo/ncs_env.local.sh"

	_ncs_manifest=$(tr -d '\r' <"$_ncs_repo/west.yml" |
		awk '/- name: nrf$/ {f = 1; next} f && /revision:/ {print $2; exit}')
	if [ "${_ncs_manifest#refs/tags/}" != "$NCS_VERSION" ]; then
		echo "ncs_env.sh: west.yml uses NCS ${_ncs_manifest#refs/tags/}, the local" \
			"environment is for $NCS_VERSION. Run ./setup_env.sh again." >&2
	fi

	if command -v cygpath >/dev/null 2>&1; then
		# Windows: once on PATH, the toolchain's own cygpath maps the paths
		# relative to the toolchain, keep using the Git Bash one.
		_ncs_cygpath=$(command -v cygpath)
		cygpath() { "$_ncs_cygpath" "$@"; }
		ncs_toolchain_env
		unset -f cygpath
		unset _ncs_cygpath
	else
		ncs_toolchain_env
	fi
	unset -f ncs_toolchain_env
	unset _ncs_manifest
else
	WORKSPACE="${WORKSPACE:-/workdir}"

	# The image's toolchain environment. Its bash sets it up by itself
	# (BASH_ENV), this covers other shells. Same check as the image does.
	if [ -z "${ZEPHYR_SDK_INSTALL_DIR:-}" ] && [ -f /opt/toolchain-env.sh ]; then
		. /opt/toolchain-env.sh
	fi
fi
unset _ncs_repo

export ZEPHYR_BASE="${ZEPHYR_BASE:-$WORKSPACE/zephyr}"
