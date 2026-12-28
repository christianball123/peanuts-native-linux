"""android/emulator_run.sh: what the build engine needs of Python on the phone, tried with small things"""
import ctypes, glob, os   # where arm64 code runs translated LD_LIBRARY_PATH does not reach it: the libraries by their paths first
for _l in sorted(glob.glob(os.environ['APPDIR'] + '/usr/lib/lib*_python.so'), key=lambda x: 'crypto' not in x): ctypes.CDLL(_l, ctypes.RTLD_GLOBAL)
import collections, concurrent.futures as cf, ctypes, multiprocessing as mp, os, ssl, sqlite3, subprocess, sys, traceback, urllib.request
def sq(x): return x * x
def try_(name, f):
    try: print('ok  ', name, f(), flush=True)
    except BaseException as e: print('FAIL', name, repr(e), flush=True); traceback.print_exc(limit=3)
def pool(kind):
    with mp.get_context(kind).Pool(3) as p: return sum(p.map(sq, range(100)))
def execu():
    with cf.ProcessPoolExecutor(3) as e: return sum(e.map(sq, range(100)))
def inter():
    with cf.InterpreterPoolExecutor(3) as e: return sum(e.map(abs, range(-9, 1)))
def translator():
    T = os.environ['APPDIR'] + '/usr/share/peanuts-native'; out = []
    for r, d, f in os.walk(T):
        if 'vk_android_build.py' in f:
            code = f"import os,sys; os.chdir({r!r}); sys.path.insert(0,'.'); src=''.join(open('vk_android_build.py')).split(\"\\nif __name__ != '__main__'\")[0]; g={{'__name__':'m','__file__':os.path.abspath('vk_android_build.py')}}; exec(compile(src,'v','exec'),g); " + \
                "x=g['XlateLib']('libdmsh_xlate.so') if 'cherry' in os.getcwd() else None; print(g['check_translator'](x) if x else g['check_translator']())"
            q = subprocess.run([sys.executable, '-c', code], capture_output=True, text=True, env={**os.environ, 'PATH': os.environ['APPDIR'] + '/usr/lib/dotnet:' + os.environ['PATH'], **({'XLATE': 'libdmsh_xlate.so', 'SPIRV_VAL': 'libSPIRV-Tools-shared.so'} if 'cherry' in r else {}), 'WORK': os.environ['TMPDIR']}); out.append((r[len(T):], q.returncode, (q.stdout + q.stderr)[-500:]))
    return out
def driver():   # a package made from the app's own Turnip, imported where the launcher looks for the player's
    import zipfile; d = os.environ['APPDIR'] + '/usr/share/peanuts-native/turnip/stable'; z = os.environ['TMPDIR'] + '/drv.zip'; data = os.environ['XDG_DATA_HOME'] + '/peanuts-native/drivers'
    with zipfile.ZipFile(z, 'w', zipfile.ZIP_DEFLATED) as q:
        for f in ('meta.json', 'libvulkan_freedreno.so'): q.write(d + '/' + f, 'My Turnip/' + f)
    r = subprocess.run([sys.executable, os.environ['APPDIR'] + '/usr/share/peanuts-native/engine/pnl_tool.py', 'driver-import', z, data], capture_output=True, text=True); os.unlink(z)
    assert r.returncode == 0 and 'id=Turnip-stable-' in r.stdout, r.stdout + r.stderr[-300:]; return r.stdout.split()
def drivers_load():   # as the engine loads them (vka_driver.c): each in a process of its own; Vulkan's loader must have taken it, which its place in the process' maps shows
    import glob; r = {}
    code = """import ctypes, os, sys
lib, d = os.environ['PNL_LIBDIR'], sys.argv[1]
a = ctypes.CDLL(lib + '/libnxadreno.so'); f = a.adrenotools_open_libvulkan; f.restype = ctypes.c_void_p; f.argtypes = [ctypes.c_int, ctypes.c_int] + [ctypes.c_char_p] * 5 + [ctypes.c_void_p]
h = f(2, 1, None, (lib + '/').encode(), (d + '/').encode(), b'libvulkan_freedreno.so', None, None)
if not h: print('not opened'); sys.exit(1)
dl = ctypes.CDLL(None); dl.dlsym.restype = ctypes.c_void_p; dl.dlsym.argtypes = [ctypes.c_void_p, ctypes.c_char_p]
v = ctypes.c_uint32(0); n = ctypes.c_uint32(0)
rc = ctypes.CFUNCTYPE(ctypes.c_int, ctypes.c_char_p, ctypes.c_void_p, ctypes.c_void_p)(dl.dlsym(h, b'vkEnumerateInstanceExtensionProperties'))(None, ctypes.addressof(n), None)
print('rc', rc, 'extensions', n.value, 'mapped', any(d in l for l in open('/proc/self/maps')))"""
    for d in sorted(glob.glob(os.environ['APPDIR'] + '/usr/share/peanuts-native/turnip/*') + glob.glob(os.environ['XDG_DATA_HOME'] + '/peanuts-native/drivers/*')):
        q = subprocess.run([sys.executable, '-c', code, d], capture_output=True, text=True); r[os.path.basename(d)] = (q.returncode, (q.stdout + q.stderr[-300:]).strip())
    return r
def live(limit=300):   # what the launcher runs while a game is played (core.cpp live_shaders_start), on two shaders written here as the host saves them (<key>.ctl, <key>.code): both must come out
    import hashlib, struct, shutil, time; d = os.environ['TMPDIR'] + '/live'; shutil.rmtree(d, ignore_errors=True); os.makedirs(d + '/dump'); e = os.environ['APPDIR'] + '/usr/share/peanuts-native/engine'
    for sph in (0x0461, 0x1462):   # a vertex and a pixel shader that end at once: header, then a scheduling word, EXIT, a branch to itself and NOPs
        code = bytes.fromhex('78563412') + bytes(0x2c) + struct.pack('<I', sph) + bytes(0x4c) + struct.pack('<8Q', 0x001F8000FC0007E0, 0xE30000000007000F, 0xE2400FFFFF87000F, 0x50B0000000070F00, 0x001F8000FC0007E0, *[0x50B0000000070F00] * 3)
        ctl = bytearray(0x880); ctl[:4] = bytes.fromhex('34127698'); struct.pack_into('<I', ctl, 0x20, 0x880); struct.pack_into('<I', ctl, 0x704, len(code)); k = hashlib.sha256(bytes(ctl) + code).hexdigest()[:16]
        open(f'{d}/dump/{k}.ctl', 'wb').write(ctl); open(f'{d}/dump/{k}.code', 'wb').write(code)
    env = {**os.environ, 'DM_GAME': e + '/dm/games/010013C00E930000', 'J': '2', 'DM_SPLIT_WORKER': sys.executable}; t = time.time()
    with open(d + '/log', 'w') as f: q = subprocess.Popen(['nice', '-n', '19', sys.executable, e + '/pnl_tool.py', 'live-shaders', d + '/dump', '-', d + '/live'], stdout=f, stderr=f, env=env, start_new_session=True)
    try: q.wait(limit)
    except subprocess.TimeoutExpired:   # which program stands, and in what
        for p in sorted(filter(str.isdigit, os.listdir('/proc')), key=int):
            try:
                c = open(f'/proc/{p}/cmdline', 'rb').read().replace(b'\0', b' ').decode(errors='replace')[-200:]; w = collections.Counter((open(f'/proc/{p}/task/{t}/stat').read().rsplit(')', 1)[1].split()[0], open(f'/proc/{p}/task/{t}/wchan').read()) for t in os.listdir(f'/proc/{p}/task'))
                if c: print('  stands:', p, open(f'/proc/{p}/stat').read().rsplit(')', 1)[1].split()[1], dict(w), c)
            except OSError: pass
        os.killpg(q.pid, 9); q.wait(); raise AssertionError('hung: ' + open(d + '/log').read()[-1200:]) from None
    o = open(d + '/log').read()
    assert q.returncode == 0 and 'modules 2, every one valid' in o and [f for f in os.listdir(d + '/live') if f.endswith('.lib')], o[-1500:]; return round(time.time() - t, 1), 's for 2'
def hosts():   # unpacked from one stream (android/apk.sh, SetupActivity): each an ELF, marked as a program
    import hashlib; d = os.environ['APPDIR'] + '/usr/lib/cherry/'; r = []
    for f in sorted(os.listdir(d)):
        b = open(d + f, 'rb').read(); assert b[:4] == b'\x7fELF' and os.access(d + f, os.X_OK), f; r.append(f + ':' + hashlib.sha256(b).hexdigest()[:16])
    assert not os.path.exists(os.environ['APPDIR'] + '/SOLID.xz'); return len(r), ' '.join(r)
def many(n):   # the main engine's translator, a program of its own there: started over and over, as a build does
    d = os.environ['APPDIR']; x = d + '/usr/lib/dotnet/'; e = {**os.environ, 'PATH': x + ':' + os.environ['PATH']}
    def one(i):
        try: q = subprocess.run([x + 'dotnet', d + '/usr/share/peanuts-native/engine/dm/gfx/tools/dmsh_xlate_bin/dmsh_xlate.dll', '--source-sha'], capture_output=True, text=True, env=e, timeout=30); return q.returncode, q.stdout.strip()[:24], q.stderr.strip()[-200:]
        except subprocess.TimeoutExpired: return 'hung', '', ''   # (seen where arm64 code is translated; must not happen on an ARM machine)
    import collections, time; t = time.time()
    with cf.ThreadPoolExecutor(6) as ex: c = collections.Counter(ex.map(one, range(n)))
    return round(time.time() - t, 1), c.most_common(4)
def tool(*a):
    d = os.environ['XDG_DATA_HOME'] + '/peanuts-native/engine'
    if not os.path.isdir(d): d = os.environ['APPDIR'] + '/usr/share/peanuts-native/engine'
    q = subprocess.run([sys.executable, d + '/pnl_tool.py', *a], capture_output=True, text=True, timeout=120); return a[0], 'rc', q.returncode, (q.stdout + q.stderr)[-300:]
if __name__ == '__main__':
    print(sys.version, sys.platform, os.cpu_count(), os.uname().machine)
    r = []   # for one run only
    for i in range(30):
        try: r.append(live(90)[0])
        except AssertionError as e: r.append('HUNG' if str(e).startswith('hung') else 'BAD ' + str(e)[-300:])
        print('LOOP', i, r[-1], flush=True)
    print('LOOPS', sum(x == 'HUNG' for x in r), 'hung,', sum(str(x).startswith('BAD') for x in r), 'bad, of', len(r), flush=True); sys.exit()
    for k in ('fork', 'spawn'): try_('Pool ' + k, lambda: pool(k))
    try_('ProcessPoolExecutor', execu); try_('InterpreterPoolExecutor', inter); try_('sqlite', lambda: sqlite3.connect(':memory:').execute('select sqlite_version()').fetchone())
    try_('https', lambda: urllib.request.urlopen('https://api.github.com/zen', timeout=20).status)
    for l in ('libdmsh_xlate.so', 'libSPIRV-Tools-shared.so', 'libdmsh_spvn.so', 'libdmsh_rwspin.so', 'libcra.so', 'libunoodle.so', 'librewrite_scan.so'): try_(l, lambda: bool(ctypes.CDLL(os.environ['APPDIR'] + '/usr/lib/' + l)))
    for p in ('PIL', 'numpy', 'zstandard', 'capstone', 'lz4', 'Crypto', 'fontTools'): 
        try: __import__(p); print('has ', p)
        except ImportError: print('no  ', p)
    try_('switch 2 programs', lambda: hosts())
    try_('own driver, imported', lambda: driver())
    try_('drivers load', lambda: drivers_load())
    try_('shaders made while playing', lambda: live())
    try_('translator', translator)
    try_('translator, many times', lambda: many(600 if os.uname().release.endswith('azure') else 150))
    junk = os.environ['TMPDIR'] + '/junk.nup'; open(junk, 'wb').write(b'x' * 5000)
    for a in (('companions-list', os.environ['APPDIR'] + '/usr/share/peanuts-native/companions/companions.tsv'), ('probe-nup', junk), ('save-backups', '0100000000010000', os.environ['TMPDIR']), ('no-such-command',)): try_('pnl_tool', lambda: tool(*a))
