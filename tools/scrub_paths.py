#!/usr/bin/env python3
"""Takes the build machine's folders out of source paths in a built file:
scrub_paths.py <file>... The C library comes prebuilt with the Retro68
toolchain, and its assertions name their source files by full path
("/home/<user>/Retro68/gcc/newlib/libc/stdlib/dtoa.c"); this leaves
"newlib/libc/stdlib/dtoa.c", padded with zero bytes to the same length,
so nothing else in the file moves."""
import re
import sys

PATH = re.compile(rb'/(?:home|Users)/[^\0/]+/[^\0]{1,240}?\0')

for path in sys.argv[1:]:
    d = bytearray(open(path, 'rb').read())
    n = 0
    for m in PATH.finditer(bytes(d)):
        s = m.group(0)[:-1]
        i = s.find(b'/newlib/')
        short = s[i + 1:] if i >= 0 else s.rsplit(b'/', 1)[-1]
        d[m.start():m.end() - 1] = short + bytes(len(s) - len(short))
        n += 1
    open(path, 'wb').write(d)
    print('%s: %d path%s scrubbed' % (path, n, '' if n == 1 else 's'))
