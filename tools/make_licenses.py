#!/usr/bin/env python3
"""Collects the licenses of Mac#IRC and of the code built into it into
docs/LICENSES.txt, which the installer shows and installs as "License".

Built in, besides Mac#IRC itself (LICENSE: Mac#IRC, Wallops and the other
parts in the source):
  - Mbed TLS, under the Apache License 2.0 (its full text is included);
  - newlib, the C library: its general Red Hat notice, the University of
    California's (stdio and others), and David M. Gay's for the number
    conversions (dtoa, mprec, gdtoa-gethex);
  - Retro68's runtime, under the GCC Runtime Library Exception.

Usage: make_licenses.py   (run from the source folder)
"""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def read(*p):
    return open(os.path.join(ROOT, *p), encoding='utf-8').read().strip('\n')


def section(title, body):
    return '%s\n%s\n\n%s\n' % (title, '-' * len(title), body)


def apache():
    """The Apache License 2.0, from Mbed TLS's LICENSE (which also has the
    GPL, the other license Mbed TLS may be taken under)."""
    lines = read('mbedtls', 'LICENSE').split('\n')
    start = next(i for i, l in enumerate(lines) if l.strip() == 'Apache License')
    end = next(i for i, l in enumerate(lines) if l.startswith('=====') and i > start)
    return '\n'.join(l.rstrip() for l in lines[start:end]).strip('\n')


parts = [
    'Mac#IRC and the code from other projects built into it are covered by\n'
    'the licenses and notices below.\n',
    section('Mac#IRC', read('LICENSE')),
    section('newlib C library', read('tools', 'notices', 'newlib-redhat.txt')),
    section('newlib C library (University of California)',
            read('tools', 'notices', 'newlib-berkeley.txt')),
    section('newlib C library (number conversion, AT&T)',
            read('tools', 'notices', 'newlib-gay-att.txt')),
    section('newlib C library (number conversion, Lucent)',
            read('tools', 'notices', 'newlib-gay-lucent.txt')),
    section('Retro68 and GCC runtime',
            'Mac#IRC is built with Retro68 (https://github.com/autc04/Retro68).\n'
            'Its runtime library and the GCC runtime libraries are covered by the\n'
            'GCC Runtime Library Exception 3.1, which allows them in programs\n'
            'under any license.'),
    section('Apache License 2.0 (for Mbed TLS)', apache()),
]
text = '\n'.join(parts)
os.makedirs(os.path.join(ROOT, 'docs'), exist_ok=True)
with open(os.path.join(ROOT, 'docs', 'LICENSES.txt'), 'w') as f:
    f.write(text)
print('docs/LICENSES.txt: %d bytes, longest line %d' %
      (len(text), max(len(l) for l in text.split('\n'))))
