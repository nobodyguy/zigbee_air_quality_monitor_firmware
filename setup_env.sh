#!/usr/bin/env bash
# Set up a local nRF Connect SDK build environment, without Docker and
# without installing anything system wide (Git Bash on Windows, Linux, macOS):
#
#   ./setup_env.sh [--ncs-dir DIR] [--workspace DIR]
#
# Everything goes to one directory, --ncs-dir (default C:/ncs on Windows,
# ~/ncs elsewhere, the same as nRF Connect for VS Code uses):
#   <ncs-dir>/nrfutil/      nrfutil, downloaded unless it's on PATH
#   <ncs-dir>/toolchains/   the toolchain for the NCS version in west.yml
#   <ncs-dir>/workspaces/air-quality-monitor/
#                           west workspace with this repo linked as project/,
#                           only the modules listed in west.yml
# It writes ncs_env.local.sh (not in git) for ncs_env.sh, so ./build.sh then
# builds natively. Nothing is added to PATH or the registry.
#
# Run it again after changing the NCS version in west.yml, e.g. when migrating
# to a newer NCS: it installs the matching toolchain and runs west update.
# Use --workspace to keep the old workspace and set up the new one next to it.
#
# NRFUTIL sets the sdk-manager command to use, e.g. NRFUTIL="nrfutil sdk-manager".
set -euo pipefail

cd "$(dirname "$0")"
REPO=$(pwd -P)
LOCAL_ENV=ncs_env.local.sh
WORKSPACE_NAME=air-quality-monitor
NRFUTIL_URL=https://files.nordicsemi.com/artifactory/swtools/external/nrfutil/executables

die() {
	echo "ERROR: $*" >&2
	exit 1
}

windows=false
case "$(uname -s)" in
MINGW* | MSYS* | CYGWIN*) windows=true ;;
esac

# Absolute path, C:/... on Windows (for both bash and the native tools)
abs_path() {
	mkdir -p "$1"
	local dir
	dir=$(cd "$1" && pwd)
	if $windows; then cygpath -m "$dir"; else echo "$dir"; fi
}

ncs_dir=${NCS_DIR:-}
workspace=
while (($#)); do
	case $1 in
	--ncs-dir) ncs_dir=${2:?--ncs-dir needs a directory}; shift 2 ;;
	--workspace) workspace=${2:?--workspace needs a directory}; shift 2 ;;
	-h | --help) sed -n '2,/^set -e/{/^set -e/d;s/^# \{0,1\}//;p}' "$0"; exit 0 ;;
	*) die "unknown argument $1, see --help" ;;
	esac
done

# Defaults from the previous run
if [[ -f $LOCAL_ENV ]]; then
	# shellcheck source=/dev/null
	prev=$(. "./$LOCAL_ENV" && echo "${NCS_DIR:-}" && echo "${WORKSPACE:-}")
	{ read -r prev_ncs_dir; read -r prev_workspace; } <<<"$prev"
	if [[ -z $ncs_dir ]]; then
		ncs_dir=$prev_ncs_dir
		workspace=${workspace:-$prev_workspace}
	fi
fi
if [[ -z $ncs_dir ]]; then
	if $windows; then ncs_dir=C:/ncs; else ncs_dir=$HOME/ncs; fi
fi
ncs_dir=$(abs_path "$ncs_dir")
workspace=$(abs_path "${workspace:-$ncs_dir/workspaces/$WORKSPACE_NAME}")

# NCS version of the nrf project in west.yml, e.g. v2.2.0
ncs_version=$(tr -d '\r' <west.yml | awk '/- name: nrf$/ {f = 1; next} f && /revision:/ {print $2; exit}')
ncs_version=${ncs_version#refs/tags/}
[[ $ncs_version =~ ^v[0-9]+\.[0-9]+\.[0-9]+ ]] ||
	die "can't find the NCS version in west.yml (revision of the nrf project): '$ncs_version'"

echo "NCS $ncs_version, in $ncs_dir"
echo "West workspace: $workspace"

# nrfutil sdk-manager
if [[ -n ${NRFUTIL:-} ]]; then
	read -ra sdk_manager <<<"$NRFUTIL"
else
	if command -v nrfutil >/dev/null; then
		nrfutil=nrfutil
	else
		# A private nrfutil, everything it installs stays in <ncs-dir>/nrfutil
		export NRFUTIL_HOME
		NRFUTIL_HOME=$(abs_path "$ncs_dir/nrfutil")
		exe=nrfutil
		case "$(uname -s)-$(uname -m)" in
		MINGW* | MSYS* | CYGWIN*) target=x86_64-pc-windows-msvc; exe=nrfutil.exe ;;
		Linux-x86_64) target=x86_64-unknown-linux-gnu ;;
		Linux-aarch64 | Linux-arm64) target=aarch64-unknown-linux-gnu ;;
		Darwin-*) target=universal-apple-darwin ;;
		*) die "no nrfutil for $(uname -s) $(uname -m), install it and put it on PATH" ;;
		esac
		nrfutil=$NRFUTIL_HOME/bin/$exe
		if [[ ! -x $nrfutil ]]; then
			# The download is a bootstrap: it installs nrfutil into
			# $NRFUTIL_HOME/bin and runs it from there. It must not be in bin/
			# itself, it would keep starting itself over and over.
			bootstrap=$NRFUTIL_HOME/bootstrap-$exe
			if [[ ! -x $bootstrap ]]; then
				echo "Downloading nrfutil into $NRFUTIL_HOME"
				curl -fL --progress-bar -o "$bootstrap.part" "$NRFUTIL_URL/$target/$exe"
				chmod +x "$bootstrap.part"
				mv "$bootstrap.part" "$bootstrap"
			fi
			"$bootstrap" --version
			[[ -x $nrfutil ]] || die "the nrfutil bootstrap didn't install $nrfutil"
			rm -f "$bootstrap"
		fi
	fi
	if ! "$nrfutil" sdk-manager --version >/dev/null 2>&1; then
		echo "Installing nrfutil sdk-manager"
		"$nrfutil" install sdk-manager
	fi
	sdk_manager=("$nrfutil" sdk-manager)
fi

# Toolchain, in <ncs-dir>/toolchains (--install-dir is <ncs-dir>)
toolchain_env() {
	"${sdk_manager[@]}" toolchain env --ncs-version "$ncs_version" \
		--install-dir "$ncs_dir" --as-script sh
}
if ! env_script=$(toolchain_env 2>/dev/null); then
	echo "Installing the $ncs_version toolchain into $ncs_dir/toolchains"
	"${sdk_manager[@]}" toolchain install --ncs-version "$ncs_version" \
		--install-dir "$ncs_dir" --skip-cmake-registration
	env_script=$(toolchain_env)
fi

# West workspace with this repo as its manifest repository (west.yml: self: path)
config=$workspace/.west/config
if [[ -f $config ]]; then
	manifest_path=$(git config -f "$config" manifest.path || true)
	[[ $manifest_path == project ]] ||
		die "$config has manifest.path '$manifest_path', not project"
else
	mkdir -p "$workspace/.west"
	printf '[manifest]\npath = project\nfile = west.yml\n\n[zephyr]\nbase = zephyr\n' >"$config"
fi
link=$workspace/project
if [[ -e $link || -L $link ]]; then
	[[ $(cd "$link" && pwd -P) == "$REPO" ]] || die "$link is not this repo ($REPO)"
elif $windows; then
	# A junction, symlinks need admin rights or developer mode
	MSYS_NO_PATHCONV=1 cmd /c mklink /J "$(cygpath -w "$link")" "$(cygpath -w "$REPO")" >/dev/null
else
	ln -s "$REPO" "$link"
fi

# Settings for ncs_env.sh
{
	echo "# Written by setup_env.sh for ncs_env.sh. Run ./setup_env.sh again after"
	echo "# changing the NCS version in west.yml."
	printf 'NCS_DIR=%q\n' "$ncs_dir"
	printf 'NCS_VERSION=%q\n' "$ncs_version"
	printf 'WORKSPACE=%q\n' "$workspace"
	echo "# Toolchain environment, from nrfutil sdk-manager toolchain env"
	echo "ncs_toolchain_env() {"
	echo "$env_script"
	echo "}"
} >"$LOCAL_ENV.tmp"
mv "$LOCAL_ENV.tmp" "$LOCAL_ENV"

unset ZEPHYR_BASE
# shellcheck source=ncs_env.sh
source ./ncs_env.sh
(cd "$WORKSPACE" && west update --narrow -o=--depth=1)
west apply-patches

echo
echo "Done, build with ./build.sh"
