#!/usr/bin/env python3
"""Turn the JSON from extract_nki.py into data/index.tsv (the table compiled into the plugin).

    python3 make_index.py index.json.gz ../data/index.tsv

Lines:  B <bank folder>
        P <file> <name> <volume> <pitchbend st> <vel->vol> <A ms> <H ms> <D ms> <S> <R ms> <lp on> <lp cut> <lp res> <hp on> <hp cut>
        Z <lowkey> <highkey> <lowvel> <highvel> <root> <tune ratio> <vol> <pan> <byte offset> <bytes> <ch> <rate> <bits> <loop start> <loop len> <start> <end>
"""
import gzip, json, re, sys

FOLDERS = ['Bank-01', 'Bank-02', 'Bank-03', 'Bank-04', 'Bank-05', 'Bank-06', 'Bank-07', 'Bank-08 (USER)']


def g(x):
    return '%.6g' % x


def main():
    banks = json.load(gzip.open(sys.argv[1], 'rt'))
    out = []
    for bi, bank in enumerate(banks):
        out.append('B\t' + FOLDERS[bi])
        for e in bank:
            G = e['groups'][0]
            env = G['env'] or dict(attack=0, hold=0, decay=500, sustain=1, release=600)
            lp = [f for f in G['filters'] if (f.get('type') or '').startswith('lp')]
            hp = [f for f in e['fx'] if not f['bypass'] and f['kind'] == 'Filter' and (f['type'] or '').startswith('hp')]
            name = re.sub(r'^\d+\s*-\s*', '', e['file'][:-4]).strip()
            out.append('\t'.join(['P', e['file'], name, g(e['volume'] * G['volume']), g(G['pbRange'] * 12), g(G['velVol']),
                                  g(env['attack']), g(env.get('hold', 0)), g(env['decay']), g(env['sustain']), g(env['release']),
                                  '1' if lp else '0', g(float(lp[0]['p'].get('cutoff', 1))) if lp else '1',
                                  g(float(lp[0]['p'].get('resonance', 0))) if lp else '0',
                                  '1' if hp else '0', g(float(hp[0]['p'].get('cutoff', 0))) if hp else '0']))
            for z in e['zones']:
                L = z['loops'][0] if z['loops'] else None
                out.append('\t'.join(map(str, ['Z', z['lk'], z['hk'], z['lv'], z['hv'], z['root'],
                                               g(z['tune'] * (2 ** (G['tune'] / 12))), g(z['vol']), g(z['pan']),
                                               z['off'], z['bytes'], z['ch'], z['sr'], z['bits'],
                                               L['start'] if L else 0, L['len'] if L else 0, z['ss'], z['se']])))
    open(sys.argv[2], 'w').write('\n'.join(out) + '\n')


if __name__ == '__main__':
    main()
