#!/usr/bin/env python3
"""Capture cold-start evidence; human review, not a color count, sets verdicts."""
import argparse
import ctypes as C
import hashlib
import json
import sys
from pathlib import Path

PULSES = {
    'neutral': (),
    'buttons': ((361, 369, 0x10), (541, 549, 0x40), (721, 729, 0x10),
                (901, 909, 0x20), (1081, 1089, 0x10), (1261, 1269, 0x40)),
}
DEFAULT_SAMPLES = (1, 15, 30, 60, 90, 120, 150, 180, 240, 300, 350,
                   360, 370, 400, 450, 500, 540, 550, 600, 660, 720, 730,
                   780, 840, 900, 910, 960, 1020, 1080, 1090, 1140, 1200,
                   1260, 1270, 1320, 1380, 1440, 1500, 1560, 1620, 1680, 1740, 1800)

class Cpu(C.Structure):
    _fields_ = [('pc', C.c_uint32), ('sp', C.c_uint32)] + [
        (r, C.c_uint32) for r in ('xwa', 'xbc', 'xde', 'xhl', 'xix', 'xiy', 'xiz')
    ] + [('sr', C.c_uint16), ('halted', C.c_uint8),
         ('reserved', C.c_uint8), ('cycles', C.c_uint64)]

def run(lib_path, rom_path, outdir, samples, pulses, profile, rom_name):
    lib = C.CDLL(lib_path)
    H = C.c_void_p
    signatures = {
        'abi_version': (C.c_uint32, []),
        'create': (H, []),
        'destroy': (None, [H]),
        'load_rom_memory': (C.c_int, [H, C.c_char_p, C.c_size_t, C.c_char_p, C.c_char_p, C.c_size_t]),
        'get_rom_title': (C.c_char_p, [H]),
        'get_active_mode': (C.c_int, [H]),
        'get_rom_catalog_id': (C.c_uint16, [H]),
        'run_frame': (C.c_int, [H]),
        'frame_count': (C.c_uint64, [H]),
        'set_input_state': (None, [H, C.c_uint8]),
        'framebuffer': (C.POINTER(C.c_uint32), [H, C.POINTER(C.c_uint32), C.POINTER(C.c_uint32)]),
        'get_cpu_state': (None, [H, C.POINTER(Cpu)]),
    }
    api = {}
    for name, (restype, argtypes) in signatures.items():
        fn = getattr(lib, 'cipherngp_' + name)
        fn.restype, fn.argtypes = restype, argtypes
        api[name] = fn
    if api['abi_version']() != 1:
        raise RuntimeError('Expected CipherNGP ABI version 1')
    outdir.mkdir(parents=True, exist_ok=True)
    data = rom_path.read_bytes()
    result = {'sha256': hashlib.sha256(data).hexdigest(),
              'library_sha256': hashlib.sha256(Path(lib_path).read_bytes()).hexdigest(),
              'file_name': rom_name, 'profile': profile, 'pulses': pulses,
              'requested_samples': samples, 'sample_format': 'packed rgb24, no row padding',
              'frames': []}
    h = api['create']()
    if not h:
        raise RuntimeError('Could not allocate emulator instance')
    try:
        err = C.create_string_buffer(256)
        if not api['load_rom_memory'](h, data, len(data), rom_name.encode(), err, len(err)):
            result['run_status'] = 'LOAD_FAIL'
            result['error'] = err.value.decode(errors='replace')
            return result
        title = api['get_rom_title'](h)
        result['cartridge_title'] = title.decode(errors='replace')
        result['mode'] = 'color' if api['get_active_mode'](h) == 1 else 'mono'
        result['catalog_id'] = api['get_rom_catalog_id'](h)
        w, ht = C.c_uint32(), C.c_uint32()
        cpu = Cpu()
        sample_set = set(samples)
        last = -1
        for f in range(1, samples[-1] + 1):
            mask = next((flag for begin, end, flag in pulses if begin <= f < end), 0)
            if mask != last:
                api['set_input_state'](h, mask)
                last = mask
            if not api['run_frame'](h) or api['frame_count'](h) != f:
                result['run_status'] = 'STEP_FAIL'
                result['error'] = f'Emulator did not advance expected frame {f}'
                return result
            if f not in sample_set:
                continue
            fb = api['framebuffer'](h, C.byref(w), C.byref(ht))
            if not fb or (w.value, ht.value) != (160, 152):
                raise RuntimeError('Invalid framebuffer')
            raw = C.string_at(fb, w.value * ht.value * 4)
            if sys.byteorder == 'big':
                # Convert each big-endian ARGB pixel, preserving pixel order.
                order = (1, 2, 3)
            else:
                order = (2, 1, 0)
            rgb = bytearray(w.value * ht.value * 3)
            for dst, src in enumerate(order):
                rgb[dst::3] = raw[src::4]
            digest = hashlib.sha256(rgb).hexdigest()
            colors = len(set(zip(rgb[::3], rgb[1::3], rgb[2::3])))
            name = f'f{f:04d}.ppm'
            (outdir / name).write_bytes(b'P6\n160 152\n255\n' + rgb)
            api['get_cpu_state'](h, C.byref(cpu))
            result['frames'].append({'n': f, 'sha256_rgb': digest, 'colors': colors,
                                     'pc': f'{cpu.pc:06x}', 'halted': bool(cpu.halted),
                                     'cycles': cpu.cycles, 'input_mask': mask})
        result['run_status'] = 'CAPTURED'
        return result
    finally:
        api['destroy'](h)

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('rom', type=Path)
    p.add_argument('--lib', type=Path, default=Path('build/libcipherngp.so'))
    p.add_argument('--out', required=True, type=Path, help='Private evidence directory: contains game frames')
    p.add_argument('--profile', choices=PULSES, default='neutral')
    p.add_argument('--frames', type=int, default=1200)
    p.add_argument('--sample', type=int, nargs='+', help='Explicit 1-based frame numbers')
    p.add_argument('--pulse', action='append', nargs=3, metavar=('BEGIN','END','MASK'),
                   help='Use these half-open custom frame intervals instead of the profile')
    p.add_argument('--rom-name', help='Original filename if renamed by content hash')
    a = p.parse_args()
    if a.frames <= 0:
        p.error('frames must be positive')
    samples = sorted(set(x for x in (a.sample or DEFAULT_SAMPLES) if 0 < x <= a.frames) | {a.frames})
    pulses = tuple(tuple(int(x, 0) for x in triplet) for triplet in a.pulse) if a.pulse else PULSES[a.profile]
    if any(not (1 <= start < end and 0 <= mask <= 255) for start,end,mask in pulses):
        p.error('invalid input interval or mask')
    result = run(str(a.lib.resolve()), a.rom, a.out, samples, pulses,
                 'custom' if a.pulse else a.profile, a.rom_name or a.rom.name)
    (a.out / 'frames.json').write_text(json.dumps(result, indent=2) + '\n')
    print(result['run_status'], result['sha256'], result['file_name'])
    return 0 if result['run_status'] == 'CAPTURED' else 1

if __name__ == '__main__':
    raise SystemExit(main())
