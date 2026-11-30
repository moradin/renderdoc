# prints the native run's fragments for draws with more than one at a probe (or the markers given)
import struct
import sys

ref = sys.argv[1]
markers = sys.argv[2:]


def flt(h):
    return struct.unpack('<f', struct.pack('<I', int(h, 16)))[0]


batch = marker = kind = None
probe = None
rows = []
with open(ref) as f:
    for line in f:
        p = line.rstrip('\n').split('\t')
        if p[0] == 'E':
            batch, marker, kind = p[1], p[2], p[3]
        elif p[0] == 'P':
            probe = (int(p[1]), int(p[2]), p[7])
            rows.append([batch, marker, probe, []])
        elif p[0] == 'F':
            rows[-1][3].append(p[1:])

for batch, marker, probe, frags in rows:
    if (markers and marker in markers and frags) or (not markers and len(frags) > 1):
        print(f'{batch:12} {marker:24} ({probe[0]}, {probe[1]}) stages {probe[2]}: {len(frags)} fragments')
        for fr in frags[:6] + (['...'] if len(frags) > 8 else []) + (frags[-2:] if len(frags) > 8 else frags[6:]):
            if fr == '...':
                print('    ...')
                continue
            out = [round(flt(h), 4) for h in fr[2].split(',')]
            print(f'    prim {fr[0]:4} {fr[1]:9} out {out} {flt(fr[3]):.7g}  after {fr[4]} {flt(fr[5]):.7g} {fr[6]}')
