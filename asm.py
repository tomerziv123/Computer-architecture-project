"""Tiny assembler: prog.asm -> memin.txt (CRLF). Syntax:
   LD F3, 9 | ST 7, F5 | ADD/SUB/MULT/DIV Fd, Fa, Fb | HALT | .word ADDR VALUE (float or 0xHEX)
   '#' starts a comment."""
import sys, struct
OPS = {"LD":0,"ST":1,"ADD":2,"SUB":3,"MULT":4,"DIV":5,"HALT":6}
def reg(t): assert t.upper().startswith("F"); return int(t[1:])
def main(src, dst):
    mem = {}; pc = 0
    for line in open(src):
        line = line.split("#")[0].replace(",", " ").split()
        if not line: continue
        op = line[0].upper()
        if op == ".WORD":
            a, v = int(line[1], 0), line[2]
            mem[a] = int(v, 16) if v.lower().startswith("0x") else struct.unpack("<I", struct.pack("<f", float(v)))[0]
            continue
        o = OPS[op]; d = s0 = s1 = imm = 0
        if op == "LD": d, imm = reg(line[1]), int(line[2], 0)
        elif op == "ST": imm, s1 = int(line[1], 0), reg(line[2])
        elif op != "HALT": d, s0, s1 = reg(line[1]), reg(line[2]), reg(line[3])
        mem[pc] = (o<<24)|(d<<20)|(s0<<16)|(s1<<12)|imm; pc += 1
    last = max(mem)
    with open(dst, "w", newline="") as f:
        for a in range(last+1): f.write("%08X\r\n" % mem.get(a, 0))
main(sys.argv[1], sys.argv[2])
