"""Check commit subjects and the scope of new branch-local work."""
import os
import re
import subprocess
import sys

BRANCHES = ("main", "arknights", "endfield", "silverpalace", "wuwa", "endfield-legacy")
SUBJECT = re.compile(
    r"(?:feat|fix|docs|style|refactor|perf|test|chore)"
    rf"\(({'|'.join(BRANCHES)})\): \S.*"
)


def git(*args):
    return subprocess.check_output(["git", *args], encoding="utf-8", errors="replace").splitlines()


def check(head, branch, before):
    local = set()
    if branch in BRANCHES:
        # A merge or fast-forward carries the existing commits with their original scopes.
        other_branches = [f"refs/remotes/origin/{name}" for name in BRANCHES if name != branch]
        boundaries = git("for-each-ref", "--format=%(objectname)", *other_branches)
        if before and subprocess.run(
            ["git", "rev-parse", "--verify", "--quiet", f"{before}^{{commit}}"],
            stdout=subprocess.DEVNULL,
        ).returncode == 0:
            boundaries.append(before)
        local.update(git("rev-list", "--no-merges", head, "--not", *boundaries))

    errors = []
    for line in git("log", "--format=%H %s", head):
        oid, _, title = line.partition(" ")
        match = SUBJECT.fullmatch(title)
        if not match:
            errors.append(f"{oid[:9]} {title} (expected type(branch): summary)")
        elif oid in local and match[1] != branch:
            errors.append(f"{oid[:9]} {title} (expected branch scope '{branch}')")
    return errors


if __name__ == "__main__":
    source = os.environ.get("CHECK_BRANCH")
    branch = source if source in BRANCHES else os.environ.get("CHECK_TARGET")
    errors = check(os.environ.get("CHECK_HEAD", "HEAD"), branch, os.environ.get("CHECK_BEFORE"))
    if errors:
        sys.exit("\n".join(errors))
