#!/bin/bash
#
# Apply the SDK patches in patches/<module>/*.patch to the west workspace
# module of the same name ($WORKSPACE/<module>, /workdir/<module> by default).
# Runs inside the nRF Connect SDK container.
#
# Safe to run repeatedly, build.sh runs it before every build:
# - a patch that is already applied is skipped
# - if an older version of a patch (from this repo's git history) is applied,
#   it is reverted and the current version applied instead
#
set -euo pipefail

cd "$(dirname "${BASH_SOURCE[0]}")"
source ./ncs_env.sh

# The repo belongs to the host user, while git runs as root in the container.
# Git 2.37 ignores safe.directory given with -c, but doesn't check ownership
# of an explicitly set GIT_DIR.
git_repo() {
	GIT_DIR="$PWD/.git" git "$@"
}

# git apply on a workspace module: module_apply <module> [git apply args...]
module_apply() {
	local module=$1
	shift
	git apply --whitespace=fix --unsafe-paths --directory "$WORKSPACE/$module" "$@"
}

# Revert an older version of a patch if one is applied. Fails if none is.
revert_old_version() {
	local module=$1 patch=$2 rev old
	old=$(mktemp)
	for rev in $(git_repo log --format=%H -- "$patch"); do
		git_repo show "$rev:$patch" >"$old" 2>/dev/null || continue
		if module_apply "$module" --check --reverse "$old" 2>/dev/null; then
			echo "Reverting the older version from $(git_repo log -1 --format='%h %s' "$rev")"
			module_apply "$module" --reverse "$old"
			rm -f "$old"
			return 0
		fi
	done
	rm -f "$old"
	return 1
}

for dir in patches/*/; do
	module=$(basename "$dir")
	for patch in "$dir"*.patch; do
		name="$module/$(basename "$patch")"

		if module_apply "$module" --check --reverse "$patch" 2>/dev/null; then
			echo "Already applied: $name"
			continue
		fi

		if ! module_apply "$module" --check "$patch" 2>/dev/null &&
		   ! revert_old_version "$module" "$patch"; then
			echo "ERROR: $name doesn't apply, these files have other changes:" >&2
			grep '^+++ b/' "$patch" | sed "s|^+++ b/|  $WORKSPACE/$module/|" >&2
			echo "Restore them with 'git -C $WORKSPACE/$module checkout -- <file>' and run again." >&2
			exit 1
		fi

		echo "Applying: $name"
		module_apply "$module" "$patch"
	done
done
