import struct
import time

import renderdoc as rd
import rdtest


# Where the demo's clears and copies write (d3d9_pixel_history.cpp), as (left, top, right, bottom),
# and whether they write the depth stencil too. 'Begin RenderPass' clears the render target, then
# the depth stencil in a second Clear.
CLEAR_RECTS = [(20, 20, 40, 40), (320, 20, 340, 40)]
# the viewport (50, 15, 40x30) and the scissor rect (55, 0, 400, 300)
CLEAR_VIEWPORT_SCISSOR = [(55, 15, 90, 45)]
WRITES = {
    'Clear Rects': (CLEAR_RECTS, False),
    'Clear Viewport Scissor': (CLEAR_VIEWPORT_SCISSOR, True),
    'ColorFill': ([(360, 20, 380, 40)], False),
    'StretchRect': ([(320, 20, 340, 40)], False),
    # 10x10 at (25, 25)
    'UpdateSurface': ([(25, 25, 35, 35)], False),
    # the whole of another level or face of the target's texture: never the target's pixels
    'Other Subresource Clear': ([], False),
    'Other Subresource Fill': ([], False),
}


# The stages the demo turns on in order after the first (which only rasterises), as pixel history
# does, and the flag for the first that leaves nothing at the pixel
STAGE_FLAGS = ['backfaceCulled', 'viewClipped', 'scissorClipped', 'sampleMasked', 'shaderDiscarded',
               'depthTestFailed', 'stencilTestFailed']
# flags D3D9 never sets
NEVER_FLAGS = ['depthClipped', 'depthBoundsFailed', 'predicationSkipped']

# What the demo's draws are made to do at these probes, as (marker, probe): the flag expected in
# each batch, None for passing. The batches are looked up by name, then as 'stencil' if their depth
# stencil has stencil, 'depth' if they have one, and '*'. The native run's counts have to agree, so
# that the draws test what they're meant to. A batch without the draw (most batches have only some
# of them) isn't checked.
DESIGNED = {
    ('Cull Front', (170, 160)): {'*': 'backfaceCulled'},
    ('Scissor Fail', (106, 248)): {'*': 'scissorClipped'},
    ('Background', (150, 250)): {'*': 'shaderDiscarded'},
    ('Background', (170, 140)): {'depth': 'depthTestFailed', '*': None},
    ('Simple Test', (170, 140)): {'depth': 'stencilTestFailed', '*': None},
    ('Simple Test', (170, 160)): {'depth': 'depthTestFailed', '*': None},
    ('Alpha Test FF', (26, 268)): {'*': 'shaderDiscarded'},
    ('Alpha Test FF', (26, 282)): {'*': None},
    ('Alpha Test', (46, 268)): {'*': 'shaderDiscarded'},
    ('Alpha Test', (46, 282)): {'*': None},
    ('Texkill ps_1_1', (66, 268)): {'*': 'shaderDiscarded'},
    ('Texkill ps_1_1', (66, 282)): {'*': None},
    ('Texkill ps_2_0', (86, 268)): {'*': 'shaderDiscarded'},
    ('Texkill ps_2_0', (86, 282)): {'*': None},
    # only with a depth stencil
    ('Two Sided Stencil', (106, 268)): {'stencil': 'stencilTestFailed', '*': None},
    ('Two Sided Stencil', (106, 282)): {'*': None},
    ('Clip Plane', (126, 268)): {'*': 'viewClipped'},
    ('Clip Plane', (126, 282)): {'*': None},
    # the sample mask does nothing on single sampled targets
    ('Sample Mask 0', (146, 268)): {'Multisampled': 'sampleMasked', '*': None},
    ('Sample Mask 0', (146, 282)): {'Multisampled': 'sampleMasked', '*': None},
    ('Sample Mask 5', (166, 268)): {'*': None},
}


# How the native run says each fragment did, and the flag for it
RESULT_FLAGS = {'passed': None, 'discarded': 'shaderDiscarded', 'depth': 'depthTestFailed',
                'stencil': 'stencilTestFailed'}

ALL_PASSED = {'*': None}

# the fragments of a draw listed at most, as on the other APIs
MAX_FRAGMENTS = 255

# The fragments the demo's draws with several at a probe are made to have there, as (primitive,
# result) in order, per batch. The native run has to agree. Primitives are counted in their
# instance. Past 255 fragments the 255th has the pixel after the draw, as on the other APIs.
DESIGNED_FRAGMENTS = {
    ('Depth Test', (275, 258)): {'depth': [(0, 'depth'), (1, 'passed'), (2, 'depth'), (3, 'passed'),
                                           (4, 'passed')],
                                 '*': [(p, 'passed') for p in range(5)]},
    ('Overflowing', (105, 50)): {'*': [(0, 'passed'), (1, 'passed'), (2, 'passed')]},
    ('Per-Fragment discarding', (60, 160)): {'*': [(0, 'passed'), (1, 'discarded')]},
    # the primitive upstream's shared test expects
    ('Simple Test', (330, 145)): {'*': [(3, 'passed')]},
    ('Blend Layers', (224, 30)): {'*': [(0, 'passed'), (2, 'passed'), (4, 'passed')]},
    # stencil EQUAL 1, incremented by each fragment whether it passes or not
    ('Stencil Layers', (240, 30)): {'stencil': [(0, 'stencil'), (2, 'passed'), (4, 'stencil')],
                                    '*': [(0, 'passed'), (2, 'passed'), (4, 'passed')]},
    ('Discard Layers', (256, 30)): {'*': [(0, 'passed'), (2, 'discarded'), (4, 'passed'), (6, 'discarded')]},
    ('Alpha Test Layers FF', (272, 30)): {'*': [(0, 'passed'), (2, 'discarded'), (4, 'passed')]},
    # triangle 3 is an odd one of the strip, facing forwards
    ('Folded Strip', (288, 30)): {'*': [(0, 'passed'), (3, 'passed')]},
    ('Instanced Layers', (304, 30)): {'*': [(0, 'passed')] * 4},
    ('Many Instances', (242, 54)): {'*': [(0, 'passed')] * 255},
    # upstream's shared draw, whose shader reads its instance data (zeros) so that D3D9 draws them all
    ('300 Instances', (60, 50)): {'*': [(0, 'passed')] * 255},
    # the topologies. The fan's triangle 1 is culled.
    ('Fan', (224, 70)): {'*': [(0, 'passed'), (2, 'passed')]},
    ('Line List', (240, 70)): {'*': [(0, 'passed'), (2, 'passed'), (3, 'passed')]},
    ('Line Strip', (256, 70)): {'*': [(0, 'passed'), (3, 'passed')]},
    ('Point List', (272, 70)): {'*': [(0, 'passed'), (2, 'passed'), (3, 'passed')]},
    ('Point Sprites', (288, 70)): {'*': [(0, 'passed'), (2, 'passed'), (3, 'passed')]},
    ('Indexed UP Layers', (304, 70)): {'*': [(0, 'passed'), (2, 'passed'), (4, 'passed')]},
    ('Instance Divisor', (320, 70)): {'*': [(0, 'passed')] * 6},
    ('Alpha Test Layers', (336, 70)): {'*': [(0, 'passed'), (2, 'discarded'), (4, 'passed')]},
    # the middle square covers two of the pixel's 4 samples but not its centre
    ('Partial Coverage', (320, 30)): {'Multisampled': [(0, 'passed'), (2, 'passed'), (4, 'passed')],
                                      '*': [(0, 'passed'), (4, 'passed')]},
}


def designed_for(per_batch, info):
    """What a DESIGNED entry expects of a batch."""
    for key in (info['name'], 'stencil' if info['stencil'] else None, 'depth' if info['depth'] else None):
        if key in per_batch:
            return per_batch[key]
    return per_batch['*']

# Debugging a fragment with its primitive gives what the shader output for it natively, with the
# alpha test off (D3D9_Pixel_History's F lines): its inputs are the fragment's, whatever it did. The
# debugged output is allowed this much relative to the value, at least 1, as D3D9_Shader_Debug_Zoo.
DEBUG_TOLERANCE = 1.0e-6


def stage_failure(stages):
    """The flag for the first stage that leaves nothing, None if the draw passes there."""
    for i, flag in enumerate(STAGE_FLAGS):
        if stages[i + 1] == 0:
            return flag
    return None


def float_of(bits: int):
    return struct.unpack('<f', struct.pack('<I', bits))[0]


def f32(v: float):
    return struct.unpack('<f', struct.pack('<f', v))[0]


def unorm(c: int, bits: int):
    """A channel as RenderDoc decodes it: c / (2^bits - 1) rounded to float32."""
    return f32(c / float((1 << bits) - 1))


def half(v: int):
    return struct.unpack('<e', struct.pack('<H', v))[0]


def decode(fmt: str, raw: str):
    """A pixel's bytes, in hex as stored, decoded as RenderDoc decodes the format (d3d9_pixel.cpp's
    DecodeTexel): the channels the format has, the others 0 and alpha 1."""
    b = bytes.fromhex(raw)
    u16 = [int.from_bytes(b[i:i + 2], 'little') for i in range(0, len(b) - 1, 2)]
    u32 = int.from_bytes(b[0:4], 'little') if len(b) >= 4 else 0
    fl = [struct.unpack('<f', b[i:i + 4])[0] for i in range(0, len(b) - 3, 4)]
    if fmt in ('A8R8G8B8', 'X8R8G8B8'):
        return [unorm(b[2], 8), unorm(b[1], 8), unorm(b[0], 8), unorm(b[3], 8) if fmt[0] == 'A' else 1.0]
    if fmt == 'R5G6B5':
        v = u16[0]
        return [unorm((v >> 11) & 31, 5), unorm((v >> 5) & 63, 6), unorm(v & 31, 5), 1.0]
    if fmt == 'X1R5G5B5':
        v = u16[0]
        return [unorm((v >> 10) & 31, 5), unorm((v >> 5) & 31, 5), unorm(v & 31, 5), 1.0]
    if fmt == 'A2R10G10B10':
        return [unorm((u32 >> 20) & 1023, 10), unorm((u32 >> 10) & 1023, 10), unorm(u32 & 1023, 10),
                unorm(u32 >> 30, 2)]
    if fmt == 'A2B10G10R10':
        return [unorm(u32 & 1023, 10), unorm((u32 >> 10) & 1023, 10), unorm((u32 >> 20) & 1023, 10),
                unorm(u32 >> 30, 2)]
    if fmt == 'A16B16G16R16':
        return [unorm(c, 16) for c in u16]
    if fmt == 'G16R16':
        return [unorm(u16[0], 16), unorm(u16[1], 16), 0.0, 1.0]
    if fmt == 'R16F':
        return [half(u16[0]), 0.0, 0.0, 1.0]
    if fmt == 'G16R16F':
        return [half(u16[0]), half(u16[1]), 0.0, 1.0]
    if fmt == 'A16B16G16R16F':
        return [half(c) for c in u16]
    if fmt == 'R32F':
        return [fl[0], 0.0, 0.0, 1.0]
    if fmt == 'G32R32F':
        return [fl[0], fl[1], 0.0, 1.0]
    if fmt == 'A32B32G32R32F':
        return fl
    # luminance is red, as RenderDoc describes the format
    if fmt == 'A8':
        return [0.0, 0.0, 0.0, unorm(b[0], 8)]
    if fmt == 'L8':
        return [unorm(b[0], 8), 0.0, 0.0, 1.0]
    if fmt == 'L16':
        return [unorm(u16[0], 16), 0.0, 0.0, 1.0]
    raise rdtest.TestFailureException(f"The test can't decode {fmt}")


def same_floats(a, b):
    """Bit for bit, so that NaNs compare."""
    return [struct.pack('<f', v) for v in a] == [struct.pack('<f', v) for v in b]


# The batches with D3D11_Pixel_History's draws, where upstream's shared checks (rdtest.Pixel_History)
# also run. They differ for D3D9 in what it can't do:
# - it can't tell a draw without pixel output from one with: unboundPS is never set, and there's no
#   "No Output Shader";
# - depth clipping can't be turned off, so "Simple Test", only depth clipped at (340, 145), isn't
#   listed there;
# - the stencil after each of a draw's fragments is known, not unknown (-2): it has to chain from
#   one fragment to the next instead.
SHARED_BATCHES = ['Basic', 'Colour Only']


class D3D9_Pixel_History(rdtest.D3D9_Test, rdtest.Pixel_History):
    demos_test_name = 'D3D9_Pixel_History'
    internal = False
    slow_test = True

    def get_capture(self):
        # the native run records every probe pixel after every event
        self.run_native()
        return super().get_capture()

    def read_reference(self):
        """The native run's records: per batch, the start, then one per event, in order. And each
        batch's targets."""
        batches = {}
        self.batch_info = {}
        fmt = None
        with open(self.demo_tmp_path('D3D9_Pixel_History_reference.txt')) as f:
            rec = None
            for line in f:
                parts = line.rstrip('\n').split('\t')
                if parts[0] == 'B':
                    fmt = parts[2]
                    self.batch_info[parts[1]] = {
                        'name': parts[1], 'format': fmt, 'depth': parts[3] if parts[3] != '-' else None,
                        'stencil': parts[3] in ('INTZ', 'D24S8'), 'samples': int(parts[4]),
                        'mip': int(parts[5]), 'slice': int(parts[6]), 'srgb': parts[7] == '1',
                    }
                elif parts[0] == 'E':
                    rec = {'marker': parts[2], 'kind': parts[3], 'depth_used': parts[4] == '1',
                           'probes': {}}
                    batches.setdefault(parts[1], []).append(rec)
                elif parts[0] == 'P':
                    x, y = int(parts[1]), int(parts[2])
                    probe = rec['probes'][(x, y)] = {
                        'covered': int(parts[3]),
                        'stages': [int(v) for v in parts[7].split(',')] if parts[7] != '-' else None,
                        'col': decode(fmt, parts[4]),
                        'depth': float_of(int(parts[5], 16)),
                        'stencil': int(parts[6]),
                        'frags': [],
                    }
                else:
                    probe['frags'].append({
                        'prim': int(parts[1]),
                        'result': parts[2],
                        # None when it can't be read (on multisampled targets)
                        'out': None if parts[3] == '-' else [float_of(int(v, 16)) for v in parts[3].split(',')],
                        'out_depth': float_of(int(parts[4], 16)),
                        'col': decode(fmt, parts[5]),
                        'depth': float_of(int(parts[6], 16)),
                        'stencil': int(parts[7]),
                        # None when texkill discarded it
                        'debug_out': None if parts[8] == '-' else [float_of(int(v, 16))
                                                                   for v in parts[8].split(',')],
                    })
        if not batches:
            raise rdtest.TestFailureException("The native run recorded nothing")
        return batches

    def batch_actions(self, batch: rd.ActionDescription):
        """The batch's events that aren't markers, in order, with the last marker set before each."""
        out = []
        marker = ['']

        def walk(actions):
            for a in actions:
                if a.flags & rd.ActionFlags.SetMarker:
                    marker[0] = a.customName
                    continue
                if a.flags & (rd.ActionFlags.PushMarker | rd.ActionFlags.PopMarker):
                    walk(a.children)
                    continue
                out.append((a, marker[0]))

        walk(batch.children)
        return out

    def expected_listed(self, kind: str, marker: str, nth_clear: int, rec, probe, depth_target: bool):
        """Whether the event at rec wrote the probe in the target: the native coverage for draws,
        the demo's rectangles for clears and copies."""
        x, y = probe
        if kind == 'draw':
            if depth_target and not rec['depth_used']:
                return False
            return rec['probes'][probe]['covered'] == 1
        if marker == 'Begin RenderPass':
            # the first clears the render target, the second the depth stencil
            return (nth_clear == 1) == depth_target
        rects, writes_depth = WRITES[marker]
        if depth_target and not writes_depth:
            return False
        return any(l <= x < r and t <= y < b for (l, t, r, b) in rects)

    def check_history(self, batch_name: str, events, target, depth_target: bool, has_depth: bool,
                      probe, until_eid: int, sub: rd.Subresource):
        """events: (eventId, kind, marker, nth clear of the marker, record before, record after)."""
        x, y = probe
        what = f"{batch_name} {'depth stencil' if depth_target else 'colour'} ({x}, {y})"

        modifs = self.controller.PixelHistory(target, x, y, sub, rd.CompType.Typeless)

        expected = [e for e in events if e[0] <= until_eid and
                    self.expected_listed(e[1], e[2], e[3], e[5], probe, depth_target)]
        # a draw's fragments are consecutive modifications of its event
        groups = []
        for m in modifs:
            if groups and groups[-1][0] == m.eventId:
                groups[-1][1].append(m)
            else:
                groups.append((m.eventId, [m]))
        got = [g[0] for g in groups]
        if got != [e[0] for e in expected]:
            raise rdtest.TestFailureException(f"{what}: listed {got}, expected "
                                              f"{[(e[0], e[2]) for e in expected]}")

        depth_diff = 0.0
        failures = {}
        split = 0
        # the draws to debug fragments of: those with several, and the designed ones
        to_debug = []
        for (_, mods), (eid, kind, marker, _, before, after) in zip(groups, expected):
            name = f"{what} event {eid} ({marker})"
            native_frags = after['probes'][probe]['frags'] if kind == 'draw' else []
            if not native_frags:
                # one modification: clears, copies, draws that reach no pixel shader there, and draws
                # to multisampled targets
                if len(mods) != 1:
                    raise rdtest.TestFailureException(f"{name}: {len(mods)} modifications, natively 1")
                fails = self.check_event(name, mods[0], kind, before, after, probe, depth_target, has_depth)
                depth_diff = max(depth_diff, fails[1])
                if kind == 'draw':
                    failures[fails[0] or 'passed'] = failures.get(fails[0] or 'passed', 0) + 1
                continue

            if len(mods) != len(native_frags):
                raise rdtest.TestFailureException(f"{name}: {len(mods)} fragments, natively "
                                                  f"{len(native_frags)}")
            if len(mods) > 1:
                split += 1
            if not depth_target and (len(mods) > 1 or (marker, probe) in DESIGNED_FRAGMENTS):
                to_debug.append((eid, marker, probe, mods, native_frags))
            # with one fragment, it's the draw, and fails as the draw's counts say
            if len(mods) == 1:
                failure = stage_failure(after['probes'][probe]['stages'])
                if RESULT_FLAGS[native_frags[0]['result']] != failure:
                    raise rdtest.TestFailureException(f"{name}: natively the one fragment "
                                                      f"{native_frags[0]['result']}, but the draw {failure}")
            prev = before['probes'][probe]
            for k, (m, f) in enumerate(zip(mods, native_frags)):
                fname = f"{name} fragment {k}"
                flag = RESULT_FLAGS[f['result']]
                failures[flag or 'passed'] = failures.get(flag or 'passed', 0) + 1
                got_flags = [fl for fl in STAGE_FLAGS + NEVER_FLAGS if getattr(m, fl)]
                if got_flags != ([flag] if flag else []):
                    raise rdtest.TestFailureException(f"{fname}: failed {got_flags}, natively {f['result']}")
                if m.fragIndex != k or m.primitiveID != f['prim'] or m.unboundPS or m.directShaderWrite:
                    raise rdtest.TestFailureException(
                        f"{fname}: fragment {m.fragIndex} primitive {m.primitiveID}, natively primitive "
                        f"{f['prim']} (unboundPS {m.unboundPS}, directShaderWrite {m.directShaderWrite})")

                # what the shader output, nothing when it discarded, unknown when it can't be read
                out = m.shaderOut
                if f['out'] is None and f['result'] != 'discarded':
                    if out.IsValid():
                        raise rdtest.TestFailureException(f"{fname}: has a shader output {list(out.col.floatValue)}, "
                                                          f"but it doesn't cover the pixel centre")
                elif f['result'] == 'discarded':
                    if (list(out.col.uintValue) != [0, 0, 0, 0] or out.depth != -1.0 or
                            out.stencil != -1):
                        raise rdtest.TestFailureException(f"{fname}: discarded, but its output is "
                                                          f"{list(out.col.floatValue)} {out.depth} {out.stencil}")
                else:
                    col = list(out.col.uintValue) if depth_target else list(out.col.floatValue)
                    if (col != [0, 0, 0, 0]) if depth_target else not same_floats(col, f['out']):
                        raise rdtest.TestFailureException(f"{fname}: shader output {col}, natively {f['out']}")
                    if has_depth:
                        # shaders don't output stencil: unknown (-2), or none (-1) without stencil bits
                        stencil = -1 if f['stencil'] == -1 else -2
                        if abs(out.depth - f['out_depth']) > 1.0e-7 or out.stencil != stencil:
                            raise rdtest.TestFailureException(
                                f"{fname}: shader output depth {out.depth} stencil {out.stencil}, natively "
                                f"{f['out_depth']}, and stencil {stencil}")
                        depth_diff = max(depth_diff, abs(out.depth - f['out_depth']))
                    elif out.depth != -1.0 or out.stencil != -1:
                        raise rdtest.TestFailureException(f"{fname}: shader output depth {out.depth} "
                                                          f"{out.stencil} with no depth stencil")

                # the pixel before it, the one before's after
                for label, val, native in (('before', m.preMod, prev), ('after', m.postMod, f)):
                    depth_diff = max(depth_diff, self.check_value(f"{fname} {label}", val, native, depth_target,
                                                                  has_depth))
                prev = f
            # the last fragment leaves what the draw did
            if not same_floats(prev['col'], after['probes'][probe]['col']) or \
                    prev['depth'] != after['probes'][probe]['depth']:
                raise rdtest.TestFailureException(f"{name}: natively, the last fragment's pixel isn't the draw's")

        return len(modifs), depth_diff, failures, split, to_debug

    def check_value(self, name: str, val: rd.ModificationValue, native, depth_target: bool, has_depth: bool):
        """A pixel's value against the native one: colour, and depth and stencil with a depth stencil.
        Returns the depth's difference."""
        if depth_target:
            if list(val.col.uintValue) != [0, 0, 0, 0]:
                raise rdtest.TestFailureException(f"{name}: a depth stencil's colour isn't 0")
        else:
            col = list(val.col.floatValue)
            if not same_floats(col, native['col']):
                raise rdtest.TestFailureException(f"{name}: colour is {col}, natively {native['col']}")
        if depth_target or has_depth:
            if abs(val.depth - native['depth']) > 1.0e-7 or val.stencil != native['stencil']:
                raise rdtest.TestFailureException(f"{name}: depth and stencil are {val.depth} {val.stencil}, "
                                                  f"natively {native['depth']} {native['stencil']}")
            return abs(val.depth - native['depth'])
        if val.depth != -1.0 or val.stencil != -1:
            raise rdtest.TestFailureException(f"{name}: depth and stencil are {val.depth} {val.stencil}, "
                                              f"expected none (-1)")
        return 0.0

    def check_event(self, name: str, m: rd.PixelModification, kind: str, before, after, probe,
                    depth_target: bool, has_depth: bool):
        """A modification that's a whole event. Returns why it failed (None if it passed) and the depth's
        difference."""
        depth_diff = 0.0
        if True:
            if m.directShaderWrite != (kind == 'copy'):
                raise rdtest.TestFailureException(f"{name}: directShaderWrite is {m.directShaderWrite}")
            # why a draw's fragments failed, from the native counts; clears and copies never fail
            failure = stage_failure(after['probes'][probe]['stages']) if kind == 'draw' else None
            got_flags = [f for f in STAGE_FLAGS + NEVER_FLAGS if getattr(m, f)]
            if got_flags != ([failure] if failure else []):
                raise rdtest.TestFailureException(f"{name}: failed {got_flags}, natively "
                                                  f"{failure or 'passed'} (samples with each stage on: "
                                                  f"{after['probes'][probe]['stages']})")
            if m.primitiveID != 0xFFFFFFFF or m.unboundPS or m.fragIndex != 0:
                raise rdtest.TestFailureException(f"{name}: primitive {m.primitiveID}, unboundPS {m.unboundPS}, "
                                                  f"fragment {m.fragIndex}")
            # a draw that reaches no pixel shader has no output
            if kind == 'draw' and m.shaderOut.IsValid():
                raise rdtest.TestFailureException(f"{name}: a draw that isn't split into fragments has a shader "
                                                  f"output")

            for label, val, rec in (('before', m.preMod, before), ('after', m.postMod, after)):
                native = rec['probes'][probe]
                if depth_target:
                    if list(val.col.uintValue) != [0, 0, 0, 0]:
                        raise rdtest.TestFailureException(f"{name}: a depth stencil's colour {label} isn't 0")
                else:
                    col = list(val.col.floatValue)
                    if not same_floats(col, native['col']):
                        raise rdtest.TestFailureException(f"{name}: colour {label} is {col}, natively "
                                                          f"{native['col']}")
                # a colour target's draws have the depth stencil's values, its clears and copies none
                if depth_target or (kind == 'draw' and has_depth):
                    depth_diff = max(depth_diff, abs(val.depth - native['depth']))
                    if abs(val.depth - native['depth']) > 1.0e-7 or val.stencil != native['stencil']:
                        raise rdtest.TestFailureException(
                            f"{name}: depth and stencil {label} are {val.depth} {val.stencil}, natively "
                            f"{native['depth']} {native['stencil']}")
                elif val.depth != -1.0 or val.stencil != -1:
                    raise rdtest.TestFailureException(f"{name}: depth and stencil {label} are {val.depth} "
                                                      f"{val.stencil}, expected none (-1)")

        return failure, depth_diff

    def debug_outputs(self, trace, variables):
        """The debugged pixel's outputs by register: oC# and oDepth, through the output signature."""
        refl = self.controller.GetPipelineState().GetShaderReflection(rd.ShaderStage.Pixel)
        ret = {}
        for i, sig in enumerate(refl.outputSignature):
            source = self.find_source_var(trace.sourceVars, i, rd.DebugVariableType.Variable)
            if source is None:
                raise rdtest.TestFailureException(f"The trace has no source variable for {sig.semanticIdxName}")
            value = self.evaluate_source_var(source, variables).value.f32v
            if sig.systemValue == rd.ShaderBuiltin.DepthOutput:
                ret['oDepth'] = [value[0]]
            else:
                ret[f'oC{sig.regIndex}'] = list(value[0:4])
        return ret

    def debug_fragment(self, name: str, x: int, y: int, primitive: int):
        """oC0 of the pixel debugged with a primitive, or with none (-1)."""
        inputs = rd.DebugPixelInputs()
        if primitive >= 0:
            inputs.primitive = primitive
        with self.debug_pixel(x, y, inputs) as debug:
            if debug.trace.debugger is None:
                raise rdtest.TestFailureException(f"{name}: couldn't be debugged")
            _, variables = self.process_trace(debug.trace)
            return self.debug_outputs(debug.trace, variables)['oC0']

    def check_debug(self, batch_name: str, to_debug):
        """Debugging each draw's fragments with their primitives, as the pixel history window does, gives
        what the shader output for that fragment natively: for each primitive the last fragment with it,
        which with instancing is the last instance's."""
        compared = 0
        exact = 0
        worst = 0.0
        kinds = {}
        skipped = {}
        for eid, marker, (x, y), mods, frags in to_debug:
            self.set_event(eid, True)
            refl = self.controller.GetPipelineState().GetShaderReflection(rd.ShaderStage.Pixel)
            if refl is None or not refl.debugInfo.debuggable:
                skipped[marker] = 'fixed function' if refl is None else refl.debugInfo.debugStatus
                continue

            last = {}
            repeats = {}
            for k, m in enumerate(mods):
                last[m.primitiveID] = k
                repeats[m.primitiveID] = repeats.get(m.primitiveID, 0) + 1
            for prim, k in sorted(last.items()):
                f = frags[k]
                name = f"{batch_name} '{marker}' ({x}, {y}) primitive {prim}"
                if len(mods) == MAX_FRAGMENTS and repeats[prim] > 1:
                    # the fragments listed are the first 255: the primitive's last instance, which
                    # debugging gives, may be past them, and natively isn't recorded
                    kinds['in instances past the 255th fragment, not compared'] = \
                        kinds.get('in instances past the 255th fragment, not compared', 0) + 1
                    continue
                got = self.debug_fragment(name, x, y, prim)
                if f['debug_out'] is None:
                    # texkill discarded it: natively there's nothing to compare with
                    kinds['discarded by texkill, not compared'] = kinds.get('discarded by texkill, not compared', 0) + 1
                    continue
                kind = {'passed': 'passed', 'depth': 'hidden by the depth test',
                        'stencil': 'failed the stencil test',
                        'discarded': 'rejected by the alpha test'}[f['result']]
                kinds[kind] = kinds.get(kind, 0) + 1
                for c in range(4):
                    compared += 1
                    native = f['debug_out'][c]
                    if struct.pack('<f', got[c]) == struct.pack('<f', native):
                        exact += 1
                        continue
                    diff = abs(got[c] - native) / max(1.0, abs(native))
                    worst = max(worst, diff)
                    if diff > DEBUG_TOLERANCE:
                        raise rdtest.TestFailureException(f"{name}: debugging gives oC0 {got}, natively the "
                                                          f"fragment output {f['debug_out']}")

            # a primitive that doesn't reach the pixel, or doesn't exist, is debugged as if none was chosen
            if marker == 'Fan':
                default = self.debug_fragment(f"{batch_name} 'Fan' ({x}, {y})", x, y, -1)
                for prim in (1, 99):
                    got = self.debug_fragment(f"{batch_name} 'Fan' ({x}, {y}) primitive {prim}", x, y, prim)
                    if got != default:
                        raise rdtest.TestFailureException(f"{batch_name} 'Fan': primitive {prim} doesn't reach "
                                                          f"({x}, {y}), but debugging it gives {got}, not what "
                                                          f"debugging with no primitive gives, {default}")
                kinds['not reaching the pixel, debugged as none chosen'] = 2

        rdtest.log.success(f"{batch_name}: debugging fragments with their primitives gives their outputs natively, "
                           f"{exact} of {compared} components bit for bit" +
                           (f", the others within {worst:.3g}" if exact < compared else "") + ": " +
                           ", ".join(f"{k} {v}" for k, v in sorted(kinds.items())))
        for marker, why in sorted(skipped.items()):
            rdtest.log.print(f"{batch_name}: '{marker}' isn't debugged: {why}")

    def check_samples(self, batch_name: str, events, colour, has_depth: bool, until_eid: int):
        """On a multisampled target a chosen sample only decides whether the sample mask removed a draw
        there, as on D3D11: 'Sample Mask 5' (0x5) at (166, 268) leaves samples 0 and 2 and masks 1 and 3.
        The values are resolved whatever the sample, and the resolved history (~0) lists what's natively
        written."""
        probe = (166, 268)
        eid = next(e[0] for e in events if e[2] == 'Sample Mask 5')
        resolved = None
        for sample in (0xFFFFFFFF, 0, 1, 2, 3):
            modifs = self.controller.PixelHistory(colour, probe[0], probe[1], rd.Subresource(0, 0, sample),
                                                  rd.CompType.Typeless)
            mods = [m for m in modifs if m.eventId == eid]
            if len(mods) != 1:
                raise rdtest.TestFailureException(f"{batch_name}: sample {sample:#x}: 'Sample Mask 5' has {len(mods)} "
                                                  f"modifications at {probe}")
            masked = sample in (1, 3)
            if mods[0].sampleMasked != masked:
                raise rdtest.TestFailureException(f"{batch_name}: sample {sample:#x}: 'Sample Mask 5' at {probe} is "
                                                  f"{'' if mods[0].sampleMasked else 'not '}masked")
            vals = [(list(m.preMod.col.floatValue), list(m.postMod.col.floatValue)) for m in modifs]
            if resolved is None:
                resolved = vals
                self.check_history(batch_name, events, colour, False, has_depth, probe, until_eid,
                                   rd.Subresource(0, 0, sample))
            elif vals != resolved:
                raise rdtest.TestFailureException(f"{batch_name}: sample {sample:#x}'s values at {probe} aren't the "
                                                  f"resolved ones")
        rdtest.log.success(f"{batch_name}: a chosen sample is masked where 'Sample Mask 5' leaves it out (1 and 3, "
                           f"not 0 and 2), with the resolved values")

    def check_designed(self, batch_name: str, events):
        """The native run's counts agree with what the demo's draws are made to do."""
        info = self.batch_info[batch_name]
        checked = 0
        for (marker, probe), per_batch in DESIGNED.items():
            expected = designed_for(per_batch, info)
            recs = [e[5] for e in events if e[1] == 'draw' and e[2] == marker]
            if not recs:
                # most batches have only some of the draws
                if batch_name in ('Basic', 'Colour Only'):
                    raise rdtest.TestFailureException(f"{batch_name}: no draw '{marker}'")
                continue
            checked += 1
            for rec in recs:
                stages = rec['probes'][probe]['stages']
                if stages[0] == 0 or stage_failure(stages) != expected:
                    raise rdtest.TestFailureException(
                        f"{batch_name}: natively, '{marker}' at {probe} leaves {stages} with each "
                        f"stage on, but it's made to give {expected or 'passed'}")

        for (marker, probe), per_batch in DESIGNED_FRAGMENTS.items():
            expected = designed_for(per_batch, info)
            recs = [e[5] for e in events if e[1] == 'draw' and e[2] == marker]
            if not recs:
                if batch_name in ('Basic', 'Colour Only'):
                    raise rdtest.TestFailureException(f"{batch_name}: no draw '{marker}'")
                continue
            checked += 1
            for rec in recs:
                got = [(f['prim'], f['result']) for f in rec['probes'][probe]['frags']]
                if got != expected:
                    raise rdtest.TestFailureException(
                        f"{batch_name}: natively, '{marker}' at {probe} has the fragments {got}, but it's "
                        f"made to have {expected}")
        return checked

    def check_events(self, events, modifs):
        """Upstream's shared check of a pixel's events, with D3D9's differences (SHARED_BATCHES)."""
        adjusted = []
        for e in events:
            if e.get('depth_clipped'):
                continue
            e = {k: v for k, v in e.items() if k != 'unboundPS'}
            if 'unknown_post_mod_stencil' in e:
                e['unknown_post_mod_stencil'] = False
            adjusted.append(e)
        super().check_events(adjusted, modifs)

    def check_modifs_consistent(self, modifs):
        """Upstream's shared check that each modification follows on from the one before, with the
        stencil known between a draw's fragments: it chains instead of being unknown (-2)."""
        has_stencil = self.has_stencil
        self.has_stencil = False
        try:
            super().check_modifs_consistent(modifs)
        finally:
            self.has_stencil = has_stencil
        if not has_stencil:
            return
        for m, n in zip(modifs, modifs[1:]):
            if m.eventId == n.eventId and (m.postMod.stencil < 0 or m.postMod.stencil != n.preMod.stencil):
                self.error(f"postmod stencil at EID {m.eventId} primitive {m.primitiveID}: {m.postMod.stencil} "
                           f"isn't known, or doesn't match the premod of primitive {n.primitiveID}: "
                           f"{n.preMod.stencil}")

    def check_shared(self):
        """Upstream's shared pixel history checks, as D3D11, D3D12, GL and Vulkan run them, on the
        batches with their draws."""
        self.eventCache = {}
        for a in self.controller.GetRootActions():
            self.populate_eventcache(a, '', [])
        self.errored = False
        self.is_secondary = False

        for name in SHARED_BATCHES:
            self.batch_base = self.find_action("Batch: " + name)
            start = time.time()
            with rdtest.log.auto_section(f"Upstream's shared checks: {name}"):
                self.batch_test(self.batch_base.eventId)
            if self.errored:
                raise rdtest.TestFailureException(f"{name}: upstream's shared pixel history checks failed")
            rdtest.log.success(f"{name}: upstream's shared pixel history checks pass, with D3D9's differences, "
                               f"in {time.time() - start:.1f}s")

    def check_d3d9_capture(self):
        self.check_api()

        if not self.controller.GetAPIProperties().pixelHistory:
            raise rdtest.TestFailureException("D3D9 doesn't say it has pixel history")

        reference = self.read_reference()

        self.check_shared()

        for batch_name, records in reference.items():
            batch = self.find_action("Batch: " + batch_name)
            if batch is None:
                raise rdtest.TestFailureException(f"No batch '{batch_name}'")

            actions = self.batch_actions(batch)
            if records[0]['kind'] != 'start' or len(actions) != len(records) - 1:
                raise rdtest.TestFailureException(f"{batch_name}: {len(actions)} events in the capture, "
                                                  f"{len(records) - 1} natively")

            events = []
            clears = {}
            for i, (a, marker) in enumerate(actions):
                rec = records[i + 1]
                if marker != rec['marker']:
                    raise rdtest.TestFailureException(f"{batch_name}: event {a.eventId} is after '{marker}', "
                                                      f"natively '{rec['marker']}'")
                nth = 0
                if rec['kind'] == 'clear':
                    clears[marker] = clears.get(marker, 0) + 1
                    nth = clears[marker] - 1
                events.append((a.eventId, rec['kind'], marker, nth, records[i], rec))

            designed = self.check_designed(batch_name, events)
            info = self.batch_info[batch_name]

            # the targets, as the last draw has them bound
            last = next(a for a, _ in reversed(actions) if a.flags & rd.ActionFlags.Drawcall)
            self.set_event(last.eventId, True)
            pipe = self.controller.GetPipelineState()
            colour_desc = pipe.GetOutputTargets()[0]
            colour = colour_desc.resource
            depth = pipe.GetDepthTarget().resource
            has_depth = depth != rd.ResourceId()
            # the level or face it's bound at
            sub = rd.Subresource(colour_desc.firstMip, colour_desc.firstSlice, 0)
            if (sub.mip, sub.slice) != (info['mip'], info['slice']) or has_depth != (info['depth'] is not None):
                raise rdtest.TestFailureException(f"{batch_name}: the colour target is bound at mip {sub.mip} slice "
                                                  f"{sub.slice}, depth {has_depth}, natively {info}")
            # the histories are of the events up to the batch's last
            last = actions[-1][0]
            self.set_event(last.eventId, True)

            targets = [(colour, False)]
            if has_depth:
                targets.append((depth, True))

            probes = list(records[0]['probes'].keys())
            start = time.time()
            listed = 0
            split = 0
            depth_diff = 0.0
            failures = {}
            to_debug = []
            for target, depth_target in targets:
                for probe in probes:
                    n, diff, fails, s, d = self.check_history(batch_name, events, target, depth_target,
                                                              has_depth, probe, last.eventId,
                                                              rd.Subresource(0, 0, 0) if depth_target else sub)
                    listed += n
                    split += s
                    to_debug += d
                    depth_diff = max(depth_diff, diff)
                    for k, v in fails.items():
                        failures[k] = failures.get(k, 0) + v
            elapsed = time.time() - start
            target_desc = (f"{info['format']}" + (f" mip {info['mip']}" if info['mip'] else '') +
                           (f" face {info['slice']}" if info['slice'] else '') +
                           (f" {info['samples']}x" if info['samples'] > 1 else '') +
                           (" sRGB writes" if info['srgb'] else '') +
                           (f" with {info['depth']}" if info['depth'] else ''))
            rdtest.log.success(f"{batch_name} ({target_desc}, {designed} designed draws): {len(targets) * len(probes)} "
                               f"pixel histories list {listed} modifications, each with the colour, depth and "
                               f"stencil the GPU had natively before and after it (depth within {depth_diff:.3g}), "
                               f"in {elapsed:.1f}s")
            rdtest.log.success(f"{batch_name}: {split} draws are split into the fragments they have natively, "
                               f"with their primitives and shader outputs")
            rdtest.log.success(f"{batch_name}: the draws and fragments listed failed as they did natively: " +
                               ", ".join(f"{k} {v}" for k, v in sorted(failures.items())))

            if info['samples'] == 1:
                start = time.time()
                self.check_debug(batch_name, to_debug)
                rdtest.log.print(f"{batch_name}: debugging took {time.time() - start:.1f}s")
            else:
                self.check_samples(batch_name, events, colour, has_depth, last.eventId)

            # only the events up to the current one
            simple = next((e for e in events if e[2] == 'Simple Test'), None)
            if simple is None:
                continue
            self.set_event(simple[0], True)
            for probe in [(110, 100), (170, 140), (60, 30)]:
                self.check_history(batch_name, events, colour, False, has_depth, probe, simple[0], sub)
            rdtest.log.success(f"{batch_name}: at 'Simple Test', only the events up to it are listed")
