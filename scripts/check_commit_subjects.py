"""Validate conventional commit subjects using the affected subsystem or game."""
import os
import re
import subprocess
import sys

GAME_SCOPES = ("arknights", "endfield", "endfield-legacy", "silverpalace", "wuwa")
FOLDER_SCOPES = ("scripts", "external", "cmake", "shared", "tests")
FEATURE_SCOPES = ("ui", "release", "ci")
# Existing history used the integration branch as its shared scope.
LEGACY_MAIN_TIP = "0c8ec4700c9ac687443207c8c2f2251312db49ed"
SCOPES = (*GAME_SCOPES, *FOLDER_SCOPES, *FEATURE_SCOPES)
SUBJECT = re.compile(
    r"(?:feat|fix|docs|style|refactor|perf|test|chore)"
    rf"\(({'|'.join(SCOPES)})\): \S.*"
)


def check(head):
    history = subprocess.check_output(
        ["git", "log", "--no-merges", "--format=%H %s", head], encoding="utf-8"
    )
    legacy = set(subprocess.check_output(
        ["git", "rev-list", LEGACY_MAIN_TIP, "--grep=(main):"], text=True
    ).splitlines())
    errors = []
    for line in history.splitlines():
        oid, _, title = line.partition(" ")
        if oid not in legacy and not SUBJECT.fullmatch(title):
            errors.append(f"{oid} {title} (expected type(scope): summary)")
    return errors


if __name__ == "__main__":
    errors = check(os.environ.get("CHECK_HEAD", "HEAD"))
    if errors:
        sys.exit("\n".join(errors))
