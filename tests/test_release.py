import unittest

from scripts.publish import should_publish


class GameVersions(unittest.TestCase):
    def test_existing_version_is_unchanged_on_rebuild(self):
        self.assertFalse(should_publish("1.3.6", "1.3.6"))

    def test_first_release_and_deliberate_bump(self):
        self.assertTrue(should_publish(None, "1.0.0"))
        self.assertTrue(should_publish("1.9.9", "1.10.0"))

    def test_restore_feature_versions_when_first_adding_their_notes(self):
        for game, old, new in (("endfield", "1.7.2", "1.7.1"), ("wuwa", "1.3.6", "1.3.5")):
            self.assertTrue(should_publish(old, new, game=game, introducing_notes=True))
            with self.assertRaises(ValueError):
                should_publish(old, new, game=game)
            with self.assertRaises(ValueError):
                should_publish(old, new, game="arknights", introducing_notes=True)

    def test_reject_rollback_and_invalid_resource_versions(self):
        for old, new in (("2.0.0", "1.9.9"), (None, "01.2.3"), (None, "1.2.65536")):
            with self.subTest(version=new), self.assertRaises(ValueError):
                should_publish(old, new)
