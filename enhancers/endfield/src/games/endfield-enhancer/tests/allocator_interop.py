"""Compare separately compiled allocator ABIs in an x64 VS/Clang shell."""
import argparse
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser()
parser.add_argument('renderer_header', type=Path)
parser.add_argument('--consumer', type=Path, default=Path(__file__).resolve().parents[6] / 'external/renodx/src/utils/platform.hpp')
parser.add_argument('--expect-mismatch', action='store_true')
args = parser.parse_args()
out = Path('build/endfield-enhancer-tests/allocator-' + ('baseline' if args.expect_mismatch else 'current')).resolve()
out.mkdir(parents=True, exist_ok=True)
fixture = Path(__file__).parent / 'fixtures/allocator_interop.cpp'
common = ['clang-cl', '/nologo', '/std:c++20', '/EHsc', '/O2', '/MT', '/DNOMINMAX', '/DWIN32=1']
with (out / 'build.log').open('w') as log:
    for name, header in [('producer', args.renderer_header), ('consumer', args.consumer)]:
        wrapper = out / (name + '.cpp')
        wrapper.write_text(('#define ALLOCATOR_PRODUCER\n' if name == 'producer' else '') +
                           f'#define PLATFORM_HEADER "{header.resolve().as_posix()}"\n' +
                           f'#include "{fixture.resolve().as_posix()}"\n')
        command = common + [str(wrapper), '/Fo' + str(out / (name + '.obj')),
                            '/Fe' + str(out / (name + ('.dll' if name == 'producer' else '.exe')))]
        if name == 'producer':
            command += ['/LD', '/link', '/IMPLIB:' + str(out / 'producer.lib')]
        else:
            command += ['/link', str(out / 'producer.lib')]
        subprocess.run(command, stdout=log, stderr=subprocess.STDOUT, check=True)
result = subprocess.run([str(out / 'consumer.exe')], capture_output=True, text=True, timeout=30)
(out / 'result.log').write_text(result.stdout + result.stderr)
print(result.stdout, end='')
if result.returncode != (1 if args.expect_mismatch else 0):
    raise SystemExit(f'Unexpected allocator test result: {result.returncode}')
