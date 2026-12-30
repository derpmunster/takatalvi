#!/usr/bin/env python3
"""Would a Mac compile this? Asked on Linux, in half a minute.

    mac_types.py [PART OF A PATH ...]        needs clang-18, libc++-18-dev and a build folder made by CMake

On a Mac size_t and uint64_t are different types and the standard library is Clang's. This compiles every file of ours
that way without making anything. A Mac also takes a Strings.h of ours for the system's strings.h, so no header may be
called like one of the system's. It cannot see what macOS itself lacks, such as calls newer than the oldest system we
support.
"""
import json, re, shlex, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TYPES = Path('/usr/include/x86_64-linux-gnu/bits/types.h')


def namesakes(folders):
    """Our headers that a Mac, which does not tell capitals apart, finds where the system wants its own."""
    systems = {h.name.lower() for d in ('/usr/include', '/usr/include/x86_64-linux-gnu', '/usr/lib/llvm-18/include/c++/v1') for h in Path(d).iterdir()}
    systems |= {'notify.h', 'launch.h', 'sandbox.h', 'menu.h', 'form.h', 'panel.h', 'util.h', 'membership.h', 'mactypes.h', 'conditionalmacros.h', 'targetconditionals.h', 'availability.h'}
    return {f'{h.relative_to(ROOT)}: error: a Mac takes it for the system\'s {h.name.lower()}' for d in folders for h in Path(d).glob('*.h') if h.name.lower() in systems}


def main():
    jobs, folders = {}, set()
    for c in json.loads((ROOT / 'build/compile_commands.json').read_text()):
        path = Path(c['file'])
        if not path.is_relative_to(ROOT) or path.parts[len(ROOT.parts)] in ('build', 'third_party') or str(path) in jobs: continue
        if sys.argv[1:] and not any(a in str(path) for a in sys.argv[1:]): continue
        words = shlex.split(c['command'])
        out = words.index('-o')
        folders |= {w[2:] for w in words if w.startswith('-I') and Path(w[2:]).is_relative_to(ROOT) and '/build/' not in w}
        jobs[str(path)] = (c['directory'], [w for w in words[1:out] + words[out + 2:] if 'lto' not in w])
    with tempfile.TemporaryDirectory() as d:
        (Path(d) / 'bits').mkdir()
        (Path(d) / 'bits/types.h').write_text(re.sub(r'^typedef (un)?signed long int (__u?int64_t);', lambda m: f'typedef {m[1] or ""}signed long long int {m[2]};', TYPES.read_text(), flags=re.M))
        clang = ['clang++-18', '-stdlib=libc++', '-fsyntax-only', '-Wno-everything', f'-I{d}']
        with ThreadPoolExecutor() as pool:
            said = pool.map(lambda j: subprocess.run(clang + j[1], cwd=j[0], capture_output=True, text=True), jobs.values())
            wrong = {line for run in said if run.returncode for line in run.stderr.splitlines() if 'error:' in line} | namesakes(folders)
    print('\n'.join([*sorted(wrong), f'{len(jobs)} files, {len(wrong)} errors']))
    return bool(wrong)


if __name__ == '__main__': sys.exit(main())
