"""Stunts resource decompression (the game's own type 1 RLE / type 2 VLE).
Written from the public format notes on the Stunts wiki (wiki.stunts.hu,
"Compression"), not from any code.  Usage: unpack.py IN OUT"""
import sys

def vle(d):
    n = d[4] & 0x7f
    counts = d[5:5 + n]
    p = 5 + n
    alpha = d[p:p + sum(counts)]; p += sum(counts)
    size = d[1] | d[2] << 8 | d[3] << 16
    table = {}; code = 0; k = 0
    for L, c in enumerate(counts, 1):
        for _ in range(c):
            table[(L, code)] = alpha[k]; k += 1; code += 1
        code <<= 1
    out = bytearray(); acc = 0; L = 0
    bits = int.from_bytes(d[p:], 'big'); nb = (len(d) - p) * 8
    i = nb
    while len(out) < size:
        i -= 1; acc = acc << 1 | (bits >> i) & 1; L += 1
        s = table.get((L, acc))
        if s is not None:
            out.append(s); acc = 0; L = 0
    return bytes(out)

def rle(d):
    # 1, size24, then unused24?, escape count, escapes; esc[0] = run of bytes, others = byte runs
    size = d[1] | d[2] << 8 | d[3] << 16
    ne = d[8] & 0x7f
    esc = list(d[9:9 + ne]); p = 9 + ne
    out = bytearray()
    while p < len(d) and len(out) < size:
        b = d[p]; p += 1
        if b in esc:
            j = esc.index(b) + 1
            if j == 1:      # run: count, byte
                cnt = d[p]; out += bytes([d[p + 1]]) * cnt; p += 2
            elif j == 3:    # long run: word count, byte
                cnt = d[p] | d[p + 1] << 8; out += bytes([d[p + 2]]) * cnt; p += 3
            else:
                out += bytes([d[p]]) * (j - 1); p += 1
        else:
            out.append(b)
    return bytes(out)

def unpack(d):
    t = d[0]
    if t & 0x80:
        passes = t & 0x7f; d = d[4:]
        for _ in range(passes):
            d = unpack(d)
        return d
    return vle(d) if t == 2 else rle(d) if t == 1 else d

if __name__ == '__main__':
    open(sys.argv[2], 'wb').write(unpack(open(sys.argv[1], 'rb').read()))
