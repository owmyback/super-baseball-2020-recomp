"""Fixpoint code discovery for a Neo Geo CD 68000 PRG (loaded at 0).
Roots: vectors + header jumps. Grows via: direct branches/calls, PC-relative pointer tables before jsr/jmp (aN),
jmp/jsr d8(pc,dn) branch tables, and immediates/lea/pea targets that look like function starts."""
import sys, json, collections, capstone as cs
from capstone import m68k as M
data = open(sys.argv[1], 'rb').read(); SIZE = len(data)
md = cs.Cs(cs.CS_ARCH_M68K, cs.CS_MODE_BIG_ENDIAN | cs.CS_MODE_M68K_000); md.detail = True
ABS = (M.M68K_AM_ABSOLUTE_DATA_LONG, M.M68K_AM_ABSOLUTE_DATA_SHORT)
be32 = lambda a: int.from_bytes(data[a:a+4], 'big'); be16 = lambda a: int.from_bytes(data[a:a+2], 'big')
sx16 = lambda v: v - 0x10000 if v & 0x8000 else v
cache = {}
def dec(a):
    if a not in cache:
        i = next(md.disasm(data[a:a+10], a, 1), None)
        cache[a] = None if (i is None or i.id == 0 or i.mnemonic.startswith('dc')) else i
    return cache[a]
BADMN = {'illegal', 'reset', 'stop', 'trap', 'trapv', 'chk', 'movep', 'move usp', 'rtr', 'link', 'unlk'}
def looks_like_code(t, need=4):
    """Target decodes cleanly to a terminator or `need` sane instructions, without junk opcodes."""
    if not (0x200 <= t < SIZE) or t & 1: return False
    a = t; n = 0
    while n < 24:
        i = dec(a)
        if i is None: return False
        mn = i.mnemonic.split('.')[0]
        if mn in BADMN: return False
        if mn == 'ori' and be16(a) == 0: return False          # 0x0000 0x0000 padding
        n += 1
        if mn in ('rts', 'rte', 'bra', 'jmp'): return n >= 1
        a += i.size
    return n >= need

def target(ins, op):
    if op.type == M.M68K_OP_BR_DISP: return ins.address + 2 + op.br_disp.disp
    if op.type == M.M68K_OP_MEM:
        am = op.address_mode
        if am == M.M68K_AM_ABSOLUTE_DATA_LONG: return op.imm & 0xFFFFFF
        if am == M.M68K_AM_ABSOLUTE_DATA_SHORT: return sx16(op.imm & 0xFFFF) & 0xFFFFFF
        if am == M.M68K_AM_PCI_DISP: return ins.address + 2 + op.mem.disp
    return None

code = {}; funcs = set(); bios = collections.Counter(); unresolved = []; tables = []
cand = set()       # weak candidates (immediates, lea/pea) to validate later
prev = {}

fails = []
def junk(i):
    mn = i.mnemonic.split('.')[0]
    if mn in BADMN: return True
    w = be16(i.address)
    if mn == 'ori' and (w & 0xFF00) == 0 and (w & 0x38) == 0: return True   # ori #x,Dn: almost always small data words
    if mn == 'negx' or mn == 'movep' or mn == 'sbcd' and False: return True
    return False
def walk(roots, trial=False):
    added = []
    work = list(roots)
    while work:
        a = work.pop()
        last = None
        while 0 <= a < SIZE and not (a & 1) and a not in code:
            i = dec(a)
            if i is None or (trial and junk(i)):
                if trial:
                    for x in added: del code[x]
                    return None
                fails.append((a, last.mnemonic + ' ' + last.op_str if last else None)); break
            added.append(a)
            code[a] = i; mn = i.mnemonic.split('.')[0]; ops = i.operands; nxt = a + i.size
            for op in ops:
                if op.type == M.M68K_OP_IMM and mn in ('move', 'movea') and i.mnemonic.endswith('.l'):
                    v = op.imm & 0xFFFFFFFF
                    if 0x200 <= v < SIZE and not v & 1: cand.add(v)
            if mn in ('lea', 'pea'):
                t = target(i, ops[0])
                if t is not None and 0x200 <= t < SIZE: cand.add(t)
            if mn in ('rts', 'rte', 'rtr'): break
            if mn == 'bra': work.append(target(i, ops[0])); break
            if mn == 'bsr': t = target(i, ops[0]); funcs.add(t); work.append(t); a = nxt; continue
            if (mn.startswith('b') or mn.startswith('db')) and ops and ops[-1].type == M.M68K_OP_BR_DISP:
                work.append(target(i, ops[-1])); a = nxt; continue
            if mn in ('jsr', 'jmp'):
                op = ops[0]; t = target(i, op)
                if t is not None:
                    if t < SIZE:
                        if mn == 'jsr': funcs.add(t)
                        work.append(t)
                    elif 0xC00000 <= t < 0xD00000: bios[t] += 1
                    else: unresolved.append((a, i.mnemonic + ' ' + i.op_str, 'abs-outside'))
                elif op.address_mode == M.M68K_AM_PCI_INDEX_8_BIT_DISP:
                    base = a + 2 + op.mem.disp; ents = []
                    b = base
                    while b < SIZE and be16(b) in (0x6000, 0x4EF9, 0x6100) and len(ents) < 256:
                        ents.append(b); b += 4 if be16(b) != 0x4EF9 else 6
                    if ents: tables.append((a, 'bra-table', len(ents))); work += ents
                    else: unresolved.append((a, i.mnemonic + ' ' + i.op_str, 'pc-index'))
                elif op.address_mode == M.M68K_AM_REGI_ADDR and last is not None and last.mnemonic.startswith('movea.l') \
                        and last.operands[0].type == M.M68K_OP_MEM and last.operands[0].address_mode == M.M68K_AM_PCI_INDEX_8_BIT_DISP:
                    base = last.address + 2 + last.operands[0].mem.disp; ents = []
                    b = base
                    while b + 4 <= SIZE and looks_like_code(be32(b), 2) and len(ents) < 256:
                        ents.append(be32(b)); b += 4
                    if ents: tables.append((a, 'ptr-table', len(ents))); funcs.update(ents); work += ents
                    else: unresolved.append((a, i.mnemonic + ' ' + i.op_str, 'ptr-table?'))
                else:
                    unresolved.append((a, i.mnemonic + ' ' + i.op_str, M.__dict__ and [k for k, v in vars(M).items() if k.startswith('M68K_AM_') and v == op.address_mode][0]))
                if mn == 'jmp': break
                last = i; a = nxt; continue
            if mn in ('illegal', 'stop', 'reset'): break
            last = i; a = nxt
    return added

roots = {be32(v) for v in range(4, 0x100, 4) if 0x100 <= be32(v) < SIZE} | {0x122, 0x128, 0x12E, 0x134}
funcs |= roots; walk(roots)
rounds = [len(code)]; rejected = set()
while True:
    new = {c for c in cand if c not in code and c not in rejected and looks_like_code(c)}
    # only accept candidates that start right after a terminator or at a known boundary (function-start shape)
    ok = set()
    for c in new:
        p = None
        for back in (2, 4, 6):
            pi = code.get(c - back)
            if pi and pi.address + pi.size == c: p = pi; break
        if p is None or p.mnemonic.split('.')[0] in ('rts', 'rte', 'bra', 'jmp'): ok.add(c)
    ok -= set(code)
    cand -= new
    if not ok: break
    acc = 0
    for c in sorted(ok):
        if c in code: continue
        snap_f, snap_t, snap_u, snap_c, snap_b = set(funcs), list(tables), list(unresolved), set(cand), collections.Counter(bios)
        r = walk([c], trial=True)
        if r is None:
            funcs.clear(); funcs.update(snap_f); tables[:] = snap_t; unresolved[:] = snap_u; cand.clear(); cand.update(snap_c); bios.clear(); bios.update(snap_b)
            rejected.add(c)
        else: funcs.add(c); acc += 1
    if acc == 0: break
    rounds.append(len(code))

# Pass 3: data-pointer harvest: any aligned long anywhere pointing into the code regions, trial-walked.
CODE_REGIONS = ((0x200, 0x20000), (0x7C000, 0x80000))
static_insns = len(code)
covered_now = bytearray(SIZE)
for a0, i0 in code.items(): covered_now[a0:a0+i0.size] = b'\x01' * i0.size
harvest = 0
for k in range(0, SIZE - 4, 2):
    if covered_now[k]: continue
    v = be32(k)
    if any(lo <= v < hi for lo, hi in CODE_REGIONS) and not v & 1 and v not in code and v not in rejected and looks_like_code(v):
        r = walk([v], trial=True)
        if r is None: rejected.add(v)
        else: funcs.add(v); harvest += 1
# then iterate immediates again
while True:
    new = {c for c in cand if c not in code and c not in rejected and looks_like_code(c)}
    cand -= new; acc = 0
    for c in sorted(new):
        if c in code: continue
        r = walk([c], trial=True)
        if r is None: rejected.add(c)
        else: funcs.add(c); acc += 1
    if not acc: break
codebytes = bytearray(SIZE)
for a, i in code.items(): codebytes[a:a+i.size] = b'\x01' * i.size
ff = sum(1 for k in range(SIZE) if data[k] == 0xFF and not codebytes[k])
mn = collections.Counter(i.mnemonic.split('.')[0] for i in code.values())
res = {
 'rounds_insns': rounds, 'insns': len(code), 'code_bytes': sum(codebytes), 'functions_known': len(funcs),
 'prg_bytes': SIZE, 'unreached_non_ff_bytes': SIZE - sum(codebytes) - ff,
 'tables': collections.Counter(k for _, k, _ in tables), 'table_entries': sum(n for *_, n in tables),
 'unresolved_indirect': len(unresolved), 'unresolved_kinds': collections.Counter(k for *_, k in unresolved),
 'bios_calls_reached': {hex(k): v for k, v in sorted(bios.items())},
 'insns_before_data_harvest': static_insns, 'data_pointer_roots_accepted': harvest,
 'trusted_decode_failures': len(fails), 'candidates_rejected': len(rejected),
 'mnemonics': dict(mn.most_common()),
}
print(json.dumps(res, indent=1))
json.dump({'fails': fails, 'unresolved': unresolved, 'code': sorted(code), 'funcs': sorted(funcs)}, open(sys.argv[2], 'w'))
