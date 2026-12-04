"""ImageLab arayüz taraması: arka planda (QT_QPA_PLATFORM=offscreen), pencere ekrana gelmez.

Arayüz, otomasyon seçenekleriyle sürülür (--filter, --apply, --compare, --recipe, --save, --save-recipe, --screenshot).
1) Her örnek × 3 karşılaştırma kipi; sırayla farklı bir filtre ve bir uygulanmış adım → ekran görüntüsü düz olmamalı.
2) Her filtre: arayüzün kaydettiği sonuç (--filter X --save) = imglib-cli'nin sonucu (piksel piksel).
3) Tarif: arayüzde --apply ... --save-recipe → komut satırında ve arayüzde --recipe aynı sonucu vermeli.
4) Kayıt biçimleri: png / jpg / bmp / ppm / pgm, renkli ve gri sonuç (.pgm her zaman gri, .ppm her zaman renkli).
5) Tuhaf boyutlar: 1×1, şeritler, RGBA, 16384×2 ... × 3 kip × boyut değiştiren filtreler.
6) Hatalı girdiler: çıkış 1 ve anlamlı bir mesaj beklenir, çökme olmamalı.
Kullanım (proje kökünden): python tests/sim/gui_sweep.py [--bin KLASÖR] [--work KLASÖR]
"""
import argparse
import concurrent.futures as cf
import ctypes
import os
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image, ImageStat

ROOT = Path(__file__).resolve().parents[2]
ap = argparse.ArgumentParser(description='ImageLab arayüz taraması (ekransız)')
ap.add_argument('--bin', help='ImageLab.exe ve imglib-cli.exe klasörü (varsayılan: build/release/apps/...)')
ap.add_argument('--work', help='geçici dosyalar (varsayılan: build/sim/gui_sweep)')
opt = ap.parse_args()
gui = os.path.join(opt.bin, 'ImageLab.exe') if opt.bin else str(ROOT / 'build/release/apps/gui/ImageLab.exe')
cli = os.path.join(opt.bin, 'imglib-cli.exe') if opt.bin else str(ROOT / 'build/release/apps/cli/imglib-cli.exe')
samples_dir = str(ROOT / 'samples')
work = opt.work or str(ROOT / 'build/sim/gui_sweep')
for stream in (sys.stdout, sys.stderr):  # rapor da hata mesajı da yönlendirilen çıktıda UTF-8
    stream.reconfigure(encoding='utf-8')
for exe in (gui, cli):
    if not os.path.isfile(exe):
        sys.exit(f'{exe} bulunamadı: önce derleyin (cmake --build --preset release) ya da --bin verin.')
# Ekransız kip Qt'nin offscreen eklentisini ister. Kurulumsuz pakette (dist\ImageLab) yalnızca pencere eklentisi
# (qwindows.dll) var: Qt her açılışta "no Qt platform plugin" hata penceresi gösterir, tarama ekranı uyarılarla
# doldururdu. Eklenti yoksa hiçbir şey çalıştırılmadan durulur.
platforms = os.path.join(os.path.dirname(gui), 'platforms')
if os.path.isdir(platforms) and not os.path.isfile(os.path.join(platforms, 'qoffscreen.dll')):
    sys.exit(f'{platforms} içinde qoffscreen.dll yok: bu ImageLab ekransız çalıştırılamaz. '
             'Arayüz taramasını --bin vermeden (build\\release ile) çalıştırın.')
# Çöken ya da DLL'i eksik bir süreç ekrana Windows hata penceresi açmasın; alt süreçler bu kipi devralır.
ctypes.windll.kernel32.SetErrorMode(0x0001 | 0x0002)  # SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX
os.makedirs(work, exist_ok=True)
env = dict(os.environ)
if os.path.isdir('C:/msys64/ucrt64/bin'):  # derleme klasöründeki exe'ler MSYS2'nin DLL'lerini ister
    env['PATH'] = 'C:/msys64/ucrt64/bin;' + env.get('PATH', '')
env['QT_QPA_PLATFORM'] = 'offscreen'
problems = []


def problem(part, what):
    problems.append((part, what))


def run(args, timeout=180):
    t0 = time.perf_counter()
    try:
        p = subprocess.run(args, capture_output=True, timeout=timeout, env=env)
        return p.returncode, (p.stdout + p.stderr).decode('utf-8', 'replace').strip(), time.perf_counter() - t0
    except subprocess.TimeoutExpired:
        return 'timeout', '', time.perf_counter() - t0


slot = iter(range(10**9))


def gui_run(*args, size='1280x800'):
    # Her çalıştırma kendi ayar klasörünü kullanır: aynı anda açılan pencereler birbirinin ayarını ezmesin.
    sd = os.path.join(work, f'ayar{next(slot) % 16}')
    return run([gui, *args, '--settings-dir', sd, '--size', size])


def pixels(path):
    with Image.open(path) as im:
        return im.mode, im.size, im.tobytes()


# ------------------------------------------------------------------ filtre listesi
code, text, _ = run([cli, '--list'])
filters = [line.split()[0] for line in text.splitlines() if line.startswith('  ') and not line.startswith('    ')]
print(f'{len(filters)} filtre')
samples = sorted(f for f in os.listdir(samples_dir) if f.lower() != 'readme.md')
modes = ['split', 'side', 'single']


# ------------------------------------------------------------------ 1) örnekler × kipler
def part1(job):
    i, name, mode = job
    fid = filters[(i * 3 + modes.index(mode)) % len(filters)]
    shot = os.path.join(work, f'p1_{i}_{mode}.png')
    code, out, secs = gui_run(os.path.join(samples_dir, name), '--apply', 'auto_contrast', '--filter', fid,
                              '--compare', mode, '--screenshot', shot)
    tag = f'{name} {mode} {fid}'
    if code != 0:
        return ('1', f'{tag}: çıkış {code} {out[-200:]}')
    with Image.open(shot) as im:
        if im.size != (1280, 800):
            return ('1', f'{tag}: ekran görüntüsü {im.size}')
        if max(ImageStat.Stat(im.convert('L')).stddev) < 3:
            return ('1', f'{tag}: ekran görüntüsü düz renk')
    os.remove(shot)
    return None if secs < 30 else ('1', f'{tag}: yavaş {secs:.0f} s')


# ------------------------------------------------------------------ 2) arayüz = komut satırı
probe = os.path.join(samples_dir, 'manzara.png')


def part2(fid):
    g = os.path.join(work, f'p2_g_{fid}.png')
    c = os.path.join(work, f'p2_c_{fid}.png')
    shot = os.path.join(work, f'p2_s_{fid}.png')
    cg, og, _ = gui_run(probe, '--filter', fid, '--save', g, '--screenshot', shot)
    cc, oc, _ = run([cli, probe, '-f', fid, '-o', c])
    if cg != 0 or cc != 0:
        return ('2', f'{fid}: arayüz {cg} {og[-150:]} / cli {cc} {oc[-150:]}')
    if pixels(g) != pixels(c):
        return ('2', f'{fid}: arayüzün kaydettiği sonuç komut satırının sonucundan farklı')
    for p in (g, c, shot):
        os.remove(p)
    return None


# ------------------------------------------------------------------ 3) tarif gidiş-dönüşü
chains = [
    ('manzara.png', ['gaussian sigma=2', 'sobel', 'invert'], 'posterize levels=4'),
    ('paralar.jpg', ['grayscale', 'equalize'], 'count_objects'),
    ('belge.jpg', ['document_scan'], 'rotate_free angle=7.5'),
    ('renk_cemberi.png', ['hsv hue=90 saturation=1.5', 'resize width=200'], 'pixelate block=6'),
    ('ay_yuzeyi.pgm', ['median radius=2', 'crop left=5 top=10 right=20 bottom=5'], 'scale percent=250'),
    ('seffaf_etiket.png', ['vignette', 'dither'], None),
]


def part3(job):
    i, (name, steps, selected) = job
    src = os.path.join(samples_dir, name)
    recipe = os.path.join(work, f'p3_{i}.txt')
    g1 = os.path.join(work, f'p3_{i}_g1.png')
    g2 = os.path.join(work, f'p3_{i}_g2.png')
    c = os.path.join(work, f'p3_{i}_c.png')
    args = [src]
    for s in steps:
        args += ['--apply', s]
    if selected:
        args += ['--filter', selected]
    code, out, _ = gui_run(*args, '--save-recipe', recipe, '--save', g1, '--screenshot', os.path.join(work, 'x.png'))
    if code != 0:
        return ('3', f'{name}: arayüz {code} {out[-200:]}')
    want = len(steps) + (1 if selected else 0)
    with open(recipe, encoding='utf-8') as f:
        lines = [line for line in f.read().splitlines() if line.strip() and not line.startswith('#')]
    if len(lines) != want:
        return ('3', f'{name}: tarifte {len(lines)} adım, beklenen {want}: {lines}')
    code, out, _ = run([cli, src, '--recipe', recipe, '-o', c])
    if code != 0:
        return ('3', f'{name}: cli tarif {code} {out[-200:]}')
    code, out, _ = gui_run(src, '--recipe', recipe, '--save', g2, '--screenshot', os.path.join(work, 'y.png'))
    if code != 0:
        return ('3', f'{name}: arayüz tarif {code} {out[-200:]}')
    a, b, d = pixels(g1), pixels(c), pixels(g2)
    if a != b or a != d:
        return ('3', f'{name}: sonuçlar farklı (arayüz≠cli: {a != b}, arayüz≠arayüz-tarif: {a != d})')
    return None


# ------------------------------------------------------------------ 4) kayıt biçimleri
def part4(job):
    ext, step = job
    out = os.path.join(work, f'p4_{step}.{ext}')
    shot = os.path.join(work, f'p4_{step}_{ext}.png')
    code, msg, _ = gui_run(probe, '--apply', step, '--save', out, '--screenshot', shot)
    if code != 0:
        return ('4', f'{step} → .{ext}: çıkış {code} {msg[-200:]}')
    with open(out, 'rb') as f:
        magic = f.read(2)
    with Image.open(out) as im:
        mode, size = im.mode, im.size
    with Image.open(probe) as im:
        if size != im.size:
            return ('4', f'{step} → .{ext}: boyut {size}')
    if ext == 'pgm' and magic != b'P5':
        return ('4', f'{step} → .pgm: dosya {magic.decode()} (renkli PPM) — .pgm gri olmalı')
    if ext == 'ppm' and magic != b'P6':
        return ('4', f'{step} → .ppm: dosya {magic.decode()} (gri PGM) — .ppm renkli olmalı')
    if step == 'grayscale' and ext in ('png', 'bmp') and mode not in ('L', 'P'):
        return ('4', f'{step} → .{ext}: kip {mode}')
    return None


# ------------------------------------------------------------------ 5) tuhaf boyutlar
odd = {}
for name, img in [('1x1.png', Image.new('RGB', (1, 1), (200, 30, 90))),
                  ('1x64.png', Image.linear_gradient('L').resize((1, 64)).convert('RGB')),
                  ('64x1.png', Image.linear_gradient('L').resize((64, 1)).convert('RGB')),
                  ('2x3.pgm', Image.linear_gradient('L').resize((2, 3))),
                  ('17x13_rgba.png', Image.radial_gradient('L').resize((17, 13)).convert('RGBA')),
                  ('16384x2.png', Image.linear_gradient('L').resize((16384, 2))),
                  ('2x16384.png', Image.linear_gradient('L').resize((2, 16384)).convert('RGB'))]:
    path = os.path.join(work, name)
    img.save(path)
    odd[name] = path
odd_filters = ['invert', 'resize width=3', 'rotate angle=2', 'crop left=45 top=45 right=45 bottom=45',
               'scale percent=10', 'gaussian sigma=5', 'canny', 'hough', 'count_objects', 'rotate_free angle=45']


def part5(job):
    name, mode, step = job
    shot = os.path.join(work, f'p5_{name}_{mode}_{odd_filters.index(step)}.png')
    code, out, secs = gui_run(odd[name], '--filter', step, '--compare', mode, '--screenshot', shot)
    if code not in (0, 1):
        return ('5', f'{name} {mode} "{step}": ÇÖKME {code} {out[-200:]}')
    if code == 1 and 'boyut' not in out and 'büyük' not in out:  # yalnızca boyut hatası kabul edilir
        return ('5', f'{name} {mode} "{step}": hata {out[-200:]}')
    if os.path.exists(shot):
        os.remove(shot)
    return None if secs < 30 else ('5', f'{name} {mode} "{step}": yavaş {secs:.0f} s')


# ------------------------------------------------------------------ 6) hatalı girdiler
bad_recipe = os.path.join(work, 'bozuk_tarif.txt')
with open(bad_recipe, 'w', encoding='utf-8') as f:
    f.write('gamma gamma=2\nbilinmeyen_filtre\n')
text_file = os.path.join(work, 'metin.png')
with open(text_file, 'w', encoding='utf-8') as f:
    f.write('bu bir görüntü değil')
error_cases = [  # (argümanlar, mesajda geçmesi gereken)
    ([os.path.join(work, 'yok.png')], 'açıl'),
    ([text_file], 'çözülemedi'),
    ([bad_recipe], 'çözülemedi'),
    ([probe, '--filter', 'bilinmeyen'], 'bilinmeyen'),
    ([probe, '--filter', 'gamma gamma=abc'], 'gamma'),
    ([probe, '--apply', 'resize width=99999'], 'aral'),
    ([probe, '--apply', 'gamma gamma=1e9'], 'aral'),
    ([probe, '--recipe', bad_recipe], 'bilinmeyen'),
    ([probe, '--recipe', os.path.join(work, 'yok.txt')], 'okunamadı'),
    ([probe, '--compare', 'garip'], 'split'),
    ([probe, '--save', os.path.join(work, 'x.gif')], 'uzantı'),
    ([probe, '--save', os.path.join(work, 'yok_klasor', 'x.png')], 'yazılamadı'),
    (['--save', os.path.join(work, 'x.png')], 'görüntü yok'),
    (['--save-recipe', os.path.join(work, 'x.txt')], 'adım yok'),
]


def part6(job):
    i, (args, expect) = job
    code, out, _ = gui_run(*args, '--screenshot', os.path.join(work, f'p6_{i}.png'))
    if code != 1:
        return ('6', f'{args[-2:]}: çıkış {code} (1 bekleniyordu) {out[-200:]}')
    if expect.lower() not in out.lower():
        return ('6', f'{args[-2:]}: mesaj "{expect}" içermiyor: {out[-200:]}')
    return None


jobs = ([(part1, (i, n, m)) for i, n in enumerate(samples) for m in modes] +
        [(part2, fid) for fid in filters] +
        [(part3, j) for j in enumerate(chains)] +
        [(part4, (ext, step)) for ext in ('png', 'jpg', 'bmp', 'ppm', 'pgm') for step in ('sepia', 'grayscale')] +
        [(part5, (n, m, s)) for n in odd for m in modes for s in odd_filters] +
        [(part6, j) for j in enumerate(error_cases)])
t0 = time.perf_counter()
counts = {}
with cf.ThreadPoolExecutor(max_workers=4) as pool:
    futures = {pool.submit(fn, arg): (fn.__name__, arg) for fn, arg in jobs}
    for fut in cf.as_completed(futures):
        name, arg = futures[fut]
        counts[name] = counts.get(name, 0) + 1
        try:
            r = fut.result()
        except Exception as e:  # betiğin kendi hatası da sorun olarak görünsün
            r = (name, f'{arg}: betik istisnası {e!r}')
        if r:
            problem(*r)
print(f'{len(jobs)} çalıştırma {counts}, {time.perf_counter() - t0:.0f} s')
print(f'\nSORUN: {len(problems)}')
for part, what in sorted(problems):
    print(f'  [{part}] {what}')
sys.exit(1 if problems else 0)
