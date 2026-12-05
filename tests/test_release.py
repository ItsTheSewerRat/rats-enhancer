import unittest

from scripts.publish import should_publish


class GameVersions(unittest.TestCase):
    def test_existing_version_is_unchanged_on_rebuild(self):
        self.assertFalse(should_publish("1.3.6", "1.3.6"))

    def test_first_release_and_deliberate_bump(self):
        self.assertTrue(should_publish(None, "1.0.0"))
        self.assertTrue(should_publish("1.9.9", "1.10.0"))

    def test_reject_rollback_and_invalid_resource_versions(self):
        for old, new in (("2.0.0", "1.9.9"), (None, "01.2.3"), (None, "1.2.65536")):
            with self.subTest(version=new), self.assertRaises(ValueError):
                should_publish(old, new)
