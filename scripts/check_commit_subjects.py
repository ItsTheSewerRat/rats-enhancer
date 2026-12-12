"""Validate conventional commit subjects using the affected subsystem or game."""
import os
import re
import subprocess
import sys

GAME_SCOPES = ("arknights", "endfield", "endfield-legacy", "silverpalace", "wuwa", "wuwa-cloud-test")
FOLDER_SCOPES = ("scripts", "enhancers", "external", "cmake", "shared", "tests")
FEATURE_SCOPES = ("ui", "hotkeys", "release", "ci")
SCOPES = (*GAME_SCOPES, *FOLDER_SCOPES, *FEATURE_SCOPES)
SUBJECT = re.compile(
    r"(?:feat|fix|docs|style|refactor|perf|test|chore)"
    rf"\(({'|'.join(SCOPES)})\): \S.*"
)


def check(head):
    history = subprocess.check_output(
        ["git", "log", "--no-merges", "--format=%H %s", head], encoding="utf-8"
    )
    errors = []
    for line in history.splitlines():
        oid, _, title = line.partition(" ")
        if not SUBJECT.fullmatch(title):
            errors.append(f"{oid} {title} (expected type(scope): summary)")
    return errors


if __name__ == "__main__":
    errors = check(os.environ.get("CHECK_HEAD", "HEAD"))
    if errors:
        sys.exit("\n".join(errors))
