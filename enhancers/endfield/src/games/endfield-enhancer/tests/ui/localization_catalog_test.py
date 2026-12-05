"""Exercise translator input validation and primary settings coverage."""
import importlib.util
import json
from pathlib import Path
import re
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[2]
spec = importlib.util.spec_from_file_location('catalog_generator', ROOT / 'ui/localization/generate.py')
generator = importlib.util.module_from_spec(spec)
spec.loader.exec_module(generator)


class CatalogTests(unittest.TestCase):
    def test_visible_imgui_literals_are_marked(self):
        calls = r'Button|SmallButton|Checkbox|Text|TextWrapped|TextUnformatted|TextDisabled|SetTooltip|SetItemTooltip|TreeNode|TreeNodeEx|CollapsingHeader|BeginCombo|Selectable'
        for path in ROOT.rglob('*'):
            if path.suffix not in ('.hpp', '.cpp') or any(part in ('tests', 'examples', 'localization') for part in path.relative_to(ROOT).parts):
                continue
            for literal in re.findall(r'ImGui::(?:' + calls + r')\(\s*("(?:[^"\\]|\\.)*")', path.read_text(encoding='utf-8')):
                english = json.loads(literal)
                if english.startswith('##') or english == 'Language / EN / ZH' or english.startswith('Chinese font missing:'):
                    continue  # IDs and intentionally English font/language recovery UI.
                self.assertIsNone(re.search('[A-Za-z]', generator.FORMAT.sub('', english)), f'{path}: {english}')

    def test_sampler_empty_literals_do_not_turn_code_into_translation_keys(self):
        module_spec=importlib.util.spec_from_file_location('source_catalog',ROOT/'ui/localization/source_catalog.py')
        scanner=importlib.util.module_from_spec(module_spec);module_spec.loader.exec_module(scanner)
        records=scanner.collect()
        self.assertNotIn(' and name ~= nil and plainName ~= ',records)
        self.assertIn('Daily Activity',records)

    def test_settings_coverage(self):
        catalog = json.loads((generator.ROOT / 'zh-CN.json').read_text(encoding='utf-8'))
        source = (ROOT / 'addon.cpp').read_text(encoding='utf-8')
        for literal in re.findall(r'\.(?:label|tooltip)\s*=\s*("(?:[^"\\]|\\.)*")', source):
            english = json.loads(literal)
            if english:
                self.assertTrue(catalog.get(english), english)

    def test_invalid_catalogs(self):
        original = generator.ROOT
        with tempfile.TemporaryDirectory() as directory:
            generator.ROOT = Path(directory)
            try:
                (generator.ROOT / 'languages.json').write_text('{"zh-CN": "Chinese"}', encoding='utf-8')
                for contents in ['{"A":"B","A":"C"}', '{"Value: %d":"Value: %s"}',
                                 '{"A":"B###id"}', '{"A":42}', '{"A":"B\\u0000C"}',
                                 '{"Count {0}":"Count {1}"}', '{"Count {0}":"{0} {10}"}',
                                 '{"A":"<link=bad>A</link>"}']:
                    (generator.ROOT / 'zh-CN.json').write_text(contents, encoding='utf-8')
                    with self.assertRaises(ValueError):
                        generator.generate()
                (generator.ROOT / 'zh-CN.json').write_text('{"Missing":"","Value: %d":"数值：%d","{0} of {1}":"{1} 中的 {0}"}', encoding='utf-8')
                output = generator.generate()
                self.assertNotIn('Missing', output)
                self.assertTrue(output.isascii())
            finally:
                generator.ROOT = original


if __name__ == '__main__':
    unittest.main()
