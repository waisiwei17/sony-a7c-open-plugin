import struct, sys, re
from capstone import *

# Scans only real function bodies (STT_FUNC symbols with a size) instead of linearly
# sweeping all of .text: the linker merges literal pools / rodata tables into .text,
# and random bytes there can decode as bogus NEON right after the data layout shifts.
p = sys.argv[1] if len(sys.argv) > 1 else "build/LivePhoto.elf"
d = open(p, "rb").read()
e_shoff = struct.unpack_from("<I", d, 0x20)[0]; es = struct.unpack_from("<H", d, 0x2e)[0]
en = struct.unpack_from("<H", d, 0x30)[0]; si = struct.unpack_from("<H", d, 0x32)[0]
secs = [struct.unpack_from("<10I", d, e_shoff + i * es) for i in range(en)]
shs = secs[si]; st = d[shs[4]:shs[4] + shs[5]]
def nm(x):
    e = st.find(b"\0", x); return st[x:e].decode()
text_idx = [i for i, s in enumerate(secs) if nm(s[0]) == ".text" and s[1] != 8][0]
text = secs[text_idx]

md = Cs(CS_ARCH_ARM, CS_MODE_THUMB)
NEON_M = re.compile(r"^(vld[1-4]|vst[1-4]|vmov\.i|vmovl|vmovn|vdup|vand|vorr|veor|vbic|vmull|vmla|vmls|vmlal|vmlsl|"
                    r"vqadd|vqsub|vqmul|vshl|vshr|vsra|vsli|vext|vrev|vzip|vuzp|vtrn|vcge|vcgt|vceq|vcle|vclt|"
                    r"vcnt|vcls|vclz|vneg|vabs|vmin|vmax|vbit|vbsl|vbif|vtbl|vtbx|vrecpe|vrsqrte|vcvt\.|vswp)")
NEON_REG = re.compile(r"\bq(1[0-5]|[0-9])\b|\bd(1[6-9]|2[0-9]|3[01])\b")

bad = []
n_ins = 0
n_fn = 0
for s in secs:
    if s[1] != 2:  # SHT_SYMTAB
        continue
    sym = d[s[4]:s[4] + s[5]]
    for i in range(s[5] // 16):
        name, val, size, info, oth, shndx = struct.unpack_from("<IIIBBH", sym, i * 16)
        if (info & 0xf) != 2 or shndx != text_idx or size == 0:
            continue
        n_fn += 1
        base = text[4] + ((val & ~1) - text[3])
        for ins in md.disasm(d[base:base + size], 0):
            n_ins += 1
            m, o = ins.mnemonic, ins.op_str
            if m.startswith("v") and (NEON_M.match(m) or NEON_REG.search(o)):
                bad.append((nm(name), val + ins.address, m, o))
print("NEON scan: %d funcs, %d insns, %d NEON" % (n_fn, n_ins, len(bad)))
for fn, a, m, o in bad[:10]:
    print("  %s+0x%x %s %s" % (fn, a, m, o))
sys.exit(1 if bad else 0)
