"""Filtre uç değerleri taraması: imglib-cli'yi her filtre ve her parametrenin uç değerleriyle çalıştırır.

1) Her filtre varsayılan ayarlarla her örnek görüntüde (samples/ × 39 filtre).
2) Her parametre en küçük ve en büyük değerinde (ötekiler varsayılan), küçük ya da tuhaf görüntülerde:
   1×1, 1×64, 64×1, 2×3 gri, 17×13 RGBA, 97×61 RGB.
3) Tek iş parçacığı ile otomatik iş parçacığı sayısı aynı baytları veriyor mu (her filtre, varsayılan ayar)?

Çıkış kodu 0 = başarı, 1 ya da 2 = düzgün hata mesajı. Başka her kod (erişim ihlali, abort) çökme sayılır.
Kullanım (proje kökünden): python tests/sim/cli_params.py [--bin KLASÖR] [--work KLASÖR]
"""
import argparse
import concurrent.futures as cf
import ctypes
import hashlib
import os
import re
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
ap = argparse.ArgumentParser(description='imglib-cli filtre uç değerleri taraması')
ap.add_argument('--bin', help="imglib-cli.exe'nin klasörü (varsayılan: build/release/apps/cli)")
ap.add_argument('--work', help='geçici dosyalar (varsayılan: build/sim/cli_params)')
opt = ap.parse_args()
cli = os.path.join(opt.bin, 'imglib-cli.exe') if opt.bin else str(ROOT / 'build/release/apps/cli/imglib-cli.exe')
work = opt.work or str(ROOT / 'build/sim/cli_params')
samples_dir = str(ROOT / 'samples')
for stream in (sys.stdout, sys.stderr):  # rapor da hata mesajı da yönlendirilen çıktıda UTF-8
    stream.reconfigure(encoding='utf-8')
if not os.path.isfile(cli):
    sys.exit(f'{cli} bulunamadı: önce derleyin (cmake --build --preset release) ya da --bin verin.')
# Çöken ya da DLL'i eksik bir süreç ekrana Windows hata penceresi açmasın; alt süreçler bu kipi devralır.
ctypes.windll.kernel32.SetErrorMode(0x0001 | 0x0002)  # SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX
os.makedirs(work, exist_ok=True)
env = dict(os.environ)
if os.path.isdir('C:/msys64/ucrt64/bin'):  # derleme klasöründeki exe'ler MSYS2'nin DLL'lerini ister
    env['PATH'] = 'C:/msys64/ucrt64/bin;' + env.get('PATH', '')


def run(args, timeout=120, keep=True):
    t0 = time.perf_counter()
    try:
        p = subprocess.run([cli] + args, capture_output=True, timeout=timeout, env=env)
        out = (p.stdout + p.stderr).decode('utf-8', 'replace')
        result = p.returncode, out, time.perf_counter() - t0
    except subprocess.TimeoutExpired:
        result = 'timeout', '', time.perf_counter() - t0
    if not keep and '-o' in args:
        target = args[args.index('-o') + 1]
        if result[0] == 0 and not os.path.exists(target):
            result = 'çıktı yok', result[1], result[2]
        if os.path.exists(target):
            os.remove(target)
    return result


# ------------------------------------------------------------------ filtre listesi (--list çıktısından)
code, text, _ = run(['--list'])
assert code == 0, text
filters = []  # (kimlik, [(anahtar, tür, en küçük, en büyük, varsayılan)])
current = None
for line in text.splitlines():
    m = re.match(r'^  (\w+)\s{2,}\S', line)
    if m and not line.startswith('      '):
        current = (m.group(1), [])
        filters.append(current)
        continue
    m = re.match(r'^      (\w+)\s+(.*?)\s+\(varsayılan ([^)]*)\)', line)
    if m and current:
        key, desc, default = m.group(1), m.group(2), m.group(3)
        if '=' in desc:
            idx = [int(i) for i in re.findall(r'(\d+) = ', desc)]
            current[1].append((key, 'choice', min(idx), max(idx), default))
        elif desc.strip() == '0 / 1':
            current[1].append((key, 'bool', 0, 1, default))
        else:
            mm = re.match(r'(tam sayı|sayı) (-?[\d.]+) … (-?[\d.]+)', desc)
            assert mm, line
            kind = 'int' if mm.group(1) == 'tam sayı' else 'real'
            current[1].append((key, kind, mm.group(2), mm.group(3), default))
print(f'{len(filters)} filtre, {sum(len(p) for _, p in filters)} parametre')

# ------------------------------------------------------------------ tuhaf görüntüler
odd = {}


def make(name, img):
    path = os.path.join(work, name)
    img.save(path)
    odd[name] = path


make('1x1.png', Image.new('RGB', (1, 1), (200, 30, 90)))
make('1x64.png', Image.linear_gradient('L').resize((1, 64)).convert('RGB'))
make('64x1.png', Image.linear_gradient('L').resize((64, 1)).convert('RGB'))
make('2x3.pgm', Image.linear_gradient('L').resize((2, 3)))
rgba = Image.radial_gradient('L').resize((17, 13)).convert('RGBA')
rgba.putalpha(Image.linear_gradient('L').resize((17, 13)))
make('17x13_rgba.png', rgba)
make('97x61.png', Image.effect_mandelbrot((97, 61), (-2, -1.2, 1, 1.2), 60).convert('RGB'))

samples = sorted(os.path.join(samples_dir, f) for f in os.listdir(samples_dir) if f.lower() != 'readme.md')

crashes, errors, slow = [], [], []


def record(tag, args, result):
    code, out, secs = result
    if code not in (0, 1, 2):
        crashes.append((tag, args, code, out[-400:]))
    elif code != 0:
        errors.append((tag, args, code, out.strip().splitlines()[-1] if out.strip() else ''))
    if secs > 20:
        slow.append((tag, args, round(secs, 1)))


jobs = []
# 1) varsayılan ayar × örnekler
for fid, _ in filters:
    for s in samples:
        out = os.path.join(work, 'd_' + fid + '_' + os.path.basename(s) + '.jpg')
        jobs.append(('varsayılan', [s, '-f', fid, '-o', out]))
# 2) uç değerler × tuhaf görüntüler
for fid, params in filters:
    for key, kind, lo, hi, default in params:
        for value in {lo, hi}:
            for name, path in odd.items():
                out = os.path.join(work, f'e_{fid}_{key}_{value}_{name}.png')
                jobs.append(('uç', [path, '-f', f'{fid} {key}={value}', '-o', out]))

t0 = time.perf_counter()
with cf.ThreadPoolExecutor(max_workers=4) as pool:
    futures = {pool.submit(run, args, 120, False): (tag, args) for tag, args in jobs}
    for fut in cf.as_completed(futures):
        tag, args = futures[fut]
        record(tag, args, fut.result())
print(f'{len(jobs)} çalıştırma, {time.perf_counter() - t0:.0f} s')

# 3) iş parçacığı bağımsızlığı (sırayla: ölçümler birbirini etkilemesin)
mismatch = []
probe = os.path.join(samples_dir, 'manzara.png')


def digest(path):
    with open(path, 'rb') as f:
        return hashlib.sha256(f.read()).hexdigest()


for fid, _ in filters:
    a = os.path.join(work, f't1_{fid}.png')
    b = os.path.join(work, f'tn_{fid}.png')
    ra = run([probe, '-f', fid, '--threads', '1', '-o', a])
    rb = run([probe, '-f', fid, '--threads', '0', '-o', b])
    if ra[0] != 0 or rb[0] != 0 or digest(a) != digest(b):
        mismatch.append((fid, ra[0], rb[0]))

print(f'\nÇÖKME: {len(crashes)}')
for c in crashes[:30]:
    print('  ', c)
print(f'\nHATA MESAJI (çıkış 1/2): {len(errors)}')
seen = {}
for tag, args, code, msg in errors:
    key = (args[2].split()[0] if len(args) > 2 else '?', msg)
    seen.setdefault(key, []).append(os.path.basename(args[0]) + ' ' + args[2])
for (fid, msg), where in sorted(seen.items()):
    print(f'   [{fid}] {msg}  ×{len(where)}  ör: {where[0]}')
print(f'\nYAVAŞ (>20 s): {len(slow)}')
for s in slow[:20]:
    print('  ', s)
print(f'\nİŞ PARÇACIĞI FARKI: {mismatch}')
# Hata mesajları sorun sayılmaz (ör. 1×1'i 32768 genişliğe büyütmek "görüntü çok büyük" demeli); okumak gerekir.
sys.exit(1 if crashes or slow or mismatch else 0)
