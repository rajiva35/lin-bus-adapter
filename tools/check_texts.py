#!/usr/bin/env python3
"""Prüft die Sprachdateien components/lba_text/include/lba_text_<code>.h (siehe docs/LANGUAGE.md).

Fehler (Exit-Code 1), wenn
  * eine Sprachdatei andere Makros hat als die Referenz lba_text_en.h (fehlend oder überzählig),
  * die printf-Platzhalter eines Makros nicht zur Referenz passen (Anzahl, Art, REIHENFOLGE: die Argumente im Code stehen fest),
  * ein Makro in keiner Quelldatei benutzt wird (tote Texte),
  * der Code ein LBA_T_-Makro benutzt, das nicht definiert ist,
  * in einem Text ein Zeilenumbruch ungleich zwischen den Sprachen steht (\\n am Anfang/Ende, wirkt auf die Ausgabeformatierung).
"""
import glob, os, re, sys

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
INC = os.path.join(ROOT, 'components', 'lba_text', 'include')
REF = 'en'

DEF = re.compile(r'^#define\s+LBA_T_([A-Z0-9_]+)\s+((?:"(?:[^"\\]|\\.)*"\s*)+)$')
LIT = re.compile(r'"((?:[^"\\]|\\.)*)"')
SPEC = re.compile(r'%[-+ #0]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:hh|h|ll|l|z|j|t|L)?[diouxXeEfFgGaAcspn%]')


def load(path):
    texts, errs = {}, []
    for n, line in enumerate(open(path, encoding='utf-8'), 1):
        line = line.rstrip('\n')
        if not line.startswith('#define LBA_T_'):
            continue
        m = DEF.match(line)
        if not m:
            errs.append(f'{os.path.basename(path)}:{n}: Zeile nicht lesbar (ein #define je Zeile, Stringliteral(e) dahinter)')
            continue
        if m.group(1) in texts:
            errs.append(f'{os.path.basename(path)}:{n}: LBA_T_{m.group(1)} doppelt definiert')
        texts[m.group(1)] = ''.join(LIT.findall(m.group(2)))
    return texts, errs


def specs(s):
    return [x for x in SPEC.findall(s) if x != '%%']


def edges(s):
    return (s.startswith('\\n'), s.endswith('\\n'))


def main():
    files = sorted(glob.glob(os.path.join(INC, 'lba_text_*.h')))
    langs = {os.path.basename(f)[len('lba_text_'):-2]: f for f in files}
    if REF not in langs:
        print(f'FEHLER: Referenzdatei lba_text_{REF}.h fehlt'); return 1
    errs = []
    tables = {}
    for code, f in langs.items():
        tables[code], e = load(f)
        errs += e
    ref = tables[REF]
    for code, t in tables.items():
        if code == REF:
            continue
        for k in sorted(set(ref) - set(t)):
            errs.append(f'lba_text_{code}.h: LBA_T_{k} fehlt (steht in lba_text_{REF}.h)')
        for k in sorted(set(t) - set(ref)):
            errs.append(f'lba_text_{code}.h: LBA_T_{k} steht nicht in lba_text_{REF}.h')
        for k in sorted(set(t) & set(ref)):
            if specs(t[k]) != specs(ref[k]):
                errs.append(f'lba_text_{code}.h: LBA_T_{k}: Platzhalter {specs(t[k])} passen nicht zu {REF}: {specs(ref[k])}')
            if edges(t[k]) != edges(ref[k]):
                errs.append(f'lba_text_{code}.h: LBA_T_{k}: Zeilenumbruch am Anfang/Ende anders als in {REF}')
    # Benutzung im Code
    used = set()
    for base in ('main', 'components'):
        for dp, _, fn in os.walk(os.path.join(ROOT, base)):
            if os.path.normpath(dp).startswith(os.path.normpath(INC)):
                continue
            for f in fn:
                if f.endswith(('.cpp', '.h', '.c')):
                    used |= set(re.findall(r'\bLBA_T_([A-Z0-9_]+)\b', open(os.path.join(dp, f), encoding='utf-8', errors='replace').read()))
    for k in sorted(used - set(ref)):
        errs.append(f'Code benutzt LBA_T_{k}, das in lba_text_{REF}.h nicht definiert ist')
    for k in sorted(set(ref) - used):
        errs.append(f'LBA_T_{k} wird im Code nicht benutzt (tote Text-Einträge entfernen)')
    if errs:
        print('\n'.join(errs)); print(f'\ncheck_texts: {len(errs)} Fehler'); return 1
    print(f'check_texts: ok ({len(ref)} Texte, Sprachen: {", ".join(sorted(langs))})')
    return 0


sys.exit(main())
