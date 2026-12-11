import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch

from scripts import publish


class ReleaseNotes(unittest.TestCase):
    def test_current_versions_have_manual_notes(self):
        for manifest in Path("enhancers").glob("*/enhancer.json"):
            with self.subTest(game=manifest.parent.name):
                version = json.loads(manifest.read_text(encoding="utf-8"))["version"]
                publish.require_notes(publish.notes_path(manifest.parent.name, version))

    def test_missing_and_blank_notes_fail(self):
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp, "notes.md")
            with self.assertRaises(ValueError):
                publish.require_notes(path)
            path.write_text("   ", encoding="utf-8")
            with self.assertRaises(ValueError):
                publish.require_notes(path)

    def test_notes_only_edit_updates_matching_published_tag(self):
        path = publish.notes_path("endfield", "1.7.1")
        with patch.object(publish, "run", return_value=path.as_posix()):
            changes = list(publish.changed_notes("base", "head"))
        self.assertEqual(changes, [("endfield-v1.7.1", path)])
        with patch.object(publish, "run", side_effect=["endfield-v1.7.1", ""]) as run:
            publish.sync_published_notes(changes + [("endfield-v0.0.1", Path("older.md"))])
            self.assertEqual(run.call_count, 2)
            run.assert_called_with("gh", "release", "edit", "endfield-v1.7.1", "--notes-file", str(path))

    def test_publish_or_resume_uses_exact_version_file(self):
        info = {"name": "WuWa Enhancer", "version": "1.3.5"}
        notes = str(publish.notes_path("wuwa", "1.3.5"))
        with tempfile.TemporaryDirectory() as temp:
            assets = Path(temp, "wuwa")
            assets.mkdir()
            for suffix in [".addon64", "-notices.zip"]:
                (assets / ("wuwa-enhancer" + suffix)).touch()
            for draft in (False, True):
                with self.subTest(draft=draft), patch.object(publish.subprocess, "run") as view, patch.object(publish, "run") as run:
                    view.return_value.returncode = 0 if draft else 1
                    view.return_value.stdout = '{"isDraft":true,"targetCommitish":"head"}'
                    publish.publish("wuwa", info, "head", Path(temp))
                    calls = [call.args for call in run.call_args_list]
                    creates = [args for args in calls if args[2] == "create"]
                    self.assertEqual(len(creates), int(not draft))
                    self.assertEqual(calls[-1][-2:], ("--notes-file", notes))
                    if creates:
                        self.assertEqual(creates[0][-2:], ("--notes-file", notes))
