"""Download the NUT sources into nut_repo/ when they are missing (US-160, #185).

Several native tests compare our tables with the upstream NUT sources (ADR 0003), at
the commit on the first line of nut_repo.commit (ADR 0011). When nut_repo/ is missing,
ensure_nut_repo() fetches only that commit (shallow) into .pio/nut_repo-download and
renames it to nut_repo/ once git succeeds, so a failed or interrupted download never
leaves a partial nut_repo/.

An existing nut_repo/ (folder, file, junction or link) is never touched, even on another
commit: test_nut_table reports that, and moving nut_repo is the nut_repo.commit procedure
(scripts/nut_line_map.py, US-143). Errors are logged with the manual commands, never
raised: the caller's build goes on.
"""
import os
import shutil
import stat
import subprocess
import sys

NUT_URL = "https://github.com/networkupstools/nut"
REPO_DIR = "nut_repo"
COMMIT_FILE = "nut_repo.commit"
PARTIAL_DIR = os.path.join(".pio", "nut_repo-download")
GIT_TIMEOUT_S = 600
HEX_DIGITS = "0123456789abcdef"


def pinned_commit(text):
    """First word of the first line, when it is a 40-character hex hash; else None."""
    words = text.split("\n", 1)[0].split()
    commit = words[0].lower() if words else ""
    if len(commit) == 40 and all(c in HEX_DIGITS for c in commit):
        return commit
    return None


def fetch_commands(commit, target):
    """git commands that check out only `commit` of NUT into `target`."""
    return [
        ["git", "init", "-q", target],
        ["git", "-C", target, "fetch", "-q", "--depth", "1", NUT_URL, commit],
        ["git", "-C", target, "checkout", "-q", "FETCH_HEAD"],
    ]


def manual_commands(commit):
    """The commands a contributor runs by hand (as in the README)."""
    return [
        "git clone %s %s" % (NUT_URL, REPO_DIR),
        "git -C %s checkout %s" % (REPO_DIR, commit),
    ]


def remove_tree(path):
    """shutil.rmtree that also removes the read-only files git writes on Windows.

    Links are removed as they are: chmod would follow them out of the tree.
    """
    if not os.path.lexists(path):
        return
    for root, _dirs, files in os.walk(path):
        for name in files:
            file_path = os.path.join(root, name)
            if not os.path.islink(file_path):
                os.chmod(file_path, stat.S_IWRITE | stat.S_IREAD)
    shutil.rmtree(path)


def log_stderr(message):
    """Default log: pio test runs the build silent and shows only its stderr lines."""
    print(message, file=sys.stderr, flush=True)


def run_git(cmd):
    """Runs a git command with its output visible; returns the exit code."""
    return subprocess.run(cmd, timeout=GIT_TIMEOUT_S).returncode


def _read_commit(project_dir):
    try:
        with open(os.path.join(project_dir, COMMIT_FILE), encoding="utf-8") as f:
            text = f.read()
    except OSError:
        return None, "cannot read %s" % COMMIT_FILE
    commit = pinned_commit(text)
    if commit is None:
        return None, "the first line of %s is not a 40-character commit hash" % COMMIT_FILE
    return commit, None


def _download(commit, partial, repo, run):
    """Fetches into `partial` and renames it to `repo`; returns an error or None."""
    try:
        remove_tree(partial)
        os.makedirs(os.path.dirname(partial), exist_ok=True)
    except OSError as e:
        return "cannot prepare %s: %s" % (PARTIAL_DIR, e)
    for cmd in fetch_commands(commit, partial):
        try:
            code = run(cmd)
        except FileNotFoundError:
            return "git not found in PATH"
        except subprocess.TimeoutExpired:
            return "git timed out after %d s" % GIT_TIMEOUT_S
        if code != 0:
            subcommand = cmd[3] if cmd[1] == "-C" else cmd[1]
            return "git %s failed (exit %d)" % (subcommand, code)
    try:
        os.rename(partial, repo)
    except OSError as e:
        return "cannot create %s: %s" % (REPO_DIR, e)
    return None


def _discard(partial):
    """Best-effort removal after a failure: the next download clears what is left."""
    try:
        remove_tree(partial)
    except OSError:
        pass


def ensure_nut_repo(project_dir, run=run_git, log=log_stderr):
    """Makes sure nut_repo/ exists; returns True when it is there at the end."""
    repo = os.path.join(project_dir, REPO_DIR)
    if os.path.lexists(repo):
        return True
    commit, error = _read_commit(project_dir)
    if error:
        log("[nut_repo] %s: %s/ not downloaded" % (error, REPO_DIR))
        return False
    log("[nut_repo] %s/ missing: downloading networkupstools/nut at %s (once, shallow fetch)"
        % (REPO_DIR, commit))
    partial = os.path.join(project_dir, PARTIAL_DIR)
    error = _download(commit, partial, repo, run)
    if error is None:
        log("[nut_repo] %s/ ready at %s" % (REPO_DIR, commit))
        return True
    _discard(partial)
    log("[nut_repo] download failed: %s. The build goes on; the nut_repo checks of "
        "test_nut_table fail until %s/ is there. Without network, run from the project root:"
        % (error, REPO_DIR))
    for command in manual_commands(commit):
        log("[nut_repo]   " + command)
    return False
