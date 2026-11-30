# Debugs fragments of a D3D9_Pixel_History capture from their pixel history, as the pixel history
# window's "Debug Pixel" does (DebugPixelInputs.primitive), and prints each fragment's history entry
# next to what debugging it gives. Usage: debug_dump.py <capture>
import os, sys
os.add_dll_directory(r"E:\Projects\renderdoc\x64\Development")
sys.path.insert(0, r"E:\Projects\renderdoc\x64\Development\py3module\pymodules")
import renderdoc as rd

rd.InitialiseReplay(rd.GlobalEnvironment(), [])
cap = rd.OpenCaptureFile()
cap.OpenFile(sys.argv[1], '', None)
r, c = cap.OpenCapture(rd.ReplayOptions(), None)


def find(name, under=None):
    def w(actions):
        for a in actions:
            if a.customName == name:
                return a
            x = w(a.children)
            if x:
                return x
    return w(under.children if under else c.GetRootActions())


def next_draw(marker):
    """the first draw after a marker, in the Basic batch"""
    batch = find('Batch: Basic')
    flat = []

    def w(actions):
        for a in actions:
            flat.append(a)
            w(a.children)
    w(batch.children)
    i = next(i for i, a in enumerate(flat) if a.customName == marker)
    return next(a for a in flat[i + 1:] if a.flags & rd.ActionFlags.Drawcall)


def oc0(primitive):
    inputs = rd.DebugPixelInputs()
    if primitive is not None:
        inputs.primitive = primitive
    trace = c.DebugPixel(x, y, inputs)
    if trace.debugger is None:
        return 'not debuggable'
    vals = {}
    while True:
        states = c.ContinueDebug(trace.debugger)
        if not states:
            break
        for s in states:
            for ch in s.changes:
                vals[ch.after.name] = ch.after
    c.FreeTrace(trace)
    v = vals.get('oC0')
    return [round(f, 4) for f in v.value.f32v[0:4]] if v else 'no oC0'


FLAGS = ['shaderDiscarded', 'depthTestFailed', 'stencilTestFailed']
CASES = [
    ('Depth Test', 275, 258),
    ('Stencil Layers', 240, 30),
    ('Discard Layers', 256, 30),
    ('Alpha Test Layers', 336, 70),
    ('Instanced Layers', 304, 30),
    ('Instance Divisor', 320, 70),
    ('Point Sprites', 288, 70),
    ('Line Strip', 256, 70),
    ('Fan', 224, 70),
    ('Texkill ps_1_1', 66, 268),
]

for marker, x, y in CASES:
    draw = next_draw(marker)
    c.SetFrameEvent(draw.eventId, True)
    target = c.GetPipelineState().GetOutputTargets()[0].resource
    hist = [m for m in c.PixelHistory(target, x, y, rd.Subresource(0, 0, 0), rd.CompType.Typeless)
            if m.eventId == draw.eventId]
    print(f"{marker}, event {draw.eventId}, pixel ({x}, {y}): {len(hist)} fragments")
    for m in hist:
        flags = [f for f in FLAGS if getattr(m, f)] or ['passed']
        out = [round(f, 4) for f in m.shaderOut.col.floatValue]
        print(f"  fragment {m.fragIndex} primitive {m.primitiveID} {flags[0]}: history's shader output {out}")
    for prim in sorted(set(m.primitiveID for m in hist)):
        print(f"  Debug Pixel with primitive {prim}: oC0 {oc0(prim)}")
    if marker == 'Fan':
        for prim in (1, 99):
            print(f"  Debug Pixel with primitive {prim} (not at the pixel): oC0 {oc0(prim)}")
    print(f"  Debug Pixel with no primitive: oC0 {oc0(None)}")

c.Shutdown()
cap.Shutdown()
rd.ShutdownReplay()
