"""Exercise the real session commands with disposable clones, including on Windows."""

import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest


@unittest.skipUnless(shutil.which("git"), "Git is not installed")
class SyncTests(unittest.TestCase):
    def setUp(self):
        scratch = tempfile.TemporaryDirectory(prefix="motherland two writers ")
        self.addCleanup(scratch.cleanup)
        self.root = Path(scratch.name)
        self.author = self.root / "author"
        self.friend = self.root / "friend clone"
        self.remote = self.root / "shared.git"
        # Never inherit a parent's repository, global identity or push settings.
        self.env = {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}
        self.env.update(HOME=str(self.root), USERPROFILE=str(self.root),
                        XDG_CONFIG_HOME=str(self.root), GIT_CONFIG_NOSYSTEM="1",
                        GIT_ALLOW_PROTOCOL="file", GIT_TERMINAL_PROMPT="0",
                        GIT_AUTHOR_NAME="Test", GIT_AUTHOR_EMAIL="test@example.invalid",
                        GIT_COMMITTER_NAME="Test", GIT_COMMITTER_EMAIL="test@example.invalid")
        self.git(self.root, "init", "--bare", str(self.remote))
        self.git(self.remote, "symbolic-ref", "HEAD", "refs/heads/trunk")
        self.git(self.root, "init", str(self.author))
        self.git(self.author, "symbolic-ref", "HEAD", "refs/heads/trunk")
        self.git(self.author, "remote", "add", "origin", str(self.remote))
        (self.author / "tools").mkdir()
        for name in ("sync.sh", "sync.cmd"):
            shutil.copyfile(Path(__file__).with_name(name), self.author / "tools" / name)
        (self.author / "CMakeLists.txt").write_text("# test\n")
        (self.author / ".gitignore").write_text("local-only\n")
        self.publish("first")
        self.git(self.root, "clone", str(self.remote), str(self.friend))
        self.start = self.head()

    def git(self, folder, *args):
        return subprocess.check_output(["git", *args], cwd=folder, env=self.env,
                                       stderr=subprocess.STDOUT, text=True, timeout=30).strip()

    def publish(self, text):
        (self.author / "game").write_text(text)
        self.git(self.author, "add", ".")
        self.git(self.author, "commit", "-m", "update")
        self.git(self.author, "push", "origin", "trunk")
        return self.git(self.author, "rev-parse", "HEAD")

    def head(self):
        return self.git(self.friend, "rev-parse", "HEAD")

    def sync(self, mode, expected):
        cmd = ([str(self.friend / "tools" / "sync.cmd")] if os.name == "nt"
               else ["sh", str(self.friend / "tools" / "sync.sh")])
        result = subprocess.run([*cmd, mode], cwd=self.friend / "tools", env=self.env,
                                stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                                text=True, timeout=45)
        self.assertEqual(result.returncode, expected, result.stdout)
        self.assertIn({0: "CURRENT", 2: "REVIEW", 3: "UNVERIFIED"}[expected], result.stdout)
        return result.stdout

    def test_current_then_check_then_fast_forward(self):
        self.assertIn("origin/trunk", self.sync("start", 0))
        target = self.publish("new")
        self.sync("check", 2)
        self.assertEqual(self.head(), self.start)
        self.assertEqual((self.friend / "game").read_text(), "first")
        self.sync("start", 0)
        self.assertEqual(self.head(), target)
        self.assertEqual((self.friend / "game").read_text(), "new")

    def test_dirty_index_and_files_survive(self):
        self.publish("incoming")
        work = self.friend / "game"
        work.write_text("staged")
        self.git(self.friend, "add", "game")
        work.write_text("pending")
        self.sync("start", 2)
        self.assertEqual(self.head(), self.start)
        self.assertEqual(self.git(self.friend, "show", ":game"), "staged")
        self.assertEqual(work.read_text(), "pending")
        self.assertEqual(self.git(self.friend, "stash", "list"), "")

    def test_untracked_alone_stops_update(self):
        self.publish("incoming")
        note = self.friend / "notes"
        note.write_text("local")
        self.sync("start", 2)
        self.assertEqual(self.head(), self.start)
        self.assertEqual(note.read_text(), "local")

    def test_ignored_file_cannot_be_overwritten(self):
        name = "local-only"
        (self.author / name).write_text("upstream")
        self.git(self.author, "add", "-f", name)
        self.publish("incoming")
        (self.friend / name).write_text("keep this")
        self.sync("start", 2)
        self.assertEqual((self.friend / name).read_text(), "keep this")
        self.assertEqual(self.head(), self.start)

    def test_same_branch_ahead_then_diverged(self):
        self.git(self.friend, "commit", "--allow-empty", "-m", "my change")
        ahead = self.head()
        self.assertIn("ahead", self.sync("start", 0))
        self.publish("theirs")
        self.sync("start", 2)
        self.assertEqual(self.head(), ahead)

    def test_unpublished_topic_detects_new_default_without_merging(self):
        self.git(self.friend, "checkout", "-b", "art/a")
        self.assertIn("local only", self.sync("start", 0))
        self.publish("main moved")
        self.sync("start", 2)
        self.assertEqual(self.head(), self.start)

    def test_topic_inheriting_default_tracking_is_never_retargeted(self):
        self.git(self.friend, "checkout", "-b", "art/sky", "--track", "origin/trunk")
        self.assertIn("base only", self.sync("start", 0))
        self.publish("new base")
        self.sync("start", 2)
        self.assertEqual(self.head(), self.start)
        self.assertEqual(self.git(self.friend, "config", "branch.art/sky.merge"), "refs/heads/trunk")

    def test_tracking_topic_and_new_base(self):
        self.git(self.friend, "checkout", "-b", "art/sea")
        self.git(self.friend, "push", "-u", "origin", "art/sea")
        self.git(self.author, "fetch", "origin")
        self.git(self.author, "checkout", "-b", "art/sea", "origin/art/sea")
        self.git(self.author, "commit", "--allow-empty", "-m", "art")
        self.git(self.author, "push", "origin", "art/sea")
        self.sync("start", 0)
        target = self.git(self.author, "rev-parse", "HEAD")
        self.assertEqual(self.head(), target)
        self.git(self.author, "checkout", "trunk")
        self.publish("updated base")
        self.sync("check", 2)
        self.assertEqual(self.head(), target)

    def test_detached_and_active_operations(self):
        self.publish("incoming")
        self.git(self.friend, "checkout", "--detach", self.start)
        self.sync("start", 2)
        self.git(self.friend, "checkout", "trunk")
        (self.friend / ".git" / "MERGE_HEAD").write_text(self.start + "\n")
        self.sync("start", 2)
        self.assertEqual(self.head(), self.start)

    def test_upstream_default_and_fork_branch_are_checked_separately(self):
        fork = self.root / "fork.git"
        self.git(self.root, "clone", "--bare", str(self.remote), str(fork))
        self.git(self.friend, "remote", "set-url", "origin", str(fork))
        self.git(self.friend, "remote", "add", "upstream", str(self.remote))
        self.sync("start", 0)
        self.publish("new upstream work")
        self.assertIn("upstream/trunk", self.sync("check", 2))
        self.assertEqual(self.head(), self.start)

    def test_remote_default_not_cached_origin_head(self):
        self.git(self.author, "checkout", "-b", "new-default")
        self.git(self.author, "commit", "--allow-empty", "-m", "new default only")
        self.git(self.author, "push", "origin", "new-default")
        self.git(self.remote, "symbolic-ref", "HEAD", "refs/heads/new-default")
        self.assertIn("origin/new-default", self.sync("start", 2))
        self.assertEqual(self.head(), self.start)

    def test_deleted_tracking_branch_is_not_current(self):
        self.git(self.friend, "checkout", "-b", "temporary")
        self.git(self.friend, "push", "-u", "origin", "temporary")
        self.git(self.author, "push", "origin", "--delete", "temporary")
        self.sync("check", 3)
        self.assertEqual(self.head(), self.start)

    def test_missing_remote_is_not_current(self):
        self.git(self.friend, "remote", "set-url", "origin", str(self.root / "absent"))
        self.sync("check", 3)
        self.git(self.friend, "remote", "remove", "origin")
        self.sync("start", 3)
        self.assertEqual(self.head(), self.start)


if __name__ == "__main__":
    unittest.main()
