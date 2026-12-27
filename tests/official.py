"""Builds of the official app: which are played, which are refused, the import. Run with python3 tests/official.py <build engine folder> <pnl_tool.py>"""
import os, shutil, struct, subprocess, sys, tempfile, zipfile
from pathlib import Path

engine, tool = Path(sys.argv[1]).resolve(), Path(sys.argv[2]).resolve()
TID = '0100AAAA0000B000'; ID = bytes(range(32))
env = dict(os.environ, PYTHONPATH=f'{engine}/dm/tools', PNL_TEST_ENGINE=str(engine))
abi = (engine / 'dm/gfx/nvn/dmsh_chain_vk.h').read_text().split('DMSH_VK_ABI "')[1].split('"')[0]


def run(*a):
    r = subprocess.run([sys.executable, str(engine / tool.name) if (engine / tool.name).is_file() and tool.parent == engine else str(tool), *map(str, a)], capture_output=True, text=True, env=env)
    return r.stdout + r.stderr, r.returncode


def lib(tid=TID, a=abi): return struct.pack('<II16s16s16s16s', 1, 1, b'', b'', tid.encode(), b'') + bytes(44) + a.encode() + bytes(64)


def make(d):
    shutil.rmtree(d, ignore_errors=True); (d / 'shaders/v-x').mkdir(parents=True)
    (d / 'pack.tsv').write_text(f'format\t1\ntitle_id\t{TID}\nname\tT\nversion\t0\ntarget\tandroid\nmodules\tmain\nbuild\tmain={ID.hex()}\nromfs\tT.nup:base/romfs\nshaders\tshaders/v-x/dmsh_vk.lib\n')
    (d / 'main.patched.bin').write_bytes(b'x'); (d / 'main.android.key').write_text('k\n')
    (d / 'main.fixups.tsv').write_text('# PATCH_OFF\t0x1000\n# TARGET_ANDROID\t1\n# KEY_K18_IDX\t3\n# UE_CVAR:r.x\t0x10\n')
    (d / 'main.gates.tsv').write_text('10\tsvc\t1\t20\n'); (d / 'shaders/v-x/dmsh_vk.lib').write_bytes(lib())
    return d


with tempfile.TemporaryDirectory(prefix='official test ') as t:
    t = Path(t); b = t / 'dump/base'; (b / 'exefs').mkdir(parents=True); (b / 'romfs').mkdir()
    (b / 'romfs/a.txt').write_text('a'); (b / 'exefs/main').write_bytes(b'NSO0' + bytes(60) + ID + bytes(64))
    npdm = bytearray(0x400); npdm[:4] = b'META'; struct.pack_into('<II', npdm, 0x70, 0x100, 0x40); npdm[0x100:0x104] = b'ACI0'; struct.pack_into('<Q', npdm, 0x110, int(TID, 16))
    (b / 'exefs/main.npdm').write_bytes(npdm)
    nup = t / 'T.nup'
    r = subprocess.run([sys.executable, str(engine / 'dm/tools/nup_pack.py'), str(t / 'dump'), str(nup), '--raw'], capture_output=True, text=True); assert nup.is_file(), r.stdout + r.stderr
    p = make(t / 'pack'); chk = lambda n=nup, tid=TID: run('official-check', p, n, tid)[0].strip()
    assert chk() == 'state=ok', chk()

    def no(word, **k):
        got = chk(**k); assert got.startswith('state=no') and word in got, (word, got); make(p)
    no('another game', tid='0100AAAA0000C000'); no('games folder', n='-')
    (p / 'main.android.key').unlink(); no('not finished')
    (p / 'main.fixups.tsv').write_text('# NEW_THING\t1\n'); no('another version of the official app')
    (p / 'main.gates.tsv').write_text('10\tnewkind\t1\t20\n'); no('another version of the official app')
    (p / 'shaders/v-x/dmsh_vk.lib').write_bytes(lib(a='0123456789ab')); no('shaders are from another version')
    (p / 'shaders/v-x/dmsh_vk.lib').write_bytes(lib(tid='0100AAAA0000C000')); no('shaders')
    shutil.rmtree(p / 'shaders'); no('no shaders')
    s = (p / 'pack.tsv').read_text()
    (p / 'pack.tsv').write_text(s.replace(ID.hex(), 'ff' * 32)); no('another version of the game')
    (p / 'pack.tsv').write_text(s.replace('version\t0', 'version\t65536').replace(':base/', ':update/65536/')); no('does not have the update')
    (p / 'pack.tsv').write_text('format\t2\n'); no('format')
    # the import: root or one folder; a refused one changes nothing
    dest = t / 'b/official/pack'; dest.parent.mkdir(parents=True)

    def zipped(prefix=''):
        z = t / 'e.zip'
        with zipfile.ZipFile(z, 'w') as f:
            for x in p.rglob('*'):
                if x.is_file(): f.write(x, prefix + x.relative_to(p).as_posix())
        return z
    for prefix in ('', 'pack/'):
        out, rc = run('official-import', zipped(prefix), nup, TID, dest); assert rc == 0 and (dest / 'shaders/v-x/dmsh_vk.lib').is_file(), out
    (dest / 'mark').write_text('old'); (p / 'main.android.key').unlink()
    out, rc = run('official-import', zipped(), nup, TID, dest); assert rc and 'not finished' in out and (dest / 'mark').is_file(), out
    with zipfile.ZipFile(t / 'x.zip', 'w') as f: f.writestr('readme.txt', 'x')
    out, rc = run('official-import', t / 'x.zip', nup, TID, dest); assert rc and 'not a build exported' in out, out
    with zipfile.ZipFile(t / 'x.zip', 'w') as f: f.writestr('../evil', 'x')
    out, rc = run('official-import', t / 'x.zip', nup, TID, dest); assert rc and not (dest.parent / 'evil').exists(), out
    assert sorted(x.name for x in dest.parent.iterdir()) == ['pack']
    make(p); out, rc = run('official-import', p, nup, TID, dest); assert rc == 0 and not (dest / 'mark').exists() and (p / 'pack.tsv').is_file(), out
sys.path.insert(0, str(tool.parent)); import pnl_tool
mine = '# x\tPeanuts Native for Linux (Try it anyway)\nname\tX\nbuild\tv0\tv0\tmain=ab\n'
assert pnl_tool.guessed_for_another(mine, 2686976) and not pnl_tool.guessed_for_another(mine, 0) and not pnl_tool.guessed_for_another(mine.replace('Try it', 'x'), 5)
print('official: ok')
