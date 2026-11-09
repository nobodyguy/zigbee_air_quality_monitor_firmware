# Source this to use the nRF Connect SDK toolchain and west workspace. Needed
# in shells that don't have them on PATH yet, e.g. `docker exec` or Git Bash.
#
# Uses ncs_env.local.sh, written by setup_env.sh (not in git), if there is one.
# Otherwise the nordicplayground/nrfconnect-sdk:v2.2-branch container, with
# the overrides NCS_TOOLCHAIN (toolchain dir) and WORKSPACE (west workspace).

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
	NCS_TOOLCHAIN="${NCS_TOOLCHAIN:-/root/ncs/toolchains/v2.2.0}"
	WORKSPACE="${WORKSPACE:-/workdir}"

	# NCS toolchain environment, as listed in $NCS_TOOLCHAIN/environment.json
	if [ -d "$NCS_TOOLCHAIN" ]; then
		export PATH="$NCS_TOOLCHAIN/bin:$NCS_TOOLCHAIN/usr/bin:$NCS_TOOLCHAIN/usr/local/bin:$NCS_TOOLCHAIN/opt/bin:$NCS_TOOLCHAIN/opt/zephyr-sdk/arm-zephyr-eabi/bin:$PATH"
		export LD_LIBRARY_PATH="$NCS_TOOLCHAIN/lib:$NCS_TOOLCHAIN/lib/x86_64-linux-gnu:$NCS_TOOLCHAIN/usr/local/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
		export PYTHONHOME="$NCS_TOOLCHAIN/usr/local"
		export PYTHONPATH="$NCS_TOOLCHAIN/usr/local/lib/python3.8/site-packages"
		export GIT_EXEC_PATH="$NCS_TOOLCHAIN/usr/local/libexec/git-core"
		export ZEPHYR_SDK_INSTALL_DIR="$NCS_TOOLCHAIN/opt/zephyr-sdk"
	fi
fi
unset _ncs_repo

export ZEPHYR_BASE="${ZEPHYR_BASE:-$WORKSPACE/zephyr}"
