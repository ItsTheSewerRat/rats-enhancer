"""Publish only game versions deliberately introduced by a push to main."""
import argparse
import json
from pathlib import Path
import re
import subprocess


def run(*args):
    return subprocess.check_output(args, text=True).strip()


def version_parts(version):
    if not isinstance(version, str) or not re.fullmatch(r"(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)", version, re.ASCII):
        raise ValueError(f"Invalid game version: {version!r}")
    parts = tuple(map(int, version.split(".")))
    if max(parts) > 65535:
        raise ValueError(f"Version exceeds the Windows resource limit: {version}")
    return parts


def should_publish(previous, current):
    current_parts = version_parts(current)
    if previous is None:
        return True
    previous_parts = version_parts(previous)
    if current_parts < previous_parts:
        raise ValueError(f"Game version decreased from {previous} to {current}")
    return current_parts != previous_parts


def release_plan(before, head):
    paths = run("git", "ls-tree", "-r", "--name-only", head, "enhancers").splitlines()
    has_base = before and before.strip("0")
    previous_paths = set(run("git", "ls-tree", "-r", "--name-only", before, "enhancers").splitlines()) if has_base else set()
    for path in paths:
        match = re.fullmatch(r"enhancers/([a-z0-9-]+)/enhancer\.json", path)
        if not match:
            continue
        game = match[1]
        info = json.loads(run("git", "show", f"{head}:{path}"))
        previous = json.loads(run("git", "show", f"{before}:{path}")).get("version") if path in previous_paths else None
        if should_publish(previous, info["version"]):
            yield game, info


def publish(game, info, head, directory, recovery=False):
    tag = f"{game}-v{info['version']}"
    files = [directory / game / f"{game}-enhancer{suffix}" for suffix in (".addon64", "-notices.zip")]
    if not all(path.is_file() for path in files):
        raise FileNotFoundError(f"Incomplete release package for {tag}")
    existing = subprocess.run(["gh", "release", "view", tag, "--json", "isDraft,targetCommitish"], capture_output=True, text=True)
    if existing.returncode == 0:
        state = json.loads(existing.stdout)
        if recovery and not state["isDraft"]:
            print(f"{tag} is already published")
            return
        if state["targetCommitish"] != head:
            raise RuntimeError(f"{tag} already belongs to a different commit")
        if not state["isDraft"]:
            print(f"{tag} is already published")
            return
    else:
        body = (f"{info['description']}\n\nReplace the previous edition of this addon in your ReShade installation. "
                "Keep one copy of the game addon installed.\n\n**Account risk:** ReShade loads this addon into the game process. "
                "Features may read or change game state or intercept game functions. Anti-cheat software can detect this, "
                "and using the addon can result in a warning or ban.")
        run("gh", "release", "create", tag, "--draft", "--target", head, "--title", f"{info['name']} {info['version']}", "--notes", body)
    run("gh", "release", "upload", tag, *(str(p) for p in files), "--clobber")
    run("gh", "release", "edit", tag, "--draft=false")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before", required=True)
    parser.add_argument("--head", required=True)
    parser.add_argument("--packages", type=Path, default=Path("build/packages"))
    parser.add_argument("--plan", action="store_true")
    args = parser.parse_args()
    releases = list(release_plan(args.before, args.head))
    for game, info in releases:
        print(f"{game}-v{info['version']}", flush=True)
        if not args.plan:
            publish(game, info, args.head, args.packages, recovery=not args.before)
    if not releases:
        print("No game version changed.")
