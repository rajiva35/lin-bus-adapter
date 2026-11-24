#!/usr/bin/env python3
"""Prüft, ob in den Anleitungen die Konsolenmeldungen der jeweiligen Sprache stehen (docs/LANGUAGE.md).

Deutsche Anleitungen (docs/*.md ohne .en, README.md, CONTRIBUTING.md) sollen die deutschen Texte aus lba_text_de.h zeigen, englische (*.en.md) die
englischen aus lba_text_en.h. Der Befehl selbst bleibt immer englisch. Gesucht werden Textstücke der Sprachtabellen, die sich zwischen den
Sprachen unterscheiden: im Fließtext ab 14 Zeichen und 2 Wörtern, in Code-Blöcken und Code-Spans ab 6 Zeichen (mit Leerzeichen, '=' oder ':').
docs/LANGUAGE.md zeigt absichtlich beide Sprachen und wird übersprungen. Rückgabe 1, wenn etwas gefunden wurde.
"""
import glob
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PH = re.compile(r'%(?:l|ll)?[0-9.]*[sdufxXc]|%%')
SKIP = {'docs/LANGUAGE.md', 'docs/LANGUAGE.en.md'}


def load(path):
    out = {}
    for line in open(os.path.join(ROOT, path), encoding='utf-8'):
        m = re.match(r'#define (LBA_T_\w+)\s+"(.*)"\s*$', line.rstrip('\n'))
        if m:
            out[m.group(1)] = m.group(2).replace('\\"', '"').replace('\\\\', '\\').replace('\\n', '\n').replace('\\t', '\t')
    return out


def fragments(src, other):
    """Textstücke (ohne Platzhalter) aus src, die in other desselben Eintrags nicht vorkommen."""
    long_f, short_f = {}, {}
    for key, text in src.items():
        o = other.get(key)
        if o is None or o == text:
            continue
        for part in PH.split(text):
            part = part.strip()
            if not part or part in o or part.lower() in ('on', 'off'):
                continue
            if len(part) >= 14 and len(part.split()) >= 2:
                long_f.setdefault(part, key)
            elif 6 <= len(part) < 14 and (' ' in part or '=' in part or ':' in part):
                short_f.setdefault(part, key)
    return long_f, short_f


def check(files, long_f, short_f, label):
    found = 0
    for rel in files:
        if rel in SKIP or not os.path.exists(os.path.join(ROOT, rel)):
            continue
        incode = False
        for no, line in enumerate(open(os.path.join(ROOT, rel), encoding='utf-8').read().split('\n'), 1):
            if line.strip().startswith('```'):
                incode = not incode
                continue
            spans = [line] if incode else re.findall(r'`([^`]+)`', line)
            for part, key in long_f.items():
                if part in line:
                    print(f'{rel}:{no}: {label}: {part!r} ({key})')
                    found += 1
            for part, key in short_f.items():
                if any(part in sp for sp in spans):
                    print(f'{rel}:{no}: {label}: {part!r} ({key})')
                    found += 1
    return found


def main():
    en = load('components/lba_text/include/lba_text_en.h')
    de = load('components/lba_text/include/lba_text_de.h')
    de_docs = sorted(os.path.relpath(f, ROOT) for f in glob.glob(os.path.join(ROOT, 'docs/*.md')) if not f.endswith('.en.md'))
    de_docs += [f for f in ('README.md', 'CONTRIBUTING.md') if os.path.exists(os.path.join(ROOT, f))]
    en_docs = sorted(os.path.relpath(f, ROOT) for f in glob.glob(os.path.join(ROOT, 'docs/*.en.md')))
    en_docs += [f for f in ('README.en.md', 'CONTRIBUTING.en.md') if os.path.exists(os.path.join(ROOT, f))]
    n = check(de_docs, *fragments(en, de), 'englische Konsolenmeldung in deutscher Anleitung')
    n += check(en_docs, *fragments(de, en), 'German console message in English guide')
    if n:
        print(f'check_doc_language: {n} Fund(e). Die Meldung aus der Sprachtabelle der Anleitung verwenden (docs/LANGUAGE.md).')
        return 1
    print('check_doc_language: ok')
    return 0


if __name__ == '__main__':
    sys.exit(main())
