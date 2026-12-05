"""Extract menu, HUD, sampler-label, and diagnostic translation coverage.

Run with --check for CI/offline validation or --template FILE for translators.
String identity stays in the English source; source references are review context.
"""
import argparse
import ast
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent
GAME = ROOT.parents[1]
C_STRING = r'"(?:[^"\\]|\\.)*"'
PRINTF = re.compile(r'%(?:%|[-+ #0]*\d*(?:\.\d+)?(?:hh|ll|[hljztL])?[diuoxXfFeEgGaAcsp])')

# These are pieces of canonical structured messages, not display strings. The
# complete templates below are matched at the UI boundary (never in game state).
PARTS = {
    ' / Slot ': '{0} / Slot {1}', ' - Station ': '{0} - Station {1}',
    ' - Plot ': '{0} - Plot {1}', 'Limitless repeats completed: ': 'Limitless repeats completed: {0}',
    'Invalid snapshot row at line ': 'Invalid snapshot row at line {0}.',
}


def collect():
    records = {}

    def add(text, path, offset=0, source=''):
        if not text or '\0' in text or not re.search('[A-Za-z]', PRINTF.sub('', text)):
            return
        text = PARTS.get(text, text).split('##')[0]
        if not text:
            return
        reference = f'{path.relative_to(GAME).as_posix()}:{source.count(chr(10), 0, offset) + 1}'
        records.setdefault(text, set()).add(reference)

    for path in sorted(GAME.rglob('*')):
        if path.suffix not in ('.hpp', '.cpp') or any(part in ('tests', 'examples', 'localization') for part in path.relative_to(GAME).parts):
            continue
        source = path.read_text(encoding='utf-8')
        for match in re.finditer(r'localization::(?:Translate|Label|Format|Printf|Message)\(\s*(' + C_STRING + ')', source):
            add(ast.literal_eval(match[1]), path, match.start(), source)
        # Conditional tooltips select display text at runtime. Keep both arms,
        # excluding quoted setting keys used in the condition itself.
        for match in re.finditer(r'localization::Translate\(([^;]+);', source):
            for literal in re.finditer(r'[?:]\s*(' + C_STRING + ')', match[1]):
                add(ast.literal_eval(literal[1]), path, match.start(1) + literal.start(), source)
        for match in re.finditer(r"\btr\('([^'\n]+)'", source):
            add(match[1], path, match.start(), source)
        for match in re.finditer(r'\.(?:label|tooltip|section|format)\s*=\s*(' + C_STRING + ')', source):
            add(ast.literal_eval(match[1]), path, match.start(), source)
        for match in re.finditer(r'shortcuts::Create\([^\n;]+\)', source):
            for literal in re.findall(C_STRING, match[0])[-2:]:
                add(ast.literal_eval(literal), path, match.start(), source)
        for match in re.finditer(r'\.labels\s*=\s*\{([^}]+)\}', source):
            for literal in re.finditer(C_STRING, match[1]):
                add(ast.literal_eval(literal[0]), path, match.start(1) + literal.start(), source)
        arrays = {'menu.hpp': 'pages|descriptions|sections', 'addon.cpp': 'labels',
                  'tracker.hpp': 'rules', 'tracker_model.hpp': 'kGroupLabels',
                  'ui_visibility.hpp': 'auto_hide_elements'}.get(path.name, '(?!)')
        for match in re.finditer(r'(?<![.\w])(?:' + arrays + r')\b[^;=\n]*=\s*\{(.*?)\};', source, re.S):
            for literal in re.finditer(C_STRING, match[1]):
                text = ast.literal_eval(literal[0])
                if not text.startswith('UiAutoHide'):
                    add(text, path, match.start(1) + literal.start(), source)
        if path.name == 'ui_visibility_elements.hpp':
            for match in re.finditer(r'\{\s*(' + C_STRING + r')\s*,', source):
                add(ast.literal_eval(match[1]), path, match.start(), source)
        # Dynamic feature reasons stay canonical in worker threads; the runtime
        # panel translates them. Include every literal reason, not only happy paths.
        for match in re.finditer(r'compatibility::(?:Set|Reject)\([^;]+;', source):
            for literal in re.finditer(C_STRING, match[0]):
                add(ast.literal_eval(literal[0]), path, match.start(), source)
        if path.parent.name == 'compatibility' and path.name != 'compatibility_dialog.hpp':
            for match in re.finditer(C_STRING, source):
                text = ast.literal_eval(match[0])
                if re.search('[A-Za-z] [A-Za-z]', text) and '.hpp' not in text and not text.startswith('Endfield compatibility:'):
                    if text in ('Feature dependencies must be valid and acyclic', '%04u-%02u-%02u %02u:%02u:%02u UTC'):
                        continue  # Compile-time invariant and language-neutral timestamp.
                    add(text, path, match.start(), source)
        if path.name == 'tracker_script.hpp':
            for match in re.finditer(r"'((?:[^'\\\n]|\\.)*)'", source):
                text = match[1]
                if re.search('[A-Z][a-z]', text) and not re.search(r'__|%|\\t', text):
                    add(text, path, match.start(), source)
        if path.name == 'tracker.hpp':
            for start, end in [('inline const char* FarmStatus', 'inline std::string CompletionLabel')]:
                offset = source.index(start)
                for match in re.finditer(C_STRING, source[offset:source.index(end, offset)]):
                    text = ast.literal_eval(match[0])
                    if text[:1].isupper():
                        add(text, path, offset + match.start(), source)
            for period in ('Daily', 'Weekly'):
                for state in ('Unknown', 'Skipped', 'Done', 'Pending', 'Not Due'):
                    add(period + ' ' + state, path, source.index('inline std::string CompletionLabel'), source)
        if path.name == 'tracker_format.hpp':
            for match in re.finditer(r'const char\* label\s*=([^;]+);', source):
                for literal in re.finditer(C_STRING, match[1]):
                    add(ast.literal_eval(literal[0]), path, match.start(), source)
        # Sampler/bridge parse errors can be displayed in the Activity Record panel.
        if path.name in ('tracker.hpp', 'tracker_model.hpp', 'ui_visibility.hpp'):
            for match in re.finditer(r'(?:\*?error|diagnostic)\s*=\s*(' + C_STRING + ')', source):
                add(ast.literal_eval(match[1]), path, match.start(), source)
    for pattern in json.loads((ROOT / 'messages.json').read_text(encoding='utf-8')):
        records.setdefault(pattern, set()).add('ui/localization/messages.json')
    return {key: sorted(values) for key, values in sorted(records.items())}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--template', type=Path)
    args = parser.parse_args()
    records = collect()
    if args.template:
        args.template.write_text(json.dumps({key: '' for key in records}, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
    elif args.check:
        chinese = json.loads((ROOT / 'zh-CN.json').read_text(encoding='utf-8'))
        missing = [key for key in records if not chinese.get(key)]
        if missing:
            raise SystemExit('Missing Chinese translations:\n' + '\n'.join(missing))
        for name, value in [('en.json', {key: key for key in records}), ('sources.generated.json', records)]:
            path = ROOT / name
            if not path.exists() or json.loads(path.read_text(encoding='utf-8')) != value:
                raise SystemExit(f'{name} is stale; run source_catalog.py')
        print(f'{len(records)} source messages covered by zh-CN; source references current.')
    else:
        for name, value in [('en.json', {key: key for key in records}), ('sources.generated.json', records)]:
            (ROOT / name).write_text(json.dumps(value, ensure_ascii=False, indent=2) + '\n', encoding='utf-8')
