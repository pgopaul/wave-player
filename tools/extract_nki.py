#!/usr/bin/env python3
"""
Read every Kontakt 2-4.1 monolith .nki in a library folder and write a JSON index of
zones (key/velocity ranges, root, loops, byte offsets of the embedded WAV data),
envelopes, filters and effects.

    python3 extract_nki.py "<library root>" index.json.gz

The library root contains Bank-01 ... Bank-08 (USER). Nothing is copied out of the
.nki files: only the offsets of the audio inside them are recorded.
"""
import collections, gzip, json, os, re, struct, sys, zlib
import xml.etree.ElementTree as ET

BANKS = ['Bank-01', 'Bank-02', 'Bank-03', 'Bank-04', 'Bank-05', 'Bank-06', 'Bank-07', 'Bank-08 (USER)']
ZLIB_HDR = (0x01, 0x5e, 0x9c, 0xda)


def V(el):
    return {v.get('name'): v.get('value') for v in el.findall('V')} if el is not None else {}


def num(x, d=0.0):
    try:
        return float(x)
    except (TypeError, ValueError):
        return d


def wav_chunks(d, first):
    """Walk the RIFF/WAVE blocks stored back to back in the monolith."""
    wavs, o, last_end = [], first, first
    while 0 <= o < len(d) and d[o:o + 4] == b'RIFF':
        size = struct.unpack('<I', d[o + 4:o + 8])[0]
        q, info = o + 12, {}
        while q < o + 8 + size:
            cid, cs = d[q:q + 4], struct.unpack('<I', d[q + 4:q + 8])[0]
            if cid == b'fmt ':
                fm = struct.unpack('<HHIIHH', d[q + 8:q + 24])
                info.update(fmt=fm[0], ch=fm[1], sr=fm[2], bits=fm[5])
            elif cid == b'data':
                info.update(off=q + 8, bytes=cs)
            q += 8 + cs + (cs & 1)
        wavs.append(info)
        last_end = o + 8 + size
        k = d.find(b'RIFF', last_end, last_end + 400)
        o = k if k >= 0 else d.find(b'RIFF', last_end)
    return wavs, last_end


def find_xml(d, start):
    """The instrument definition is a zlib-compressed XML document after the samples."""
    for z in range(start, len(d) - 2):
        if d[z] == 0x78 and d[z + 1] in ZLIB_HDR:
            try:
                x = zlib.decompressobj().decompress(d[z:])
            except zlib.error:
                continue
            if len(x) > 500 and x.lstrip().startswith(b'<?xml'):
                return x
    tail = max(0, len(d) - 3_000_000)
    for m in reversed(list(re.finditer(rb'\x78[\x01\x5e\x9c\xda]', d[tail:]))):
        try:
            x = zlib.decompressobj().decompress(d[tail + m.start():])
        except zlib.error:
            continue
        if x.lstrip().startswith(b'<?xml') and b'K2_Container' in x[:300]:
            return x
    return None


def parse_patch(path):
    d = open(path, 'rb').read()
    first = d.find(b'RIFF')
    names = [x.decode('utf-16le') for x in re.findall(rb'(?:[\x20-\x7e]\x00){3,}', d[:first])]
    wav_names = [n for n in names if n.lower().endswith('.wav')]
    wavs, last_end = wav_chunks(d, first)
    xml = find_xml(d, last_end)
    if xml is None:
        return None
    t = ET.fromstring(xml)
    pp = V(t.find('Parameters'))
    prog = t.find('.//K2_Program/Parameters')
    progpar = V(prog) if prog is not None else pp
    entry = dict(file=os.path.basename(path), volume=num(progpar.get('volume', pp.get('volume', 1)), 1),
                 tune=num(progpar.get('tune', 0)), groups=[], zones=[], fx=[])

    for tag in ('ProgramInsertFX', 'ProgramSendFX'):
        for fx in t.iter(tag):
            for e in fx.findall('K2_Effect'):
                ev = V(e)
                for c in e:
                    if c.tag == 'V':
                        continue
                    entry['fx'].append(dict(where=tag, kind=c.tag, type=c.get('type'), bypass=ev.get('bypass') == 'yes',
                                            p={**V(c), '_out': ev.get('outLevel')}))

    for g in t.iter('K2_Group'):
        gp = V(g.find('Parameters'))
        G = dict(name=g.get('name'), volume=num(gp.get('volume'), 1), pan=num(gp.get('pan')), tune=num(gp.get('tune')),
                 keyTracking=gp.get('keyTracking') != 'no', reverse=gp.get('reverse') == 'yes',
                 releaseTrigger=gp.get('releaseTrigger') == 'yes', muted=gp.get('muted') == 'yes',
                 env=None, filters=[], velVol=0.0, pbRange=0.0, mods=[])
        for e in g.findall('GroupInsertFX/K2_Effect'):
            if V(e).get('bypass') == 'yes':
                continue
            for c in e:
                if c.tag != 'V':
                    G['filters'].append(dict(kind=c.tag, type=c.get('type'), p=V(c)))
        for im in g.findall('IntModulators/K2_IntMod'):
            if V(im).get('bypass') == 'yes':
                continue
            env, lfo = im.find('Envelope'), im.find('LFO')
            tg = [(V(x).get('target'), num(V(x).get('intensity')), V(x).get('flags')) for x in im.findall('Targets/Target')]
            kind = env.get('type') if env is not None else ('lfo:' + str(lfo.get('type')) if lfo is not None else 'other')
            if env is not None and any(x[0] == 'volume' for x in tg) and G['env'] is None:
                G['env'] = dict(type=env.get('type'), **{k: num(v) for k, v in V(env).items() if k != 'noteOffLessMode'})
            else:
                src = env if env is not None else (lfo if lfo is not None else im)
                G['mods'].append(dict(kind=kind, targets=tg, p=V(src)))
        for em in g.findall('ExtModulators/K2_ExtMod'):
            ev = V(em)
            if ev.get('bypass') == 'yes':
                continue
            for x in em.findall('Targets/Target'):
                tgt, it = V(x).get('target'), num(V(x).get('intensity'))
                if ev.get('source') == 'velocity' and tgt == 'volume':
                    G['velVol'] = it
                elif ev.get('source') == 'pitchBend' and tgt == 'pitch':
                    G['pbRange'] = it
                else:
                    G['mods'].append(dict(kind='ext:' + str(ev.get('source')), targets=[(tgt, it)], p={}))
        entry['groups'].append(G)

    for z in t.iter('K2_Zone'):
        zp, sp = V(z.find('Parameters')), V(z.find('Sample'))
        fname = sp.get('file_ex2') or sp.get('file') or ''
        idx = None
        for i, n in enumerate(wav_names):
            if fname.endswith(n) and (idx is None or len(n) > len(wav_names[idx])):
                idx = i
        if idx is None:
            continue
        loops = []
        for L in z.findall('Loops/Loop'):
            lv = V(L)
            if lv.get('mode') and lv.get('mode') not in ('no_loop', 'off'):
                loops.append(dict(start=int(num(lv.get('loopStart'))), len=int(num(lv.get('loopLength'))), mode=lv.get('mode'),
                                  alt=lv.get('alternatingLoop') == 'yes', xf=int(num(lv.get('xfadeLength'))),
                                  count=int(num(lv.get('loopCount')))))
        w = wavs[idx]
        entry['zones'].append(dict(
            g=int(z.get('groupIdx', 0)), lk=int(num(zp.get('lowKey'))), hk=int(num(zp.get('highKey'))),
            lv=int(num(zp.get('lowVelocity'), 1)), hv=int(num(zp.get('highVelocity'), 127)), root=int(num(zp.get('rootKey'))),
            vol=num(zp.get('zoneVolume'), 1), pan=num(zp.get('zonePan')), tune=num(zp.get('zoneTune'), 1),
            ss=int(num(zp.get('sampleStart'))), se=int(num(zp.get('sampleEnd'))),
            fk=(int(num(zp.get('fadeLowKey'))), int(num(zp.get('fadeHighKey')))),
            fv=(int(num(zp.get('fadeLowVelo'))), int(num(zp.get('fadeHighVelo')))),
            loops=loops, off=w['off'], bytes=w['bytes'], ch=w['ch'], sr=w['sr'], bits=w['bits'], fmt=w['fmt'],
            name=wav_names[idx]))
    return entry


def main():
    root, out = sys.argv[1], sys.argv[2]
    banks = []
    for b in BANKS:
        folder = os.path.join(root, b)
        files = sorted(f for f in os.listdir(folder) if f.lower().endswith('.nki'))
        patches = []
        for f in files:
            e = None
            for _ in range(4):          # network/USB drives sometimes return short reads
                e = parse_patch(os.path.join(folder, f))
                if e:
                    break
            if e is None:
                print('could not read', b, f, file=sys.stderr)
                continue
            patches.append(e)
        print(b, len(patches), 'patches')
        banks.append(patches)
    with gzip.open(out, 'wt') as fh:
        json.dump(banks, fh)


if __name__ == '__main__':
    main()
