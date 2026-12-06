"""Minimal CHD v5 CD reader: map decode + cdlz/cdzl hunks (no FLAC). Extracts a data track's 2048-byte user data."""
import struct, sys, lzma, zlib

class Bits:
    def __init__(s, data): s.d = data; s.pos = 0
    def read(s, n):
        v = 0
        for _ in range(n):
            byte = s.d[s.pos >> 3] if (s.pos >> 3) < len(s.d) else 0
            v = (v << 1) | ((byte >> (7 - (s.pos & 7))) & 1); s.pos += 1
        return v
    def peek(s, n):
        p = s.pos; v = s.read(n); s.pos = p; return v

class Huff:
    def __init__(s, numcodes, maxbits): s.n = numcodes; s.maxbits = maxbits
    def import_rle(s, b):
        numbits = 5 if s.maxbits >= 16 else 4 if s.maxbits >= 8 else 3
        lens = []
        while len(lens) < s.n:
            nb = b.read(numbits)
            if nb != 1: lens.append(nb)
            else:
                nb = b.read(numbits)
                if nb == 1: lens.append(1)
                else:
                    rep = b.read(numbits) + 3; lens += [nb] * rep
        assert len(lens) == s.n
        histo = [0] * 33
        for l in lens: histo[l] += 1
        cur = 0
        for cl in range(32, 0, -1):
            nxt = (cur + histo[cl]) >> 1
            histo[cl] = cur; cur = nxt
        s.table = {}
        for code, l in enumerate(lens):
            if l:
                bits = histo[l]; histo[l] += 1
                s.table[(l, bits)] = code
        s.lens = lens
    def decode(s, b):
        for l in range(1, s.maxbits + 1):
            v = b.peek(l)
            if (l, v) in s.table:
                b.read(l); return s.table[(l, v)]
        raise ValueError('bad huffman code')

class CHD:
    def __init__(s, path):
        s.f = open(path, 'rb')
        h = s.f.read(124)
        assert h[:8] == b'MComprHD' and struct.unpack('>I', h[12:16])[0] == 5
        s.codecs = [h[16+i*4:20+i*4] for i in range(4)]
        s.logical, s.mapoff, s.metaoff = struct.unpack('>QQQ', h[32:56])
        s.hunkbytes, s.unitbytes = struct.unpack('>II', h[56:64])
        s.hunkcount = (s.logical + s.hunkbytes - 1) // s.hunkbytes
        s._map()
    def _map(s):
        s.f.seek(s.mapoff); raw = s.f.read(16)
        mapbytes = struct.unpack('>I', raw[0:4])[0]
        firstoffs = int.from_bytes(raw[4:10], 'big')
        lengthbits, selfbits, parentbits = raw[12], raw[13], raw[14]
        b = Bits(s.f.read(mapbytes))
        hd = Huff(16, 8); hd.import_rle(b)
        comp = []; rep = 0; last = 0
        for _ in range(s.hunkcount):
            if rep > 0: comp.append(last); rep -= 1; continue
            v = hd.decode(b)
            if v == 7: rep = 2 + hd.decode(b); comp.append(last)
            elif v == 8:
                rep = 2 + 16 + (hd.decode(b) << 4); rep += hd.decode(b); comp.append(last)
            else: comp.append(v); last = v
        s.map = []; cur = firstoffs; last_self = 0
        for hn in range(s.hunkcount):
            c = comp[hn]; off = cur; ln = 0
            if c <= 3: ln = b.read(lengthbits); cur += ln; b.read(16)
            elif c == 4: ln = s.hunkbytes; cur += ln; b.read(16)
            elif c == 5: last_self = off = b.read(selfbits)
            elif c == 10: last_self += 1; c = 5; off = last_self
            elif c == 9: c = 5; off = last_self
            else: raise NotImplementedError('parent hunks %d' % c)
            s.map.append((c, off, ln))
    def hunk(s, hn):
        c, off, ln = s.map[hn]
        if c == 5: return s.hunk(off)
        s.f.seek(off); src = s.f.read(ln)
        if c == 4: return src
        codec = s.codecs[c]
        frames = s.hunkbytes // 2448
        clb = 2 if s.hunkbytes < 65536 else 3
        eccb = (frames + 7) // 8; hb = eccb + clb
        cl = int.from_bytes(src[eccb:eccb+clb], 'big')
        body = src[hb:hb+cl]
        if codec == b'cdlz':
            d = lzma.LZMADecompressor(format=lzma.FORMAT_RAW, filters=[{'id': lzma.FILTER_LZMA1, 'dict_size': 1 << 20, 'lc': 3, 'lp': 0, 'pb': 2}])
            base = d.decompress(body + b'\0' * 64, max_length=frames * 2352)
        elif codec == b'cdzl':
            base = zlib.decompressobj(-15).decompress(body, frames * 2352)
        else:
            return None  # FLAC (audio) not handled here
        assert len(base) == frames * 2352, (hn, codec, len(base))
        out = bytearray()
        for fr in range(frames):
            sec = bytearray(base[fr*2352:(fr+1)*2352])
            if src[fr // 8] & (1 << (fr % 8)):
                sec[0:12] = b'\x00' + b'\xff' * 10 + b'\x00'  # sync; ECC not regenerated (user data only needed)
            out += sec + b'\0' * 96
        return bytes(out)

if __name__ == '__main__':
    chd = CHD(sys.argv[1]); frames = int(sys.argv[3])
    hist = {}
    for c, _, _ in chd.map: hist[c] = hist.get(c, 0) + 1
    print('hunks', chd.hunkcount, 'type histogram', hist, 'codecs', chd.codecs)
    with open(sys.argv[2], 'wb') as o:
        fpH = chd.hunkbytes // 2448
        for fr in range(frames):
            if fr % fpH == 0: h = chd.hunk(fr // fpH)
            sec = h[(fr % fpH) * 2448:(fr % fpH) * 2448 + 2352]
            assert sec[15] == 1, ('not mode1 at frame', fr, sec[12:16].hex())
            o.write(sec[16:16+2048])
    print('wrote', frames * 2048, 'bytes')
