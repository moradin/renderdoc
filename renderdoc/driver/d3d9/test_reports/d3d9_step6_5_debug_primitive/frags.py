# prints the native run's fragments of the draws 6.5 debugs, from D3D9_Pixel_History_reference.txt:
# primitive, result, shader output, pixel after it, and the output with the alpha test off
# ("debug", what debugging the fragment gives). Usage: frags.py <reference file>
import struct
import sys

PROBES = {
    'Fan': (224, 70), 'Line List': (240, 70), 'Line Strip': (256, 70), 'Point List': (272, 70),
    'Point Sprites': (288, 70), 'Indexed UP Layers': (304, 70), 'Instance Divisor': (320, 70),
    'Alpha Test Layers': (336, 70), 'Depth Test': (275, 258), 'Instanced Layers': (304, 30),
    'Discard Layers': (256, 30),
}


def f(h):
    return struct.unpack('<f', struct.pack('<I', int(h, 16)))[0]


batch = marker = None
want = None
for line in open(sys.argv[1]):
    parts = line.rstrip('\n').split('\t')
    if parts[0] == 'E':
        batch, marker, kind = parts[1], parts[2], parts[3]
        want = PROBES.get(marker) if kind == 'draw' else None
        cur = None
    elif parts[0] == 'P':
        cur = (int(parts[1]), int(parts[2]))
        if want and cur == want:
            print(f'{batch} / {marker} {cur}: covered {parts[3]} stages {parts[7]}')
    elif parts[0] == 'F' and want and cur == want:
        out = [round(f(v), 4) for v in parts[3].split(',')]
        dbg = parts[8] if parts[8] == '-' else [round(f(v), 4) for v in parts[8].split(',')]
        print(f'    prim {parts[1]} {parts[2]} out {out} after {parts[5]} st {parts[7]} debug {dbg}')
