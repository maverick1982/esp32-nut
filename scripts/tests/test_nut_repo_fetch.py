"""Unit tests of scripts/nut_repo_fetch.py (US-160).

Run from the project root: python -m unittest discover -s scripts/tests -v
No network and no real git: a fake runner records the git commands.
"""
import contextlib
import io
import os
import stat
import subprocess
import sys
import tempfile
import unittest

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import nut_repo_fetch  # noqa: E402

COMMIT = "1c4ab78c615a7b2b8231bdb023d553abd64b541d"
COMMIT_FILE_TEXT = (
    COMMIT + "\n"
    "# Commit of networkupstools/nut that nut_repo/ must be on.\n"
    "# test_nut_table reads this first line (ADR 0011).\n"
)
MANUAL_CLONE = "git clone https://github.com/networkupstools/nut nut_repo"
MANUAL_CHECKOUT = "git -C nut_repo checkout " + COMMIT


class FakeGit:
    """Records the commands; `git init <target>` creates <target> as git would."""

    def __init__(self, fail_on=None, exit_code=128, error=None):
        self.commands = []
        self.fail_on = fail_on
        self.exit_code = exit_code
        self.error = error

    def __call__(self, cmd):
        self.commands.append(cmd)
        if self.error is not None:
            raise self.error
        subcommand = cmd[3] if cmd[1] == "-C" else cmd[1]
        if subcommand == "init":
            os.makedirs(os.path.join(cmd[-1], ".git"))
            with open(os.path.join(cmd[-1], ".git", "HEAD"), "w") as f:
                f.write(COMMIT + "\n")
        if subcommand == self.fail_on:
            return self.exit_code
        return 0


class PinnedCommitTest(unittest.TestCase):
    def test_first_word_of_the_first_line(self):
        self.assertEqual(nut_repo_fetch.pinned_commit(COMMIT_FILE_TEXT), COMMIT)

    def test_upper_case_hash_is_returned_in_lower_case(self):
        self.assertEqual(nut_repo_fetch.pinned_commit(COMMIT.upper() + "\n"), COMMIT)

    def test_short_hash_is_rejected(self):
        self.assertIsNone(nut_repo_fetch.pinned_commit(COMMIT[:39] + "\n"))

    def test_non_hex_hash_is_rejected(self):
        self.assertIsNone(nut_repo_fetch.pinned_commit("g" * 40 + "\n"))

    def test_empty_text_is_rejected(self):
        self.assertIsNone(nut_repo_fetch.pinned_commit(""))


class FetchCommandsTest(unittest.TestCase):
    def test_shallow_fetch_of_the_pinned_commit(self):
        target = os.path.join("x", "nut_repo-download")
        self.assertEqual(
            nut_repo_fetch.fetch_commands(COMMIT, target),
            [
                ["git", "init", "-q", target],
                ["git", "-C", target, "fetch", "-q", "--depth", "1",
                 "https://github.com/networkupstools/nut", COMMIT],
                ["git", "-C", target, "checkout", "-q", "FETCH_HEAD"],
            ],
        )


class LogTest(unittest.TestCase):
    # pio test runs the build silent: only stderr lines reach the console
    def test_default_log_writes_to_stderr(self):
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            nut_repo_fetch.log_stderr("[nut_repo] message")
        self.assertEqual(out.getvalue(), "")
        self.assertEqual(err.getvalue(), "[nut_repo] message\n")


class EnsureNutRepoTest(unittest.TestCase):
    def setUp(self):
        self._tmp = tempfile.TemporaryDirectory()
        self.project = self._tmp.name
        self.log = []
        self.repo = os.path.join(self.project, "nut_repo")
        self.partial = os.path.join(self.project, ".pio", "nut_repo-download")
        self.write_commit_file(COMMIT_FILE_TEXT)

    def tearDown(self):
        nut_repo_fetch.remove_tree(self.project)
        self._tmp.cleanup()

    def write_commit_file(self, text):
        with open(os.path.join(self.project, "nut_repo.commit"), "w") as f:
            f.write(text)

    def ensure(self, git):
        return nut_repo_fetch.ensure_nut_repo(self.project, run=git, log=self.log.append)

    def log_text(self):
        return "\n".join(self.log)

    def assert_nothing_left(self):
        self.assertFalse(os.path.lexists(self.repo))
        self.assertFalse(os.path.lexists(self.partial))

    def assert_manual_commands_logged(self):
        self.assertIn(MANUAL_CLONE, self.log_text())
        self.assertIn(MANUAL_CHECKOUT, self.log_text())

    def test_existing_folder_is_never_touched(self):
        os.makedirs(self.repo)
        git = FakeGit()
        self.assertTrue(self.ensure(git))
        self.assertEqual(git.commands, [])
        self.assertEqual(self.log, [])

    def test_existing_file_is_never_touched(self):
        with open(self.repo, "w") as f:
            f.write("gitdir: ../.git/modules/nut_repo\n")
        git = FakeGit()
        self.assertTrue(self.ensure(git))
        self.assertEqual(git.commands, [])
        self.assertEqual(self.log, [])

    def test_missing_repo_is_downloaded_at_the_pinned_commit(self):
        git = FakeGit()
        self.assertTrue(self.ensure(git))
        self.assertEqual(git.commands, nut_repo_fetch.fetch_commands(COMMIT, self.partial))
        self.assertTrue(os.path.isfile(os.path.join(self.repo, ".git", "HEAD")))
        self.assertFalse(os.path.lexists(self.partial))
        self.assertIn(COMMIT, self.log_text())

    def test_failed_fetch_leaves_nothing_and_logs_the_manual_commands(self):
        git = FakeGit(fail_on="fetch")
        self.assertFalse(self.ensure(git))
        self.assert_nothing_left()
        self.assert_manual_commands_logged()
        self.assertIn("exit 128", self.log_text())

    def test_missing_git_is_reported(self):
        git = FakeGit(error=FileNotFoundError("git"))
        self.assertFalse(self.ensure(git))
        self.assert_nothing_left()
        self.assertIn("git not found", self.log_text())
        self.assert_manual_commands_logged()

    def test_git_timeout_leaves_nothing(self):
        git = FakeGit(error=subprocess.TimeoutExpired(["git"], 600))
        self.assertFalse(self.ensure(git))
        self.assert_nothing_left()
        self.assertIn("timed out", self.log_text())

    def test_missing_commit_file_downloads_nothing(self):
        os.remove(os.path.join(self.project, "nut_repo.commit"))
        git = FakeGit()
        self.assertFalse(self.ensure(git))
        self.assertEqual(git.commands, [])
        self.assertIn("cannot read nut_repo.commit", self.log_text())

    def test_invalid_commit_downloads_nothing(self):
        self.write_commit_file("not-a-hash\n")
        git = FakeGit()
        self.assertFalse(self.ensure(git))
        self.assertEqual(git.commands, [])
        self.assert_nothing_left()
        self.assertIn("not a 40-character commit hash", self.log_text())

    def test_unusable_pio_folder_is_reported_without_raising(self):
        with open(os.path.join(self.project, ".pio"), "w") as f:
            f.write("a file where the .pio folder should be")
        git = FakeGit()
        self.assertFalse(self.ensure(git))
        self.assertEqual(git.commands, [])
        self.assertFalse(os.path.lexists(self.repo))
        self.assertIn("cannot prepare", self.log_text())
        self.assert_manual_commands_logged()

    def test_partial_download_left_by_a_previous_run_is_replaced(self):
        objects = os.path.join(self.partial, ".git", "objects")
        os.makedirs(objects)
        read_only = os.path.join(objects, "pack.idx")
        with open(read_only, "w") as f:
            f.write("old")
        os.chmod(read_only, stat.S_IREAD)
        git = FakeGit()
        self.assertTrue(self.ensure(git))
        self.assertFalse(os.path.lexists(os.path.join(self.repo, ".git", "objects", "pack.idx")))
        self.assertFalse(os.path.lexists(self.partial))


class RemoveTreeTest(unittest.TestCase):
    def test_links_are_removed_without_touching_their_target(self):
        with tempfile.TemporaryDirectory() as outside, tempfile.TemporaryDirectory() as parent:
            tree = os.path.join(parent, "tree")
            os.makedirs(tree)
            target = os.path.join(outside, "target.txt")
            with open(target, "w") as f:
                f.write("outside")
            os.chmod(target, stat.S_IREAD)
            try:
                os.symlink(target, os.path.join(tree, "link"))
                os.symlink(os.path.join(outside, "missing"), os.path.join(tree, "dangling"))
            except (OSError, NotImplementedError):
                os.chmod(target, stat.S_IWRITE | stat.S_IREAD)
                self.skipTest("symbolic links not allowed here")
            nut_repo_fetch.remove_tree(tree)
            self.assertFalse(os.path.lexists(tree))
            self.assertFalse(os.stat(target).st_mode & stat.S_IWRITE)
            os.chmod(target, stat.S_IWRITE | stat.S_IREAD)


if __name__ == "__main__":
    unittest.main()
