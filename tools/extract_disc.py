#!/usr/bin/env python3
"""Extract the data track's files from your 2020 Super Baseball (Neo Geo CD) disc image.

    python3 tools/extract_disc.py IMAGE [--out game] [--no-verify]

IMAGE is a .chd (MAME CHD v5, the cdlz/cdzl/cdfl codecs), a .cue with its .bin
files, or an .iso of the data track. The files IPL.TXT lists are written to
--out and checked against the SHA-1s of the known release (docs/feasibility.md).
CD audio comes later (the cdfl/FLAC hunks are not decoded here).

Exit codes: 0 ok, 1 cannot read the image, 3 not the expected disc.
"""
import argparse
import hashlib
import lzma
import os
import re
import struct
import sys
import zlib

KNOWN = {   # 2020 Super Baseball (Japan), Neo Geo CD
    '030_P1.PRG': 'bb1341b2ff99bf2492d659f0445afeac29a8201d',
    '030_C1.SPR': '2a52b73b3422e28b9480da3d38bba7377b177a1c',
    '030_C2.SPR': 'd5a523aebd9c0ce2729f770c601f52cb5f831cb7',
    '030_C3.SPR': '04bf0cb85894deabd27bd5677a58b757524a9d13',
    '030_C4.SPR': 'bf0b121670df23f2cc64302d9f215e7c81187bbb',
    '030_S1.FIX': '8c09bc3e6c62e0f7c9557c1e10c901be325bae7f',
    'J_030.PCM': 'cd1206b7190e543f31eb878f645f3be841c5a4ed',
    'SOUND3.Z80': 'a3a1e5e6c90491bfb55da20bfb0f7c6cd3ef3310',
    'IPL.TXT': '6b320ccd5c38768f347f87e92f20c7cff9de294d',
}

# ---------------------------------------------------------------- CHD v5 ----

class _Bits:
    def __init__(self, data):
        self.d, self.pos = data, 0

    def read(self, n):
        v = 0
        for _ in range(n):
            i = self.pos >> 3
            byte = self.d[i] if i < len(self.d) else 0
            v = (v << 1) | ((byte >> (7 - (self.pos & 7))) & 1)
            self.pos += 1
        return v


class _Huffman:
    """The map's Huffman code (16 symbols, up to 8 bits), as libchdr builds it."""

    def __init__(self, bits):
        lens = []
        while len(lens) < 16:
            nb = bits.read(4)
            if nb != 1:
                lens.append(nb)
                continue
            nb = bits.read(4)
            if nb == 1:
                lens.append(1)
            else:
                lens += [nb] * (bits.read(4) + 3)
        histo = [0] * 33
        for n in lens:
            histo[n] += 1
        cur = 0
        for n in range(32, 0, -1):
            nxt = (cur + histo[n]) >> 1
            histo[n], cur = cur, nxt
        self.codes = {}
        for sym, n in enumerate(lens):
            if n:
                self.codes[(n, histo[n])] = sym
                histo[n] += 1

    def decode(self, bits):
        v = 0
        for n in range(1, 9):
            v = (v << 1) | bits.read(1)
            if (n, v) in self.codes:
                return self.codes[(n, v)]
        raise ValueError('bad Huffman code in the CHD map')


class Chd:
    FRAME = 2448                         # 2352 bytes of sector + 96 of subcode

    def __init__(self, path):
        self.f = open(path, 'rb')
        h = self.f.read(124)
        if h[:8] != b'MComprHD' or struct.unpack('>I', h[12:16])[0] != 5:
            raise ValueError('not a CHD v5 file')
        self.codecs = [h[16 + i * 4:20 + i * 4] for i in range(4)]
        self.logical, self.mapoff, self.metaoff = struct.unpack('>QQQ', h[32:56])
        self.hunkbytes, self.unitbytes = struct.unpack('>II', h[56:64])
        if self.hunkbytes % self.FRAME:
            raise ValueError('not a CD CHD')
        if any(h[104:124]):
            raise ValueError('CHDs with a parent are not supported')
        self.frames_per_hunk = self.hunkbytes // self.FRAME
        self.nhunks = (self.logical + self.hunkbytes - 1) // self.hunkbytes
        self._read_map()
        self.tracks = self._read_tracks()
        self._cache = (None, None)

    def _read_tracks(self):
        tracks, off = [], self.metaoff
        while off:
            self.f.seek(off)
            m = self.f.read(16)
            ln, nxt = int.from_bytes(m[5:8], 'big'), struct.unpack('>Q', m[8:16])[0]
            text = self.f.read(ln).rstrip(b'\0').decode('ascii', 'replace')
            if m[:4] in (b'CHT2', b'CHTR'):
                tracks.append(dict(re.findall(r'(\w+):(\S+)', text)))
            off = nxt
        return tracks

    def _read_map(self):
        self.f.seek(self.mapoff)
        raw = self.f.read(16)
        mapbytes = struct.unpack('>I', raw[0:4])[0]
        cur = int.from_bytes(raw[4:10], 'big')
        lengthbits, selfbits = raw[12], raw[13]
        bits = _Bits(self.f.read(mapbytes))
        huff = _Huffman(bits)
        kinds, rep, last = [], 0, 0
        for _ in range(self.nhunks):
            if rep:
                kinds.append(last)
                rep -= 1
                continue
            v = huff.decode(bits)
            if v == 7:                                   # RLE, small
                rep = 2 + huff.decode(bits)
                kinds.append(last)
            elif v == 8:                                 # RLE, large
                rep = 2 + 16 + (huff.decode(bits) << 4)
                rep += huff.decode(bits)
                kinds.append(last)
            else:
                kinds.append(v)
                last = v
        self.map, last_self = [], 0
        for kind in kinds:
            off, ln = cur, 0
            if kind <= 3:                                # compressed with codec `kind`
                ln = bits.read(lengthbits)
                cur += ln
                bits.read(16)
            elif kind == 4:                              # stored
                ln = self.hunkbytes
                cur += ln
                bits.read(16)
            elif kind == 5:                              # copy of another hunk
                last_self = off = bits.read(selfbits)
            elif kind == 9:
                kind, off = 5, last_self
            elif kind == 10:
                last_self += 1
                kind, off = 5, last_self
            else:
                raise ValueError('CHDs with a parent are not supported')
            self.map.append((kind, off, ln))

    def hunk(self, n):
        if self._cache[0] == n:
            return self._cache[1]
        kind, off, ln = self.map[n]
        if kind == 5:
            return self.hunk(off)
        self.f.seek(off)
        src = self.f.read(ln)
        if kind == 4:
            data = src
        else:
            codec, frames = self.codecs[kind], self.frames_per_hunk
            ecc_bytes = (frames + 7) // 8
            len_bytes = 2 if self.hunkbytes < 65536 else 3
            hdr = ecc_bytes + len_bytes
            base_len = int.from_bytes(src[ecc_bytes:hdr], 'big')
            body = src[hdr:hdr + base_len]
            if codec == b'cdlz':
                dec = lzma.LZMADecompressor(format=lzma.FORMAT_RAW, filters=[
                    {'id': lzma.FILTER_LZMA1, 'dict_size': 1 << 20, 'lc': 3, 'lp': 0, 'pb': 2}])
                base = dec.decompress(body + b'\0' * 64, max_length=frames * 2352)
            elif codec == b'cdzl':
                base = zlib.decompressobj(-15).decompress(body, frames * 2352)
            else:
                raise ValueError('hunk %d uses %r, which this tool does not decode' % (n, codec))
            if len(base) != frames * 2352:
                raise ValueError('hunk %d is damaged' % n)
            out = bytearray()
            for fr in range(frames):
                sector = bytearray(base[fr * 2352:(fr + 1) * 2352])
                if src[fr // 8] & (1 << (fr % 8)):       # sync header was stripped (ECC not needed here)
                    sector[0:12] = b'\x00' + b'\xff' * 10 + b'\x00'
                out += sector + b'\0' * 96
            data = bytes(out)
        self._cache = (n, data)
        return data

    def data_sector(self, lba):
        """2048 bytes of user data of data-track sector `lba` (track 1 starts at 0)."""
        hunk, fr = divmod(lba, self.frames_per_hunk)
        raw = self.hunk(hunk)[fr * self.FRAME:fr * self.FRAME + 2352]
        if raw[15] != 1:
            raise ValueError('sector %d is not MODE1' % lba)
        return raw[16:16 + 2048]

# ----------------------------------------------------------- CUE/BIN, ISO ----

class Cue:
    def __init__(self, path):
        text = open(path, encoding='latin-1').read()
        m = re.search(r'FILE\s+"([^"]+)"\s+BINARY\s+TRACK\s+0*1\s+MODE1/(2352|2048)', text, re.I | re.S)
        if not m:
            raise ValueError('the .cue does not start with a MODE1 data track')
        self.f = open(os.path.join(os.path.dirname(os.path.abspath(path)), m.group(1)), 'rb')
        self.stride = int(m.group(2))

    def data_sector(self, lba):
        self.f.seek(lba * self.stride + (16 if self.stride == 2352 else 0))
        return self.f.read(2048)


class Iso:
    def __init__(self, path):
        self.f = open(path, 'rb')

    def data_sector(self, lba):
        self.f.seek(lba * 2048)
        return self.f.read(2048)

# --------------------------------------------------------------- ISO9660 ----

def iso_root_files(disc):
    pvd = disc.data_sector(16)
    if pvd[1:6] != b'CD001':
        raise ValueError('no ISO9660 file system on the data track')
    root = pvd[156:156 + 34]
    lba, size = struct.unpack('<I', root[2:6])[0], struct.unpack('<I', root[10:14])[0]
    files, pos = {}, 0
    data = b''.join(disc.data_sector(lba + i) for i in range((size + 2047) // 2048))
    while pos < size:
        ln = data[pos]
        if ln == 0:                                      # records don't cross sectors
            pos = (pos // 2048 + 1) * 2048
            continue
        rec = data[pos:pos + ln]
        flen = rec[32]
        name = rec[33:33 + flen].decode('ascii', 'replace').split(';')[0]
        if not rec[25] & 2 and name not in ('\x00', '\x01'):
            files[name] = (struct.unpack('<I', rec[2:6])[0], struct.unpack('<I', rec[10:14])[0])
        pos += ln
    return files


def read_file(disc, lba, size):
    out = bytearray()
    for i in range((size + 2047) // 2048):
        out += disc.data_sector(lba + i)
    return bytes(out[:size])

# ------------------------------------------------------------------ main ----

def open_image(path):
    ext = os.path.splitext(path)[1].lower()
    if ext == '.chd':
        return Chd(path)
    if ext == '.cue':
        return Cue(path)
    return Iso(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('image')
    ap.add_argument('--out', default='game')
    ap.add_argument('--no-verify', action='store_true')
    a = ap.parse_args()
    try:
        disc = open_image(a.image)
        files = iso_root_files(disc)
        if 'IPL.TXT' not in files:
            raise ValueError('no IPL.TXT on the disc: not a Neo Geo CD game')
        ipl = read_file(disc, *files['IPL.TXT'])
        wanted = ['IPL.TXT'] + [l.split(',')[0].strip() for l in
                                ipl.split(b'\x1a')[0].decode('ascii', 'replace').splitlines() if ',' in l]
        os.makedirs(a.out, exist_ok=True)
        bad = []
        for name in wanted:
            if name not in files:
                raise ValueError('IPL.TXT lists %s, which is not on the disc' % name)
            data = read_file(disc, *files[name])
            digest = hashlib.sha1(data).hexdigest()
            if KNOWN.get(name) != digest:
                bad.append(name)
            with open(os.path.join(a.out, name), 'wb') as f:
                f.write(data)
            print('%-12s %8d bytes  %s' % (name, len(data), 'ok' if name not in bad else 'UNKNOWN'))
    except (OSError, ValueError) as e:
        print('error: %s' % e, file=sys.stderr)
        return 1
    if bad and not a.no_verify:
        print('error: %s %s not match the known release; is this 2020 Super Baseball for the Neo Geo CD?'
              % (', '.join(bad), 'does' if len(bad) == 1 else 'do'), file=sys.stderr)
        return 3
    print('wrote %d files to %s' % (len(wanted), a.out))
    return 0


if __name__ == '__main__':
    sys.exit(main())
