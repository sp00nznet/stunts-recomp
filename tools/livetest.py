"""livetest.py - check that real window input reaches the game.

Runs the built game in its normal window (not --headless) on a private,
invisible desktop with a unique name, and drives it with real WM_KEYDOWN /
WM_KEYUP messages posted to that window, the path a person's keyboard takes.
Frames come from the game's own framebuffer (--shot-at); the car's position
from STUNTS_TELEMETRY. Nothing appears on the real screens; muted.

    py -3 tools/livetest.py [--exe build/Release/stunts.exe] [--out C:/tmp/live]

Passes if the menus answer the keys and the car moves under a held Up arrow.
The copy question is answered from the game's own data (MISC.PRE), as every
scripted test here does; a player answers from the manual.
"""
import argparse, ctypes, ctypes.wintypes as W, os, re, subprocess, time

u32, k32 = ctypes.windll.user32, ctypes.windll.kernel32
u32.CreateDesktopW.restype = W.HANDLE
SC = {'ENTER': 0x1C, 'UP': 0x48, **{c: s for c, s in zip('QWERTYUIOP', range(0x10, 0x1A))},
      **{c: s for c, s in zip('ASDFGHJKL', range(0x1E, 0x27))}, **{c: s for c, s in zip('ZXCVBNM', range(0x2C, 0x33))}}
VK = {'ENTER': 0x0D, 'UP': 0x26}


class SI(ctypes.Structure):
    _fields_ = [('cb', W.DWORD), ('r', W.LPWSTR), ('desk', W.LPWSTR), ('t', W.LPWSTR)] + \
               [(f'd{i}', W.DWORD) for i in range(8)] + [('show', W.WORD), ('cb2', W.WORD),
               ('r2', ctypes.c_void_p), ('i', W.HANDLE), ('o', W.HANDLE), ('e', W.HANDLE)]


class PI(ctypes.Structure):
    _fields_ = [('hp', W.HANDLE), ('ht', W.HANDLE), ('pid', W.DWORD), ('tid', W.DWORD)]


def window_of(pid, desk):
    found = []
    cb = ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
    def f(h, _):
        p = W.DWORD(); u32.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid and u32.IsWindowVisible(h):
            found.append(h)
        return True
    u32.EnumDesktopWindows(W.HANDLE(desk), cb(f), 0)
    return found[0] if found else None


def key(h, name, down):
    vk = VK[name] if name in VK else ord(name)
    lp = 1 | SC[name] << 16 | (0xC0000000 if not down else 0)
    u32.PostMessageW(h, 0x0100 if down else 0x0101, vk, lp)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--exe', default='build/Release/stunts.exe')
    ap.add_argument('--out', default='C:/tmp/stunts-live')
    a = ap.parse_args()
    os.makedirs(a.out, exist_ok=True)
    name = f'stunts_live_{os.getpid()}'                       # unique per run
    desk = u32.CreateDesktopW(name, None, None, 0, 0x10000000, None)
    shots = ','.join(f'{t}:{a.out}/live{t}.bmp' for t in (40000, 60000, 80000))
    cmd = [os.path.abspath(a.exe), '--mute', '--seconds', '85', '--shot-at', shots, '--', '/sad']
    log = open(f'{a.out}/live.log', 'w')
    import msvcrt
    hl = msvcrt.get_osfhandle(log.fileno()); os.set_handle_inheritable(hl, True)
    si = SI(); si.cb = ctypes.sizeof(si); si.desk = name; si.d7 = 0x100; si.o = si.e = hl
    pi = PI()
    env = dict(os.environ, STUNTS_TELEMETRY='1')
    envb = ctypes.create_unicode_buffer(''.join(f'{k}={v}\0' for k, v in env.items()) + '\0')
    if not k32.CreateProcessW(None, ctypes.create_unicode_buffer(subprocess.list2cmdline(cmd)), None, None,
                              True, 0x400, envb, None, ctypes.byref(si), ctypes.byref(pi)):
        raise OSError(ctypes.GetLastError())
    t0 = time.time()
    h = None
    while h is None and time.time() - t0 < 20:
        time.sleep(0.2); h = window_of(pi.pid, desk)
    # Enter skips the title; Enter on Let's Drive; the answer; then hold Up.
    script = [(14, 'ENTER'), (46, 'ENTER')] + [(51 + i * 0.4, c) for i, c in enumerate('PREVIEWING')] + [(56, 'ENTER')]
    for t, k in script:
        while time.time() - t0 < t: time.sleep(0.05)
        key(h, k, True); time.sleep(0.12); key(h, k, False)
    while time.time() - t0 < 62: time.sleep(0.05)
    while time.time() - t0 < 78:                                # held: the keyboard's autorepeat
        key(h, 'UP', True); time.sleep(0.05)
    key(h, 'UP', False)
    while time.time() - t0 < 90 and k32.WaitForSingleObject(pi.hp, 200): pass
    subprocess.run(['taskkill', '/F', '/T', '/PID', str(pi.pid)], capture_output=True)   # by PID only
    u32.CloseDesktop(W.HANDLE(desk)); log.close()
    cols = [float(m) for m in re.findall(r'col ([\d.]+) row', open(f'{a.out}/live.log').read())]
    moved = max(cols, default=0) - min([c for c in cols if c > 0], default=0)
    print(f'car moved {moved:.2f} tiles under live keys; frames in {a.out}')
    print('PASS' if moved > 1 else 'FAIL')


if __name__ == '__main__':
    main()
