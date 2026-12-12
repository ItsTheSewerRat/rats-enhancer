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


def should_publish(previous, current, *, game=None, introducing_notes=False):
    current_parts = version_parts(current)
    if previous is None:
        return True
    previous_parts = version_parts(previous)
    if current_parts < previous_parts:
        # The collection migration assigned packaging-only numbers to these two games.
        if introducing_notes and (game, previous, current) in {
            ("endfield", "1.7.2", "1.7.1"),
            ("wuwa", "1.3.6", "1.3.5"),
        }:
            return True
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
        notes = notes_path(game, info["version"]).as_posix()
        if should_publish(previous, info["version"], game=game,
                          introducing_notes=notes in paths and notes not in previous_paths):
            yield game, info


def notes_path(game, version):
    version_parts(version)
    return Path("enhancers") / game / "releases" / f"{version}.md"


def require_notes(path):
    if not path.is_file() or not path.read_text(encoding="utf-8").strip():
        raise ValueError(f"Missing or empty release notes: {path}")
    return path


def changed_notes(before, head):
    if before and before.strip("0"):
        paths = run("git", "diff", "--name-only", "--diff-filter=AM", "--no-renames", before, head, "--", "enhancers")
    else:
        paths = run("git", "ls-tree", "-r", "--name-only", head, "enhancers")
    for path in paths.splitlines():
        match = re.fullmatch(r"enhancers/([a-z0-9-]+)/releases/(.+)\.md", path)
        if match:
            game, version = match.groups()
            yield f"{game}-v{version}", require_notes(notes_path(game, version))


def sync_published_notes(changes):
    if not changes:
        return
    published = set(run("gh", "api", "--paginate", "repos/{owner}/{repo}/releases?per_page=100",
                        "--jq", ".[] | select(.draft == false) | .tag_name").splitlines())
    for tag, path in changes:
        if tag in published:
            run("gh", "release", "edit", tag, "--notes-file", str(path))


def publish(game, info, head, directory, recovery=False):
    tag = f"{game}-v{info['version']}"
    notes = require_notes(notes_path(game, info["version"]))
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
        run("gh", "release", "create", tag, "--draft", "--target", head, "--title", f"{info['name']} {info['version']}",
            "--notes-file", str(notes))
    run("gh", "release", "upload", tag, *(str(p) for p in files), "--clobber")
    run("gh", "release", "edit", tag, "--draft=false", "--notes-file", str(notes))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--before", required=True)
    parser.add_argument("--head", required=True)
    parser.add_argument("--packages", type=Path, default=Path("build/packages"))
    parser.add_argument("--plan", action="store_true")
    args = parser.parse_args()
    if run("git", "rev-parse", "HEAD") != run("git", "rev-parse", args.head):
        parser.error("--head must be the checked-out release revision")
    releases = list(release_plan(args.before, args.head))
    changes = list(changed_notes(args.before, args.head))
    for game, info in releases:
        require_notes(notes_path(game, info["version"]))
    for game, info in releases:
        print(f"{game}-v{info['version']}", flush=True)
        if not args.plan:
            publish(game, info, args.head, args.packages, recovery=not args.before)
    if not args.plan:
        sync_published_notes(changes)
    if not releases:
        print("No game version changed.")
