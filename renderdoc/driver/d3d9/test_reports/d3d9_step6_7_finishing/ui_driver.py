# run with: qrenderdoc.exe <capture.rdc> --ui-python ui_driver.py ; UI_DIR = command/status folder
# Commands: write UI_DIR\cmd.txt with one line; the script answers in UI_DIR\status.txt as "<n> <text>".
# Every call into the UI goes through the UI thread (InvokeOntoUIThread), since this script runs on
# its own thread. No real mouse or keyboard input is used.
#
#   marker <name>          go to the last event in the marker (or the marker's own event)
#   texview <x> <y> [depth] the texture viewer on the event's colour target (or depth target), at a pixel
#   history <x> <y> [depth|s=<sample>] a pixel history window, as the texture viewer's History button
#                          opens one, of the bound level or face (6.6), and for multisampled targets
#                          the sample given (all samples, ~0, by default)
#   eid <n>                go to event n, as the pixel history window does before debugging
#   debug <x> <y> <primitive>  Debug Pixel as the pixel history window does it, -1 for no primitive
#   goto <eid> <primitive>  "Go to primitive" as the pixel history window does it: the event, the
#                          mesh viewer, scrolled to the primitive's first vertex (6.7)
#   end                    the last shader viewer at its last step
#   watch <expr>           a watch in the last shader viewer
#   quit
import os, time, traceback, threading
import renderdoc as rd
import qrenderdoc as qrd

d = os.environ['UI_DIR']
seq = [0]
mqt = pyrenderdoc.Extensions().GetMiniQtHelper()
history_windows = []
viewers = []


def ui(fn):
    done = threading.Event()
    res = {}

    def call():
        try:
            res['ret'] = fn()
        except Exception:
            res['exc'] = traceback.format_exc()
        done.set()
    mqt.InvokeOntoUIThread(call)
    done.wait(120)
    if 'exc' in res:
        raise RuntimeError(res['exc'])
    return res.get('ret')


def replay(fn):
    res = {}

    def work(r):
        try:
            res['ret'] = fn(r)
        except Exception:
            res['exc'] = traceback.format_exc()
    pyrenderdoc.Replay().BlockInvoke(work)
    if 'exc' in res:
        raise RuntimeError(res['exc'])
    return res.get('ret')


def status(text):
    seq[0] += 1
    tmp = os.path.join(d, 'status.tmp')
    with open(tmp, 'w') as f:
        f.write('%d %s\n' % (seq[0], text))
    os.replace(tmp, os.path.join(d, 'status.txt'))


def find_action(name):
    # 'Batch: X|Marker' finds the marker inside that batch
    roots = pyrenderdoc.CurRootActions()
    if '|' in name:
        batch, name = name.split('|', 1)
        roots = [find_action(batch)]

    def walk(actions):
        for a in actions:
            if a.customName == name:
                return a
            r = walk(a.children)
            if r:
                return r
        return None
    return walk(roots)


def last_in(a):
    while a.children:
        a = a.children[-1]
    return a


def target(depth):
    ps = pyrenderdoc.CurPipelineState()
    return ps.GetDepthTarget().resource if depth else ps.GetOutputTargets()[0].resource


def target_sub(depth, sample):
    ps = pyrenderdoc.CurPipelineState()
    if depth:
        return rd.Subresource(0, 0, sample)
    t = ps.GetOutputTargets()[0]
    return rd.Subresource(t.firstMip, t.firstSlice, sample)


try:
    t0 = time.time()
    while not pyrenderdoc.IsCaptureLoaded() and time.time() - t0 < 120:
        time.sleep(0.25)
    time.sleep(2)
    status('loaded')
    cmdf = os.path.join(d, 'cmd.txt')
    while True:
        if not os.path.exists(cmdf):
            time.sleep(0.1)
            continue
        with open(cmdf) as f:
            cmd = f.read().strip()
        os.remove(cmdf)
        try:
            parts = cmd.split()
            if cmd.startswith('marker '):
                a = find_action(cmd.split(None, 1)[1])
                # a marker's next action, or a push marker's last event
                if a.children:
                    eid = last_in(a).eventId
                else:
                    flat = []

                    def flatten(actions):
                        for c in actions:
                            flat.append(c)
                            flatten(c.children)
                    flatten(pyrenderdoc.CurRootActions())
                    i = [c.eventId for c in flat].index(a.eventId)
                    eid = flat[i + 1].eventId if i + 1 < len(flat) else a.eventId
                ui(lambda: pyrenderdoc.SetEventID([], eid, eid))
                time.sleep(1.5)
                status('event %d' % pyrenderdoc.CurEvent())
            elif parts[0] == 'texview':
                x, y = int(parts[1]), int(parts[2])
                depth = len(parts) > 3

                def show():
                    pyrenderdoc.ShowTextureViewer()
                    tv = pyrenderdoc.GetTextureViewer()
                    tv.ViewTexture(target(depth), rd.CompType.Typeless, True)
                    tv.GotoLocation(x, y)
                    pyrenderdoc.RaiseDockWindow(tv.Widget())
                ui(show)
                time.sleep(2)
                status('texture viewer at %d, %d' % (x, y))
            elif parts[0] == 'history':
                # what TextureViewer::ShowPixelHistory does
                x, y = int(parts[1]), int(parts[2])
                depth = 'depth' in parts[3:]
                sample = 0xFFFFFFFF
                for a in parts[3:]:
                    if a.startswith('s='):
                        sample = int(a[2:])
                tex = ui(lambda: target(depth))
                sub = ui(lambda: target_sub(depth, sample))
                t = time.time()
                modifs = replay(lambda r: r.PixelHistory(tex, x, y, sub, rd.CompType.Typeless))
                elapsed = time.time() - t

                def show():
                    tv = pyrenderdoc.GetTextureViewer()
                    disp = rd.TextureDisplay()
                    disp.resourceId = tex
                    disp.typeCast = rd.CompType.Typeless
                    disp.rangeMin = 0.0
                    disp.rangeMax = 1.0
                    disp.subresource = sub
                    for w in history_windows:
                        w.Widget().close() if hasattr(w.Widget(), 'close') else None
                    hist = pyrenderdoc.ViewPixelHistory(tex, x, y, 0, disp)
                    pyrenderdoc.AddDockWindow(hist.Widget(), qrd.DockReference.TransientPopupArea, tv.Widget(), 0.3)
                    hist.SetHistory(modifs)
                    history_windows.append(hist)
                ui(show)
                time.sleep(2)
                status('history at %d, %d (mip %d slice %d sample %d): %d modifications %s in %.2fs, '
                       'shader outputs valid %s, sample masked %s' %
                       (x, y, sub.mip, sub.slice, sub.sample, len(modifs), [m.eventId for m in modifs][:12],
                        elapsed, [m.shaderOut.IsValid() for m in modifs][:12],
                        [m.sampleMasked for m in modifs][:12]))
            elif cmd == 'expand':
                # Expands the last pixel history's tree so each draw's fragments show. There's no
                # PySide2 here, so the tree is found with MiniQtHelper and QTreeView::expandAll is
                # called on it directly, in this process.
                def expand():
                    import ctypes
                    found = []

                    def walk(w):
                        if mqt.GetWidgetType(w) in ('RDTreeView', 'QTreeView'):
                            found.append(w)
                        for i in range(mqt.GetNumChildren(w)):
                            walk(mqt.GetChild(w, i))
                    walk(history_windows[-1].Widget())
                    qt = ctypes.WinDLL('Qt5Widgets.dll')
                    fn = getattr(qt, '?expandAll@QTreeView@@QEAAXXZ')
                    fn.argtypes = [ctypes.c_void_p]
                    fn.restype = None
                    ptrs = []
                    for w in found:
                        ptr = int(w.this) if hasattr(w, 'this') else int(w)
                        ptrs.append(hex(ptr))
                        fn(ptr)
                    return ptrs
                n = ui(expand)
                time.sleep(1)
                status('expanded %s' % n)
            elif parts[0] == 'eid':
                eid = int(parts[1])
                ui(lambda: pyrenderdoc.SetEventID([], eid, eid))
                time.sleep(1.5)
                status('event %d' % pyrenderdoc.CurEvent())
            elif parts[0] == 'goto':
                # PixelHistoryView::jumpToPrimitive
                eid, prim = int(parts[1]), int(parts[2])

                def go():
                    pyrenderdoc.SetEventID([], eid, eid)
                    pyrenderdoc.ShowMeshPreview()
                    viewer = pyrenderdoc.GetMeshPreview()
                    row = rd.VertexOffset(pyrenderdoc.CurPipelineState().GetPrimitiveTopology(), prim)
                    if row != 0xFFFFFFFF:
                        viewer.ScrollToRow(row)
                    pyrenderdoc.RaiseDockWindow(viewer.Widget())
                    return row
                row = ui(go)
                time.sleep(2)
                status('event %d primitive %d: mesh viewer at row %d' % (eid, prim, row))
            elif parts[0] == 'debug':
                # what PixelHistoryView::startDebug does for a fragment: DebugPixel at the current
                # event with the fragment's primitive (-1 for none), and a shader viewer on its trace
                x, y, prim = int(parts[1]), int(parts[2]), int(parts[3])
                eid = ui(lambda: pyrenderdoc.CurEvent())

                def dbg(r):
                    inputs = rd.DebugPixelInputs()
                    if prim >= 0:
                        inputs.primitive = prim
                    trace = r.DebugPixel(x, y, inputs)
                    if trace.debugger is None:
                        r.FreeTrace(trace)
                        return None
                    return trace
                trace = replay(dbg)
                if trace is None:
                    status('not debuggable')
                    continue

                def show():
                    ps = pyrenderdoc.CurPipelineState()
                    w = pyrenderdoc.DebugShader(ps.GetShaderReflection(rd.ShaderStage.Pixel),
                                                ps.GetGraphicsPipelineObject(), trace,
                                                'Pixel %d,%d @ %d' % (x, y, eid))
                    pyrenderdoc.AddDockWindow(w.Widget(), qrd.DockReference.MainToolArea, None)
                    viewers.append(w)
                ui(show)
                time.sleep(3)
                status('debugging %d, %d primitive %d at %d' % (x, y, prim, eid))
            elif cmd == 'end':
                ui(lambda: viewers[-1].SetCurrentStep(100000))
                time.sleep(1)
                status('step %d' % ui(lambda: viewers[-1].CurrentStep()))
            elif parts[0] == 'watch':
                ui(lambda: viewers[-1].AddWatch(parts[1]))
                time.sleep(1)
                status('watching ' + parts[1])
            elif cmd == 'quit':
                status('quit')
                break
            else:
                status('unknown ' + cmd)
        except Exception:
            status('EXC ' + traceback.format_exc().replace('\n', ' | '))
except Exception:
    status('EXC ' + traceback.format_exc().replace('\n', ' | '))
