"""Integration checks with generated audio only. Requires a built banktool.exe."""
from pathlib import Path
import argparse
import io
import math
import os
import re
import struct
import subprocess
import tempfile
import wave
import zlib

EXE = Path(__file__).resolve().parents[1] / 'build' / 'banktool.exe'


def tone(hz, steady=False):
    buf = io.BytesIO()
    with wave.open(buf, 'wb') as f:
        f.setparams((1, 2, 16000, 0, 'NONE', ''))
        pcm = (int(20000 * math.sin(i * hz * math.tau / 16000) *
                   (1 if steady else math.exp(-i / 2300))) for i in range(16000))
        f.writeframes(struct.pack('<16000h', *pcm))
    return buf.getvalue()


def archive(wav, compressed=True, extension=b"wav"):
    # One directory and one file, with an embedded filename prefix.
    directory = b'sound\\fx\\npc\\mrhouse\0'
    name = b'npc_mrhouse_wakeup.' + extension + b'\0'
    prefix = directory[:-1] + b'\\' + name[:-1]
    audio = struct.pack('<I', len(wav)) + zlib.compress(wav) if compressed else wav
    stored = bytes([len(prefix)]) + prefix + audio
    head = struct.pack('<9I', 0x415342, 104, 36, 0x103 | (4 if compressed else 0),
                       1, 1, len(directory), len(name), 8)
    folder = struct.pack('<QII', 0, 1, 52 + len(name)) + bytes([len(directory)]) + directory
    record = struct.pack('<QII', 0, len(stored), len(head) + len(folder) + 16 + len(name))
    return head + folder + record + name + stored


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--game-dir', type=Path)
    parser.add_argument('--ogg-sample', type=Path)
    options = parser.parse_args()
    if bool(options.game_dir) != bool(options.ogg_sample):
        parser.error('Supply both --game-dir and --ogg-sample')
    with tempfile.TemporaryDirectory() as tmp:
        base = Path(tmp)
        data = base / 'Data'
        fx = data / 'Sound' / 'FX'
        fx.mkdir(parents=True)
        cache = base / 'scratch'
        bank = cache / 'MojaveSense-test-v5.bin'
        bsa = data / 'Test - Sound.bsa'
        bsa.write_bytes(archive(tone(88)))
        for file in ('npc/bighorner/rifle_fire.wav', 'footstep_explosion.wav',
                     'radio_fire_rifle.wav', 'reactor_explosion.wav', 'generator_explosion.wav',
                     'ambient_thunder.wav', 'music/explosion.wav', 'machine_idle_explosion.wav',
                     'wpn/rifle_fire_loop.wav', 'ventilation_explosion.wav'):
            path = fx / file
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(tone(110))
        rifle = fx / 'wpn/rifle_fire_01.wav'
        rifle.write_bytes(tone(144))

        def check(*args, **expected):
            result = subprocess.run([EXE, '--data', data, '--cache-dir', cache, *args],
                                    check=True, capture_output=True, text=True)
            vals = {k: int(v) for k, v in re.findall(r'(\w+)=(\d+)', result.stdout)}
            for k, v in expected.items():
                assert vals.get(k) == v, (k, v, result.stdout)
            assert b'RIFF' not in bank.read_bytes()

        check('--verify', warm=0, known=1, extra=1, generated=2, muted=0, rendered=1, saved=1)
        original = bank.read_bytes()
        stamp = bank.stat().st_mtime_ns
        check(warm=1, generated=0, reused=2, saved=0)
        assert bank.read_bytes() == original and bank.stat().st_mtime_ns == stamp
        # A different waveform can arrive under the same name, size and timestamp.
        t = rifle.stat()
        rifle.write_bytes(tone(880))
        os.utime(rifle, ns=(t.st_atime_ns, t.st_mtime_ns))
        check(generated=1, reused=1, saved=1)
        assert bank.read_bytes() != original
        rifle.write_bytes(tone(110, True))
        check(muted=1, known=1, extra=1)
        check('--no-extra', extra=0, removed=1, reused=1)
        rifle.unlink()
        override = fx / 'NPC/MRHOUSE/npc_mrhouse_wakeup.wav'
        override.parent.mkdir(parents=True)
        override.write_bytes(tone(0))
        check(muted=1, known=1, extra=0, generated=1)
        override.unlink()
        check(muted=0, generated=1)
        bsa.write_bytes(archive(tone(88), False))
        check(reused=1, generated=0, saved=1)
        bsa.write_bytes(archive(tone(248)))
        check(generated=1, muted=0)
        damaged = bytearray(bank.read_bytes())
        damaged[-9] ^= 0x10
        bank.write_bytes(damaged)
        check(warm=0, generated=1, saved=1)
        bank.write_bytes(b'bad')
        check(warm=0, generated=1)
        bsa.write_bytes(bsa.read_bytes()[:-6])
        check(unreadable=1, selected=0, removed=1, known=0)
        bsa.unlink()
        rifle.write_bytes(b'RIFFbroken')
        check(invalid=1, extra=0, generated=0)
        rifle.unlink()
        broken = fx / 'wpn' / 'rifle_fire_02.ogg'
        broken.write_bytes(b'OggS' + bytes(92))
        check(invalid=1, skipped=1, ogg=0)
        broken.unlink()
        if options.game_dir:
            game = ['--game-dir', options.game_dir.resolve(), '--verify']
            sample = options.ogg_sample.read_bytes()
            bsa.write_bytes(archive(sample, extension=b'ogg'))
            check(ogg=0, known=0, skipped=1, invalid=1)
            check(*game, known=1, decoded=1, ogg=1, invalid=0, rendered=1)
            check(*game, warm=1, generated=0, reused=1, saved=0, decoded=0)
            override.write_bytes(tone(85))
            check(*game, known=2, decoded=0, generated=1, reused=1, rendered=2)
            loose = override.with_suffix('.OGG')
            loose.write_bytes(sample)
            check(*game, reused=2, decoded=0, rendered=2)
            bsa.unlink()
            override.unlink()
            check(*game, known=1, removed=1, ogg=1, rendered=1)
            loose.unlink()
            broken.write_bytes(sample)
            check(*game, known=0, extra=1, decoded=1, removed=1)
            check(*game, '--no-extra', extra=0, removed=1)
            broken.write_bytes(sample[:-8])
            check(*game, skipped=1, invalid=1, ogg=0)
            broken.unlink()
            print('OK. Vorbis, dual formats, missing WAV, BSA, loose mods and damaged input.')
        print('OK. Filters, BSA, loose overrides, updates, removals, silence and cache recovery.')


if __name__ == '__main__':
    main()
