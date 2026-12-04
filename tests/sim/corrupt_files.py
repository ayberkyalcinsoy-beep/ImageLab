"""Bozuk dosya taraması: imglib'in okuyucuları bozuk girdide çökmemeli, takılmamalı, küçük bir dosyadan dev bellek
ayırmamalı ve dev bir görüntü "çözmemeli". BMP ve PNM elle yazıldı; PNG, JPEG ve bazı BMP türleri stb_image'dan.

22 sağlam tohum dosyadan türetilenler:
- kesmeler (dosyanın ilk n baytı), rastgele bayt bozmaları (çoğu başlıkta), çoğaltılmış ya da eksik orta kısım;
- BMP başlık alanlarına, PNG IHDR alanlarına, JPEG SOF boyutlarına uç değerler; PNM başlık metinleri;
- iki kenarı birden büyük (sınırlara sığan) boyut yazan başlıklar.

Komut satırında: imglib-cli <dosya> -f invert -o çıktı.png. Çıkış 0 ya da 1 beklenir, başka her kod çökme sayılır.
--gui ile dosyaların bir kısmı ImageLab'da ekransız açılır (QT_QPA_PLATFORM=offscreen), ekran görüntüsü alınır.
Tepe bellek (PeakPagefileUsage) Windows'ta süreç tutamağından okunur.
Kullanım (proje kökünden): python tests/sim/corrupt_files.py [--gui] [--bin KLASÖR] [--work KLASÖR]
"""
import argparse
import concurrent.futures as cf
import ctypes
import ctypes.wintypes as wt
import io
import os
import random
import re
import struct
import subprocess
import sys
import time
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[2]
ap = argparse.ArgumentParser(description='bozuk dosya taraması')
ap.add_argument('--gui', action='store_true', help="dosyaları komut satırı yerine ImageLab'da aç")
ap.add_argument('--bin', help='imglib-cli.exe ve ImageLab.exe klasörü (varsayılan: build/release/apps/...)')
ap.add_argument('--work', help='geçici dosyalar (varsayılan: build/sim/corrupt_files)')
opt = ap.parse_args()
use_gui = opt.gui
cli = os.path.join(opt.bin, 'imglib-cli.exe') if opt.bin else str(ROOT / 'build/release/apps/cli/imglib-cli.exe')
gui = os.path.join(opt.bin, 'ImageLab.exe') if opt.bin else str(ROOT / 'build/release/apps/gui/ImageLab.exe')
work = opt.work or str(ROOT / 'build/sim' / ('corrupt_files_gui' if use_gui else 'corrupt_files'))
for stream in (sys.stdout, sys.stderr):  # rapor da hata mesajı da yönlendirilen çıktıda UTF-8
    stream.reconfigure(encoding='utf-8')
target = gui if use_gui else cli
if not os.path.isfile(target):
    sys.exit(f'{target} bulunamadı: önce derleyin (cmake --build --preset release) ya da --bin verin.')
# Ekransız kip Qt'nin offscreen eklentisini ister. Kurulumsuz pakette (dist\ImageLab) yalnızca pencere eklentisi
# (qwindows.dll) var: Qt her açılışta "no Qt platform plugin" hata penceresi gösterir, tarama ekranı uyarılarla
# doldururdu. Eklenti yoksa hiçbir şey çalıştırılmadan durulur.
platforms = os.path.join(os.path.dirname(gui), 'platforms')
if use_gui and os.path.isdir(platforms) and not os.path.isfile(os.path.join(platforms, 'qoffscreen.dll')):
    sys.exit(f'{platforms} içinde qoffscreen.dll yok: bu ImageLab ekransız çalıştırılamaz. '
             '--gui taramasını --bin vermeden (build\\release ile) çalıştırın.')
# Çöken ya da DLL'i eksik bir süreç ekrana Windows hata penceresi açmasın; alt süreçler bu kipi devralır.
ctypes.windll.kernel32.SetErrorMode(0x0001 | 0x0002)  # SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX
os.makedirs(work, exist_ok=True)
env = dict(os.environ)
if os.path.isdir('C:/msys64/ucrt64/bin'):  # derleme klasöründeki exe'ler MSYS2'nin DLL'lerini ister
    env['PATH'] = 'C:/msys64/ucrt64/bin;' + env.get('PATH', '')
env['QT_QPA_PLATFORM'] = 'offscreen'
rng = random.Random(20261204)  # her çalıştırmada aynı durumlar


class PMC(ctypes.Structure):
    _fields_ = [('cb', wt.DWORD), ('PageFaultCount', wt.DWORD), ('PeakWorkingSetSize', ctypes.c_size_t),
                ('WorkingSetSize', ctypes.c_size_t), ('QuotaPeakPagedPoolUsage', ctypes.c_size_t),
                ('QuotaPagedPoolUsage', ctypes.c_size_t), ('QuotaPeakNonPagedPoolUsage', ctypes.c_size_t),
                ('QuotaNonPagedPoolUsage', ctypes.c_size_t), ('PagefileUsage', ctypes.c_size_t),
                ('PeakPagefileUsage', ctypes.c_size_t)]


psapi = ctypes.WinDLL('psapi')
psapi.GetProcessMemoryInfo.argtypes = [wt.HANDLE, ctypes.POINTER(PMC), wt.DWORD]


def run(args, timeout=60):
    t0 = time.perf_counter()
    p = subprocess.Popen(args, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)
    try:
        out, err = p.communicate(timeout=timeout)
        code = p.returncode
    except subprocess.TimeoutExpired:
        p.kill()
        out, err = p.communicate()
        code = 'timeout'
    pmc = PMC()
    pmc.cb = ctypes.sizeof(PMC)
    peak = 0
    if psapi.GetProcessMemoryInfo(int(p._handle), ctypes.byref(pmc), pmc.cb):
        peak = pmc.PeakPagefileUsage
    return code, (out + err).decode('utf-8', 'replace'), time.perf_counter() - t0, peak


# ------------------------------------------------------------------ tohumlar (hepsi sağlam, hepsi açılmalı)
seeds = {}


def pil_bytes(img, fmt, **kw):
    buf = io.BytesIO()
    img.save(buf, fmt, **kw)
    return buf.getvalue()


grad = Image.radial_gradient('L').resize((7, 5))
rgb = Image.merge('RGB', [grad, grad.transpose(Image.FLIP_LEFT_RIGHT), grad.transpose(Image.FLIP_TOP_BOTTOM)])
seeds['p5.pgm'] = b'P5\n7 5\n255\n' + grad.tobytes()
seeds['p6.ppm'] = b'P6\n# yorum\n7 5\n255\n' + rgb.tobytes()
seeds['p2.pgm'] = b'P2\n3 2\n15\n0 1 2\n3 4 15\n'
seeds['p3.ppm'] = b'P3\n2 2\n255\n255 0 0  0 255 0\n0 0 255  255 255 255\n'
seeds['bmp24.bmp'] = pil_bytes(rgb, 'BMP')
seeds['bmp8pal.bmp'] = pil_bytes(rgb.convert('P', palette=Image.ADAPTIVE, colors=16), 'BMP')
seeds['bmp8gray.bmp'] = pil_bytes(grad, 'BMP')
seeds['bmp32.bmp'] = pil_bytes(rgb.convert('RGBA'), 'BMP')
seeds['bmp1.bmp'] = pil_bytes(grad.convert('1'), 'BMP')
# 24 bit, satırlar üstten alta (negatif yükseklik)
b = bytearray(seeds['bmp24.bmp'])
b[22:26] = struct.pack('<i', -5)
seeds['bmp24td.bmp'] = bytes(b)
# 32 bit BI_BITFIELDS, standart maskeler (40 baytlık başlık + 3 maske)
w, h = 3, 2
px = bytes([10, 20, 30, 255] * (w * h))
dib = struct.pack('<IiiHHIIiiII', 40, w, h, 1, 32, 3, len(px), 2835, 2835, 0, 0)
masks = struct.pack('<III', 0x00FF0000, 0x0000FF00, 0x000000FF)
off = 14 + len(dib) + len(masks)
seeds['bmp32bf.bmp'] = b'BM' + struct.pack('<IHHI', off + len(px), 0, 0, off) + dib + masks + px
# OS/2 başlığı (12 bayt) → stb_image
dib = struct.pack('<IHHHH', 12, 2, 2, 1, 24)
px = bytes([0, 0, 255, 0, 255, 0, 0, 0]) * 2
seeds['bmpos2.bmp'] = b'BM' + struct.pack('<IHHI', 26 + len(px), 0, 0, 26) + dib + px
seeds['rgb.png'] = pil_bytes(rgb, 'PNG')
seeds['rgba.png'] = pil_bytes(rgb.convert('RGBA'), 'PNG')
seeds['gray.png'] = pil_bytes(grad, 'PNG')
seeds['pal.png'] = pil_bytes(rgb.convert('P', palette=Image.ADAPTIVE, colors=8), 'PNG')
seeds['g16.png'] = pil_bytes(grad.convert('I;16'), 'PNG')
big = Image.radial_gradient('L').resize((40, 24)).convert('RGB')
seeds['base.jpg'] = pil_bytes(big, 'JPEG', quality=80)
seeds['prog.jpg'] = pil_bytes(big, 'JPEG', quality=80, progressive=True)
seeds['gray.jpg'] = pil_bytes(big.convert('L'), 'JPEG', quality=80)
seeds['cmyk.jpg'] = pil_bytes(big.convert('CMYK'), 'JPEG', quality=80)
seeds['sub.jpg'] = pil_bytes(big, 'JPEG', quality=80, subsampling=2)

# ------------------------------------------------------------------ bozmalar
cases = []  # (ad, bayt)
SPECIAL32 = [0, 1, 2, 0x7F, 0xFF, 0x7FFF, 0x8000, 0x8001, 0xFFFF, 0x10000, 0x7FFFFFFF, 0x80000000, 0xFFFFFFFF,
             32768, 32769, 13000, 4000]
SPECIAL8 = [0x00, 0x01, 0x7F, 0x80, 0xFE, 0xFF]


def add(name, data):
    cases.append((name, bytes(data)))


for sname, data in seeds.items():
    add(f'{sname}.ok', data)
    for n in sorted({0, 1, 2, 3, 8, 11, 14, 18, 22, 26, 30, 34, 46, 50, 54, 58, 66, len(data) // 2, len(data) - 1}):
        if n < len(data):
            add(f'{sname}.kes{n}', data[:n])
    for i in range(250):
        d = bytearray(data)
        for _ in range(rng.choice([1, 1, 2, 3, 6])):
            if rng.random() < 0.7:
                pos = rng.randrange(min(len(d), 128))
            else:
                pos = rng.randrange(len(d))
            d[pos] = rng.choice(SPECIAL8) if rng.random() < 0.5 else rng.randrange(256)
        add(f'{sname}.boz{i}', d)
    # çoğaltılmış / eksik orta kısım
    add(f'{sname}.cift', data + data)
    add(f'{sname}.orta', data[: len(data) // 3] + data[2 * len(data) // 3:])

# BMP başlık alanları
for sname in [s for s in seeds if s.endswith('.bmp')]:
    data = seeds[sname]
    for off, size in [(2, 4), (10, 4), (14, 4), (18, 4), (22, 4), (26, 2), (28, 2), (30, 4), (34, 4), (46, 4)]:
        if off + size > len(data):
            continue
        for v in SPECIAL32 + [8, 24, 32, 3, 4, 16, 12, 40, 108, 124]:
            d = bytearray(data)
            d[off:off + size] = (v & (0xFFFFFFFF if size == 4 else 0xFFFF)).to_bytes(size, 'little')
            add(f'{sname}.alan{off}_{v:x}', d)
# PNM başlık metinleri
for hdr in [b'P5 0 0 255\n', b'P5 1 0 255\n', b'P5 2 2 0\n', b'P5 2 2 256\n', b'P5 2 2 65535\n', b'P5 2 2 -1\n',
            b'P5 99999999999 1 255\n', b'P5 2 2 255', b'P5 2 2 255\n', b'P5 2 2 255\nab', b'P5 2 2 255\nabcdefgh',
            b'P5\n#\n#yorum\n2\n#\n2\n#\n255\nabcd', b'P5#yorum\n2 2 255\nabcd', b'P52 2 255 abcd',
            b'P6 32768 32768 255\n', b'P6 32769 1 255\n', b'P6 13000 13000 255\n', b'P5 20000 20000 255\n',
            b'P2 30000 30000 255\n', b'P2 30000 30000 255\n1 2 3', b'P3 13000 13000 255\n1',
            b'P2 2 2 255\n1 2 3', b'P2 2 2 255\n1 2 3 x', b'P2 2 2 255\n1 2 3 999', b'P2 2 2 255\n-1 2 3 4',
            b'P3 1 1 255\n1 2', b'P2 1 1 1\n1', b'P2 1 1 1\n2', b'P1 1 1\n1', b'P4 8 1\n\x00', b'P7\n',
            b'P', b'P6', b'P6\n', b'P6 \n\n\n', b'P2 2 2 255 # sonu\n1 2 3 4']:
    add('pnm_' + hdr[:24].decode('latin-1').replace('\n', '_').replace(' ', '_').replace('#', 'h')
        .replace('\x00', '0') + str(len(cases)), hdr)
# PNG IHDR alanları (CRC düzeltilmez: stb CRC'ye bakmaz)
for sname in [s for s in seeds if s.endswith('.png')]:
    data = seeds[sname]
    for off, size in [(16, 4), (20, 4), (24, 1), (25, 1), (26, 1), (27, 1), (28, 1)]:
        for v in (SPECIAL32 if size == 4 else SPECIAL8 + [2, 3, 4, 6, 8, 16]):
            d = bytearray(data)
            d[off:off + size] = (v & (0xFFFFFFFF if size == 4 else 0xFF)).to_bytes(size, 'big')
            add(f'{sname}.ihdr{off}_{v:x}', d)
# JPEG SOF boyutları
for sname in [s for s in seeds if s.endswith('.jpg')]:
    data = seeds[sname]
    i = max(data.find(b'\xff\xc0'), data.find(b'\xff\xc2'))
    if i < 0:
        continue
    for rel in (5, 7):
        for v in [0, 1, 2, 8, 0x7FFF, 0x8000, 0x8001, 0xFFFF, 13000, 30000]:
            d = bytearray(data)
            d[i + rel:i + rel + 2] = v.to_bytes(2, 'big')
            add(f'{sname}.sof{rel}_{v:x}', d)
# İki kenar birden büyük, veri küçük (sınırlara sığan boyutlar): dev bir görüntü "çözülmemeli" (stb eksik veriyi
# sıfırla doldurur), çözmeden önce dev bellek de ayrılmamalı.
for sname, data in seeds.items():
    for bw, bh in [(13000, 13000), (4000, 3000), (32768, 4096), (1000, 1000)]:
        d = bytearray(data)
        if sname.endswith('.jpg'):
            i = max(d.find(b'\xff\xc0'), d.find(b'\xff\xc2'))
            d[i + 5:i + 9] = struct.pack('>HH', bh, bw)
        elif sname.endswith('.png'):
            d[16:24] = struct.pack('>II', bw, bh)
        elif sname == 'bmpos2.bmp':
            d[18:22] = struct.pack('<HH', bw, bh)
        elif sname.endswith('.bmp'):
            d[18:26] = struct.pack('<ii', bw, -bh if sname == 'bmp24td.bmp' else bh)
        else:
            continue
        add(f'{sname}.dev{bw}x{bh}', d)

print(f'{len(seeds)} tohum, {len(cases)} durum')

# ------------------------------------------------------------------ çalıştır
crashes, timeouts, bigmem, slow, seed_fail, huge_ok = [], [], [], [], [], []
codes = {}
messages = {}


def one(item):
    idx, (name, data) = item
    ext = '.' + name.split('.')[1] if '.' in name else '.pgm'
    path = os.path.join(work, f'c{idx}{ext}')
    with open(path, 'wb') as f:
        f.write(data)
    out = os.path.join(work, f'o{idx}.png')
    if use_gui:
        sd = os.path.join(work, f'sd{idx % 8}')
        args = [gui, path, '--settings-dir', sd, '--size', '900x600', '--screenshot', out]
    else:
        args = [cli, path, '-f', 'invert', '-o', out]
    res = run(args, timeout=90)
    for p in (path, out):
        if os.path.exists(p):
            os.remove(p)
    return name, len(data), res


t0 = time.perf_counter()
items = list(enumerate(cases))
if use_gui:  # arayüzde: tohumlar, kesmeler, başlık alanları ve bozmaların ilk 25'i (her tohum için)
    items = [it for it in items if '.boz' not in it[1][0] or int(it[1][0].rsplit('boz', 1)[1]) < 25]
with cf.ThreadPoolExecutor(max_workers=4 if use_gui else 6) as pool:
    for name, size, (code, out, secs, peak) in pool.map(one, items):
        codes[code] = codes.get(code, 0) + 1
        msg = out.strip().splitlines()[-1] if out.strip() else ''
        if code == 'timeout':
            timeouts.append((name, size))
        elif code not in (0, 1):
            crashes.append((name, size, code, out[-300:]))
        elif code == 1:
            messages.setdefault(re.sub(r'^(hata|ImageLab): c\d+\.\w+: ', '', msg)[:110], []).append(name)
        if name.endswith('.ok') and code != 0:
            seed_fail.append((name, code, msg[-100:]))
        if '.dev' in name and code == 0:
            huge_ok.append((name, size, msg[-80:]))
        if peak > 400 * 2**20 and size < 1_000_000:
            bigmem.append((name, size, round(peak / 2**20), code, msg[-80:]))
        if secs > 10:
            slow.append((name, size, round(secs, 1), code))

print(f'{len(items)} çalıştırma ({"arayüz" if use_gui else "cli"}), {time.perf_counter() - t0:.0f} s')
print('çıkış kodları:', codes)
print(f'\nSAĞLAM TOHUMLAR AÇILAMADI: {len(seed_fail)} / {len(seeds)}')
for s in seed_fail:
    print('  ', s)
print(f'\nKÜÇÜK DOSYADAN DEV GÖRÜNTÜ ÇÖZÜLDÜ: {len(huge_ok)}')
for s in huge_ok[:20]:
    print('  ', s)
print(f'\nÇÖKME: {len(crashes)}')
for c in crashes[:40]:
    print('  ', c)
print(f'\nTAKILMA (>90 s): {timeouts[:20]}')
print(f'\nYAVAŞ (>10 s): {len(slow)}')
for s in slow[:20]:
    print('  ', s)
print(f'\nBÜYÜK BELLEK (<1 MB dosyadan >400 MB): {len(bigmem)}')
for s in sorted(bigmem, key=lambda x: -x[2])[:30]:
    print('  ', s)
print(f'\nHATA MESAJLARI: {len(messages)} çeşit')
for msg, names in sorted(messages.items(), key=lambda kv: -len(kv[1])):
    print(f'   ×{len(names):<5} {msg}   ör: {names[0]}')
sys.exit(1 if seed_fail or huge_ok or crashes or timeouts or slow or bigmem else 0)
