# prints pixel histories of a D3D9_Pixel_History capture with every fragment's values
import os, sys, time
os.add_dll_directory(r"E:\Projects\renderdoc\x64\Development")
sys.path.insert(0, r"E:\Projects\renderdoc\x64\Development\py3module\pymodules")
import renderdoc as rd

FLAGS = ['backfaceCulled', 'viewClipped', 'scissorClipped', 'sampleMasked', 'shaderDiscarded',
         'depthTestFailed', 'stencilTestFailed', 'depthClipped', 'depthBoundsFailed', 'predicationSkipped']

rd.InitialiseReplay(rd.GlobalEnvironment(), [])
cap = rd.OpenCaptureFile()
cap.OpenFile(sys.argv[1], '', None)
r, c = cap.OpenCapture(rd.ReplayOptions(), None)

names = {}


def walk(actions, marker):
    for a in actions:
        if a.flags & rd.ActionFlags.SetMarker:
            marker[0] = a.customName
        names[a.eventId] = marker[0]
        walk(a.children, marker)


walk(c.GetRootActions(), [''])


def find(name):
    def w(actions):
        for a in actions:
            if a.customName == name:
                return a
            x = w(a.children)
            if x:
                return x
    return w(c.GetRootActions())


def col(v):
    return '(%s)' % ', '.join('%.4g' % f for f in v.col.floatValue)


def history(batch_name, probes, depth=False, brief=False):
    last = find('Batch: ' + batch_name)
    while last.children:
        last = last.children[-1]
    c.SetFrameEvent(last.eventId, True)
    pipe = c.GetPipelineState()
    tex = pipe.GetDepthTarget().resource if depth else pipe.GetOutputTargets()[0].resource
    for (x, y) in probes:
        t = time.time()
        h = c.PixelHistory(tex, x, y, rd.Subresource(0, 0, 0), rd.CompType.Typeless)
        el = time.time() - t
        print('\n%s %s (%d, %d): %d modifications in %.3fs' %
              (batch_name, 'depth stencil' if depth else 'colour', x, y, len(h), el))
        if brief:
            continue
        for m in h:
            flags = [f for f in FLAGS if getattr(m, f)]
            prim = '-' if m.primitiveID == 0xFFFFFFFF else str(m.primitiveID)
            print('  EID %-5d %-22s frag %d prim %s %s' % (m.eventId, names.get(m.eventId, ''), m.fragIndex, prim,
                                                          ', '.join(flags) or 'passed'))
            print('      pre %s %.7g %d  out %s %.7g %d  post %s %.7g %d' %
                  (col(m.preMod), m.preMod.depth, m.preMod.stencil, col(m.shaderOut), m.shaderOut.depth,
                   m.shaderOut.stencil, col(m.postMod), m.postMod.depth, m.postMod.stencil))


args = sys.argv[2:]
if args:
    batch = args[0]
    pts = [(int(args[i]), int(args[i + 1])) for i in range(1, len(args) - 1, 2)]
    history(batch, pts)
else:
    history('Basic', [(275, 258), (60, 160), (105, 50), (170, 140), (330, 145)])
    history('Basic', [(60, 50), (60, 130)], brief=True)
    history('Basic', [(275, 258)], depth=True)

c.Shutdown()
cap.Shutdown()
rd.ShutdownReplay()
