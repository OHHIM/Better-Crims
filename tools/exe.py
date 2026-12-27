"""Looks things up in the game's exe. Needs: pip install capstone. Addresses are offsets from the image base, in hex.

  python exe.py dis 2fbbc10 80            the code from there, 80 instructions
  python exe.py find 2fb8000 2fb9000 call the lines in a range that match a pattern
  python exe.py callers 3043530           who calls it (address, function it is in). Virtual calls are not found
  python exe.py const 831e3be5            functions with this number in them
  python exe.py joaat human_duffle_back   the hash of a name, also as the negative number the scripts show
Set GTA_EXE to the full path of the program of your own copy.
"""
import bisect, os, re, struct, sys
D = S = T = A = F = md = None

def load():
    global D, S, T, A, F, md
    import capstone
    D = open(os.environ["GTA_EXE"], "rb").read()
    pe = struct.unpack_from("<I", D, 0x3C)[0]
    count, opt = struct.unpack_from("<H", D, pe + 6)[0], struct.unpack_from("<H", D, pe + 20)[0]
    S = []
    for i in range(count):
        b = pe + 24 + opt + 40 * i
        vs, va, rs, rp = struct.unpack_from("<IIII", D, b + 8)
        S.append((va, rp, min(rs, max(vs, rs)), D[b:b + 8]))
    T = [(v, D[p:p + z]) for v, p, z, n in S if n.startswith(b".text")]
    pd = next(x for x in S if x[3].startswith(b".pdata"))
    F = sorted(x for x in (struct.unpack_from("<II", D, pd[1] + i) for i in range(0, pd[2], 12)) if x[0])
    A = [f[0] for f in F]
    md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_64)

def rd(a, n):
    for v, p, z, _ in S:
        if v <= a < v + z:
            return D[p + a - v:p + min(a - v + n, z)]
    return b""

def owner(x):
    i = bisect.bisect_right(A, x) - 1
    return F[i] if i >= 0 and F[i][0] <= x < F[i][1] else None

def name(x):
    o = owner(x)
    return "in %x" % o[0] if o else "no function table entry"

def callers(t):
    out = []
    for v, b in T:
        for op in (b"\xe8", b"\xe9"):
            i = b.find(op)
            while 0 <= i <= len(b) - 5:
                if v + i + 5 + struct.unpack_from("<i", b, i + 1)[0] == t:
                    out.append(v + i)
                i = b.find(op, i + 1)
    return out

def const(n):
    pat, out = struct.pack("<I", n & 0xFFFFFFFF), {}
    for v, b in T:
        i = b.find(pat)
        while i >= 0:
            o = owner(v + i)
            out.setdefault(o[0] if o else 0, []).append(v + i)
            i = b.find(pat, i + 1)
    return out

def joaat(s):
    h = 0
    for c in s.lower().encode():
        h = (h + c) & 0xFFFFFFFF; h = (h + (h << 10)) & 0xFFFFFFFF; h ^= h >> 6
    h = (h + (h << 3)) & 0xFFFFFFFF; h ^= h >> 11
    return (h + (h << 15)) & 0xFFFFFFFF

if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    what, arg = sys.argv[1:3]
    if what == "joaat":
        h = joaat(arg)
        sys.exit(print("0x%08X" % h, h - (1 << 32) if h >> 31 else h))
    load()
    a = int(arg, 16)
    if what == "dis":
        for i in list(md.disasm(rd(a, 4096), a))[:int(sys.argv[3]) if len(sys.argv) > 3 else 70]:
            m = re.search(r"\[rip ([+-]) (0x[0-9a-f]+)\]", i.op_str)
            to = " ; %x" % (i.address + i.size + int(m[1] + m[2], 16)) if m else ""
            print("%x %s %s%s" % (i.address, i.mnemonic, i.op_str, to))
    elif what == "find":
        md.skipdata = True
        for i in md.disasm(rd(a, int(sys.argv[3], 16) - a), a):
            if re.search(sys.argv[4], i.mnemonic + " " + i.op_str):
                print("%x %s %s" % (i.address, i.mnemonic, i.op_str))
    elif what == "callers":
        for x in callers(a):
            print("%x" % x, name(x))
    elif what == "const":
        for o, l in sorted(const(a).items()):
            print("%x" % o, ["%x" % x for x in l[:6]])
    else:
        sys.exit(__doc__)
