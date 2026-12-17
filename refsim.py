"""Independent reference model (written separately from scoreboard.c), lecture rules:
issue in order (struct+WAW), RO when Rj&Rk (+mem order), exec delay, WR when no WAR.
Everything decided on the state at the start of the cycle; changes visible next cycle."""
import sys, struct, copy
T = ["ADD","SUB","MUL","DIV","LD","ST"]; OPT = {0:"LD",1:"ST",2:"ADD",3:"SUB",4:"MUL",5:"DIV"}
f32 = lambda u: struct.unpack("<f", struct.pack("<I", u))[0]
u32 = lambda x: struct.unpack("<I", struct.pack("<f", x))[0]
r32 = lambda x: struct.unpack("<f", struct.pack("<f", x))[0]
def run(cfgp, meminp):
    cfg = {}
    for l in open(cfgp):
        if "=" in l: k, v = [s.strip() for s in l.split("=")]; cfg[k] = v
    mem = [0]*4096
    for i, l in enumerate(x for x in open(meminp).read().split() if x): mem[i] = int(l, 16)
    units = [dict(name=f"{t}{i}", t=t, busy=False) for t in T for i in range(int(cfg[t.lower()+"_nr_units"]))]
    delay = {t: int(cfg[t.lower()+"_delay"]) for t in T}
    regs = [float(i) for i in range(16)]; rr = [None]*16
    q = []; fpc = 0; fstop = False; halted = False; log = []; tu = []; cyc = 0
    while True:
        for u in units:
            if u["name"] == cfg["trace_unit"] and u["busy"]:
                F = lambda r: "-" if r is None else f"F{r}"
                tu.append(f'{cyc} {u["name"]} {F(u["Fi"])} {F(u["Fj"])} {F(u["Fk"])} {u["Qj"] or "-"} {u["Qk"] or "-"} {"Yes" if u["Rj"] else "No"} {"Yes" if u["Rk"] else "No"}')
        S = copy.deepcopy((units, regs, rr, mem, q, fpc, fstop, halted)); cu, cr, crr, cm, cq = S[0], S[1], S[2], S[3], S[4]
        # fetch
        if not fstop and len(cq) < 16:
            w = cm[fpc]; q.append((fpc, w)); fpc += 1
            if (w >> 24) & 15 == 6 or fpc >= 4096: fstop = True
        # issue
        if not S[7] and cq:
            pc, w = cq[0]; op = (w>>24)&15; d, a, b, imm = (w>>20)&15, (w>>16)&15, (w>>12)&15, w&0xFFF
            if op == 6: halted = True
            else:
                t = OPT[op]; Fi, Fj, Fk = (d, None, None) if op == 0 else ((None, None, b) if op == 1 else (d, a, b))
                free = [i for i, u in enumerate(cu) if u["t"] == t and not u["busy"]]
                if free and not (Fi is not None and crr[Fi] is not None):
                    i = free[0]; Qj = crr[Fj] if Fj is not None else None; Qk = crr[Fk] if Fk is not None else None
                    units[i].update(busy=True, op=op, Fi=Fi, Fj=Fj, Fk=Fk, Qj=Qj, Qk=Qk, Rj=Qj is None, Rk=Qk is None,
                                    st="wait", addr=imm, seq=len(log))
                    if Fi is not None: rr[Fi] = units[i]["name"]
                    log.append(dict(w=w, pc=pc, u=units[i]["name"], I=cyc)); q.pop(0)
        # read operands
        for i, c in enumerate(cu):
            if not (c["busy"] and c["st"] == "wait" and c["Rj"] and c["Rk"]): continue
            if c["op"] in (0, 1) and any(v["busy"] and v["op"] in (0, 1) and v["addr"] == c["addr"] and v["seq"] < c["seq"]
                                         and (c["op"] == 1 or v["op"] == 1) for v in cu): continue
            vj = cr[c["Fj"]] if c["Fj"] is not None else 0.0; vk = cr[c["Fk"]] if c["Fk"] is not None else 0.0
            res = {2: lambda: vj+vk, 3: lambda: vj-vk, 4: lambda: vj*vk, 0: lambda: f32(cm[c["addr"]]), 1: lambda: vk,
                   5: lambda: (vj/vk if vk != 0 else float("inf") if vj > 0 else float("-inf") if vj < 0 else float("nan"))}[c["op"]]()
            units[i].update(Rj=False, Rk=False, st="exec", end=cyc+delay[c["t"]]-1, res=r32(res))
            log[c["seq"]].update(R=cyc, E=cyc+delay[c["t"]]-1)
        # write result
        for i, c in enumerate(cu):
            if not (c["busy"] and c["st"] == "exec" and cyc > c["end"]): continue
            if c["Fi"] is not None and any(j != i and f["busy"] and ((f["Fj"] == c["Fi"] and f["Rj"]) or (f["Fk"] == c["Fi"] and f["Rk"])) for j, f in enumerate(cu)): continue
            if c["op"] == 1: mem[c["addr"]] = u32(c["res"])
            else:
                regs[c["Fi"]] = c["res"]
                if rr[c["Fi"]] == c["name"]: rr[c["Fi"]] = None
                for f in units:
                    if f["busy"] and f.get("Qj") == c["name"]: f["Qj"] = None; f["Rj"] = True
                    if f["busy"] and f.get("Qk") == c["name"]: f["Qk"] = None; f["Rk"] = True
            log[c["seq"]]["W"] = cyc; units[i] = dict(name=c["name"], t=c["t"], busy=False)
        cyc += 1
        if (halted or (fstop and not q)) and not any(u["busy"] for u in units): break
    last = max([i for i in range(4096) if mem[i]] + [-1])
    return dict(memout=[f"{m:08x}" for m in mem[:last+1]], regout=[f"{r:f}" for r in regs],
                traceinst=[f'{l["w"]:08x} {l["pc"]} {l["u"]} {l["I"]} {l["R"]} {l["E"]} {l["W"]}' for l in log], traceunit=tu)
if __name__ == "__main__":
    d = sys.argv[1]; out = run(f"{d}/cfg.txt", f"{d}/memin.txt"); bad = 0
    for k, v in out.items():
        got = [x.strip().lower() for x in open(f"{d}/{k}.txt").read().split("\n") if x.strip()]
        ok = got == [x.lower() for x in v]; bad += not ok; print(f"  {k:10s} {'MATCH' if ok else 'MISMATCH'}")
        if not ok: print("   ref:", v[:8], "\n   got:", got[:8])
    sys.exit(bad)
