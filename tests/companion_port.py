#!/usr/bin/env python3
"""builder/pnl_companion_port.py on two builds of a small module (gcc for aarch64): companion_port.py <folder with nso.py>"""
import json, os, struct, subprocess, sys, tempfile
from pathlib import Path
HERE = Path(__file__).resolve().parent.parent
SRC = r'''
typedef unsigned long u; typedef struct { u a[64]; } T; extern u table[]; u table[600] = {1}; const char text[] = "words"; volatile int sink;
#define NI __attribute__((noinline))
NI u low(u x) { sink = (int)x; return table[x & 63] * 3; }
#if NEW
NI u added(u *p, u n) { u t = 0; for (u i = 0; i < n; i++) t += low(p[i]) ^ i; return t; }
u more[900] = {5};
#endif
#define F(n, k) NI u f##n(T *t, u v) { u r = v; for (u i = 0; i < 40; i++) { r += t->a[(i + k) & 63]; if (r & 1) r ^= low(r) + table[k + i]; else t->a[k % 64] = r; } sink += text[k % 5]; return r * k; }
F(1, 11) F(2, 22) F(3, 33)
#if CHANGED
F(4, 45)
#else
F(4, 44)
#endif
F(5, 55)
NI u twin1(T *t, u v) { u r = v; for (u i = 0; i < 9; i++) r = r * 7 + t->a[i] + low(r); return r; }
NI u twin2(T *t, u v) { u r = v; for (u i = 0; i < 9; i++) r = r * 7 + t->a[i] + low(r); return r; }
NI u alike1(T *t) { u r = 0; for (u i = 0; i < 9; i++) r = r * 5 + t->a[i] + low(r); return r; }
F(6, 6) F(7, 7) F(8, 8) F(9, 9)
NI u alike2(T *t) { u r = 0; for (u i = 0; i < 9; i++) r = r * 5 + t->a[i] + low(r); return r; }
NI u hook(T *t) { u r = t->a[1]; for (u i = 0; i < 12; i++) r += f1(t, i) ^ f5(t, r); table[3] = r; return r; }
u _start(T *t) { return hook(t) + f2(t, 1) + f3(t, 2) + f4(t, 3) + twin1(t, 1) + twin2(t, 2) + alike1(t) + alike2(t) + f6(t, 1) + f7(t, 1) + f8(t, 1) + f9(t, 1)
#if NEW
 + added(t->a, 5) + more[t->a[0] & 511]
#endif
 ; }
'''
def build(d, name, *flags):
    c, e, b = d / f'{name}.c', d / f'{name}.elf', d / f'{name}.bin'; c.write_text(SRC)
    subprocess.run(['aarch64-linux-gnu-gcc', '-O2', '-fno-ipa-icf', '-fno-align-loops', '-fno-align-jumps', '-fno-align-labels', '-falign-functions=16', '-fno-reorder-functions', '-ffreestanding', '-nostdlib', '-static', '-Wl,-Ttext=0', '-Wl,--build-id=none', *flags, str(c), '-o', str(e)], check=True)
    subprocess.run(['aarch64-linux-gnu-objcopy', '-O', 'binary', '-j', '.text', str(e), str(b)], check=True)
    sym = {l.split()[2]: int(l.split()[0], 16) for l in subprocess.run(['aarch64-linux-gnu-nm', str(e)], capture_output=True, text=True, check=True).stdout.splitlines() if len(l.split()) == 3}
    return b.read_bytes(), sym
def nso(text, build_id):
    text += b'\0' * (-len(text) % 0x1000); n = len(text); h = bytearray(0x100); h[:4] = b'NSO0'
    for i, (fo, mo, sz) in enumerate(((0x100, 0, n), (0x100 + n, n, 16), (0x110 + n, n + 0x1000, 16))): struct.pack_into('<IIII', h, 0x10 + 16 * i, fo, mo, sz, 0)
    struct.pack_into('<I', h, 0x3c, 0x3000); h[0x40:0x60] = build_id; struct.pack_into('<III', h, 0x60, n, 16, 16)
    return bytes(h) + text + bytes(32)
def plan(sym, text, build_id, names):
    h = sym['hook']
    return {'build_id': build_id.hex().upper(), 'layout': {}, 'patches': [{'offset': h, 'expected': text[h:h + 4].hex(), 'replacement': '00000014', 'relocations': [{'offset': 0, 'kind': 'aarch64_branch26', 'target': 'code', 'addend': 0}]}],
            'guest_code': {'bytes': '', 'relocations': [{'offset': 4, 'kind': 'x', 'target': 'mailbox', 'addend': 0}] + [{'offset': 8, 'kind': 'x', 'target': 'main', 'addend': sym[n]} for n in names] + [{'offset': 9, 'kind': 'x', 'target': 'main', 'addend': h + 4}]}}
def main():
    env = {**os.environ, 'PNL_NSO_DIR': sys.argv[1]}; A, B = b'\xaa' * 16 + bytes(16), b'\xbb' * 16 + bytes(16)
    with tempfile.TemporaryDirectory() as tmp:
        d = Path(tmp); (o, os_), (n, ns), (c, _) = build(d, 'old'), build(d, 'new', '-DNEW'), build(d, 'chg', '-DNEW', '-DCHANGED')
        def run(names, new, both=True, first=False, tag=''):
            r = d / ('case' + tag); g = r / 'pkg/dualscreen/guest'; p = g / A.hex().upper() / 'load-plan.json'
            p.parent.mkdir(parents=True, exist_ok=True); p.write_text(json.dumps(plan(os_, o, A, names)))
            def put(v, data): f = r / f'game/updates/{v}/exefs/main'; f.parent.mkdir(parents=True, exist_ok=True); f.write_bytes(data)
            call = lambda: subprocess.run([sys.executable, '-B', str(HERE / 'builder/pnl_companion_port.py'), str(r / 'pkg'), str(r / 'keep'), str(r / 'game')], env=env, capture_output=True, text=True)
            if both or first: put(1, nso(o, A))
            if first: assert 'port=have' in call().stdout; (r / 'game/updates/1/exefs/main').unlink()   # the old update played once, then replaced
            put(2, nso(new, B)); q = call(); assert q.returncode == 0, q.stderr
            f = g / B.hex().upper() / 'load-plan.json'; return q.stdout, json.loads(f.read_text()) if f.is_file() else None, call
        F = ['f1', 'f2', 'f3', 'f4', 'f5']
        def right(z):
            assert z['patches'][0]['offset'] == ns['hook'] and [r['addend'] for r in z['guest_code']['relocations'][1:]] == [ns[x] for x in F] + [ns['hook'] + 4] and z['layout']['bss_size'] == 0x3000, z
        assert ns['f5'] != os_['f5']
        out, z, again = run(F, n, tag='1'); assert 'port=ok' in out, out; right(z); assert 'port=have' in again().stdout
        out, z, _ = run(F, n, both=False, first=True, tag='2'); assert 'port=ok' in out, out; right(z)
        out, z, again = run(F, c, tag='3'); assert 'port=no' in out and 'changed the function' in out and z is None, out; assert again().stdout == out
        out, z, _ = run(['twin1'], n + n, tag='4'); assert 'more than once' in out and z is None, out
        out, z, _ = run(['alike1', 'alike2'], n, tag='7'); assert 'port=ok' in out and [r['addend'] for r in z['guest_code']['relocations'][1:3]] == [ns['alike1'], ns['alike2']], out
        out, z, _ = run(['low'], n, tag='5'); assert 'too short' in out and z is None, out
        out, z, _ = run(F, n, both=False, tag='6'); assert 'port=old' in out and z is None, out
    print('companion port: ok')
main()
