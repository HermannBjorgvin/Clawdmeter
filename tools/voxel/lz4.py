"""Packs data that is read from one end to the other and never in between: a block
of LZ4 (github.com/lz4/lz4, doc/lz4_Block_format.md), which ends with the last
byte there is. world_runs.c unpacks it."""


def pack(data):
    data, out, seen, at, done = bytes(data), bytearray(), {}, 0, 0

    def longest(i):
        """the longest piece from i on that was there before: how long, how far back"""
        best = (0, 0)
        for j in reversed(seen.get(data[i:i + 4], ())[-64:]):
            if i - j > 65535:
                break
            n = 4
            while i + n < len(data) and data[j + n] == data[i + n]:
                n += 1
            best = max(best, (n, j - i))         # of two as long the nearer
        return best[0], -best[1]

    def rest(n):
        """what of a length doesn't fit into its half of the first byte"""
        if n >= 15:
            out.extend(b"\xff" * ((n - 15) // 255) + bytes(((n - 15) % 255,)))

    while at < len(data):
        n, back = longest(at) if at + 4 <= len(data) else (0, 0)
        if n and longest(at + 1)[0] > n + 1:     # one byte as it is, and then a longer piece
            n = 0
        if not n and at + 1 < len(data):
            seen.setdefault(data[at:at + 4], []).append(at)
            at += 1
            continue
        fresh = data[done:at] if n else data[done:]
        out.append(min(len(fresh), 15) << 4 | (min(n - 4, 15) if n else 0))
        rest(len(fresh))
        out += fresh
        if not n:
            break
        out += back.to_bytes(2, "little")
        rest(n - 4)
        for i in range(at, at + n):
            seen.setdefault(data[i:i + 4], []).append(i)
        at = done = at + n
    if done == len(data):              # it ends with bytes as they are, if only none
        out.append(0)
    assert unpack(out, len(data)) == data
    return bytes(out)


def unpack(packed, size):
    out, i = bytearray(), 0

    def length(n):
        nonlocal i
        while n >= 15:
            i += 1
            n += packed[i - 1]
            if packed[i - 1] < 255:
                break
        return n

    while True:
        both, i = packed[i], i + 1
        n = length(both >> 4)
        out += packed[i:i + n]
        i += n
        if len(out) == size:
            return bytes(out)
        back, i = packed[i] | packed[i + 1] << 8, i + 2
        for _ in range(length(both & 15) + 4):
            out.append(out[-back])
