# SPDX-License-Identifier: Apache-2.0
"""west apply-patches: apply the SDK patches in patches/ to the west projects."""

import argparse
import os
import subprocess
import sys
from pathlib import Path

from west.commands import WestCommand

# This repo, the manifest repository of the workspace
REPO = Path(__file__).resolve().parents[1]
PATCHES = REPO / 'patches'

DESCRIPTION = '''\
Apply the SDK patches in patches/<project>/*.patch to the west project of
the same name, e.g. patches/nrf/*.patch to the nrf project.

Safe to run repeatedly, build.sh runs it before every build:
- a patch that is already applied is skipped
- if an older version of a patch (from this repo's git history) is
  applied, it is reverted and the current version applied instead'''


class ApplyPatches(WestCommand):

    def __init__(self):
        super().__init__(
            'apply-patches',
            'apply the SDK patches in patches/',
            DESCRIPTION)

    def do_add_parser(self, parser_adder):
        return parser_adder.add_parser(
            self.name, help=self.help, description=self.description,
            formatter_class=argparse.RawDescriptionHelpFormatter)

    def do_run(self, args, unknown_args):
        # Check all the projects before patching any
        projects = [(self.project_path(d.name), d)
                    for d in sorted(PATCHES.iterdir()) if d.is_dir()]
        for project, patch_dir in projects:
            for patch in sorted(patch_dir.glob('*.patch')):
                apply_patch(project, patch)

    def project_path(self, name):
        try:
            project, = self.manifest.get_projects([name])
        except ValueError:
            fail(f'patches/{name}: the manifest has no project named {name}')
        path = Path(project.abspath)
        if not path.is_dir():
            fail(f'patches/{name}: {path} not found, run west update first')
        return path


def apply_patch(project, patch):
    name = patch.relative_to(PATCHES).as_posix()
    current = normalize(patch.read_bytes())

    if git_apply(project, current, '--check', '--reverse'):
        info(f'Already applied: {name}')
        return

    if (not git_apply(project, current, '--check') and
            not revert_old_version(project, patch)):
        files = [line[len(b'+++ b/'):].decode()
                 for line in current.splitlines() if line.startswith(b'+++ b/')]
        fail(f"{name} doesn't apply, these files have other changes:\n" +
             ''.join(f'  {project / f}\n' for f in files) +
             f"Restore them with 'git -C {project} checkout -- <file>' "
             'and run again.')

    info(f'Applying: {name}')
    if not git_apply(project, current, quiet=False):
        fail(f'{name}: git apply failed')


def revert_old_version(project, patch):
    """Revert an older version of the patch if one is applied.

    Returns False if none is."""
    path = patch.relative_to(REPO).as_posix()
    for rev in git_repo('log', '--format=%H', '--', path).split():
        show = git_repo_run('show', f'{rev}:{path}')
        if show.returncode:
            continue  # the patch was deleted in this revision
        old = normalize(show.stdout)
        if git_apply(project, old, '--check', '--reverse'):
            commit = git_repo('log', '-1', '--format=%h %s', rev).strip()
            info(f'Reverting the older version from {commit}')
            if not git_apply(project, old, '--reverse', quiet=False):
                fail(f'{path}: reverting the older version failed')
            return True
    return False


def normalize(patch):
    # With core.autocrlf (Git for Windows) the checked out patches have CRLF
    # line endings, which git apply would take as part of the patched lines.
    return patch.replace(b'\r\n', b'\n')


def git_apply(project, patch, *args, quiet=True):
    """git apply the patch (bytes) in the project. True if it succeeded."""
    out = subprocess.DEVNULL if quiet else None
    return subprocess.run(
        ['git', 'apply', '--whitespace=fix', *args], cwd=project, input=patch,
        stdout=out, stderr=out).returncode == 0


def git_repo_run(*args):
    # The repo belongs to the host user, while git runs as root in the
    # container. Git 2.37 ignores safe.directory given with -c, but doesn't
    # check ownership of an explicitly set GIT_DIR.
    env = dict(os.environ, GIT_DIR=str(REPO / '.git'))
    return subprocess.run(['git', *args], cwd=REPO, env=env,
                          stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)


def git_repo(*args):
    proc = git_repo_run(*args)
    if proc.returncode:
        fail(f"'git {' '.join(args)}' failed in {REPO}")
    return proc.stdout.decode('utf-8', 'replace')


def info(msg):
    print(msg, flush=True)


def fail(msg):
    print(f'ERROR: {msg}', file=sys.stderr, flush=True)
    sys.exit(1)
