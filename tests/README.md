# Tests

Every folder holds the inputs (`cfg.txt`, `memin.txt`), the program source (`prog.asm`, not in `example`)
and the expected outputs (`memout.txt`, `regout.txt`, `traceinst.txt`, `traceunit.txt`).

- `memin.txt` is built from `prog.asm`: `python tools/asm.py tests/test1/prog.asm tests/test1/memin.txt`
- Run everything (Windows, after Build Solution): `tests\run_tests.bat` (exact `fc /b` comparison, PASS/FAIL per folder)
- `unit/test_io.c` tests `io.c` alone (no engine): it rebuilds the example's state by hand and prints the four files.

**How the expected outputs were produced.** The timing tables below were worked out **by hand** from the
cycle rules, before running the simulator. Only then was `sim.exe` run and compared; it matched on the first
run. As a third, independent check, `tools/refsim.py` (a separate Python model) also matches all folders.

| Folder | What it checks |
|--------|----------------|
| `example` | The course example (`example_081126`), unchanged |
| `test1` | Register hazards: structural (1 LD), RAW chains, **WAR** that delays Write Result, **WAW** that delays Issue. traceunit on `ADD0` (the unit stalled by WAR) |
| `test2` | Memory hazards: WAR / RAW / WAW through memory to the same address, independent addresses in parallel, 2 ST units (structural). traceunit on `ST0` (shows `-` for the unused Fi/Fj) |
| `test3` | Long structural stall (DIV delay 20) that fills the 16-entry queue and wraps the circular buffer, 20 instructions, 16 back-to-back ADDs on one unit, `sub_nr_units = 0` (legal, no SUB in the program). traceunit on `DIV0` across two instructions |

## Cycle rules used

- A change made in cycle *t* is seen by the rest of the processor from cycle *t+1*.
- pc *k* is fetched in cycle *k* (while the queue has room); Issue is in order, one per cycle, from cycle 1.
- Issue needs a free unit (freed by a Write Result in cycle *w* → free from *w+1*) and no WAW (pending writer of DST).
- Read Operands (RO) when both sources are ready (producer wrote in *w* → RO ≥ *w+1*). RO is the first execute cycle:
  `End = RO + delay − 1`, `WR ≥ End + 1`.
- WAR: WR waits while an earlier unit still has to read the old value (its R = Yes); that unit's RO in cycle *r* → WR ≥ *r+1*.
- Memory: LD's RO waits for every earlier busy ST to the same address; ST's RO waits for every earlier busy LD/ST to it.
  LD reads memory in its RO cycle, ST writes memory in its WR cycle.
- traceunit prints the state at the **start** of a cycle: a unit is shown from Issue+1 to WR (inclusive).

## test1 — register hazards

Config: ADD 1×2, SUB 1×2, MUL 2×6, DIV 1×10, LD 1×2, ST 1×2 (units × delay).

| pc | Instruction | Unit | Issue | RO | End | WR | Why |
|----|-------------|------|-------|----|-----|----|-----|
| 0 | LD F6, 34 | LD0 | 1 | 2 | 3 | 4 | |
| 1 | LD F2, 45 | LD0 | 5 | 6 | 7 | 8 | structural: only one LD unit, free from 5 |
| 2 | MULT F0, F2, F4 | MUL0 | 6 | 9 | 14 | 15 | in order after pc1; RAW F2 (written at 8) |
| 3 | SUB F8, F6, F2 | SUB0 | 7 | 9 | 10 | 11 | RAW F2 |
| 4 | DIV F10, F0, F6 | DIV0 | 8 | 16 | 25 | 26 | RAW F0 (written at 15) |
| 5 | ADD F6, F8, F2 | ADD0 | 9 | 12 | 13 | **17** | RAW F8 (11); **WAR**: DIV reads old F6 at 16 → WR at 17, not 14 |
| 6 | MULT F10, F1, F1 | MUL0 | **27** | 28 | 33 | 34 | **WAW**: DIV writes F10 at 26 → issue at 27. MUL0 is free again (lowest index) |

Values: F0 = 3·4 = 12, F8 = 2−3 = −1, F6 = −1+3 = 2, F10 = 1·1 = 1 (the DIV's 6 is overwritten). No stores, so memout = memin.

## test2 — memory hazards

Config: ADD/SUB/MUL/DIV 1×1, LD 2×3, ST 2×2. MEM[20] = 1.5, MEM[22] = −4.0.

| pc | Instruction | Unit | Issue | RO | End | WR | Why |
|----|-------------|------|-------|----|-----|----|-----|
| 0 | LD F1, 20 | LD0 | 1 | 2 | 4 | 5 | reads MEM[20] = 1.5 |
| 1 | ST 20, F2 | ST0 | 2 | **6** | 7 | 8 | **WAR (memory)**: earlier LD0 to address 20 busy until 5 |
| 2 | LD F3, 20 | LD1 | 3 | **9** | 11 | 12 | **RAW (memory)**: ST0 writes MEM[20] at 8 → reads the new 2.0 at 9 |
| 3 | ADD F4, F1, F3 | ADD0 | 4 | 13 | 13 | 14 | RAW F1 (5) and F3 (12) |
| 4 | ST 21, F4 | ST1 | 5 | 15 | 16 | 17 | RAW F4; different address, no memory wait |
| 5 | ST 20, F4 | ST0 | **9** | 15 | 16 | 17 | structural: both ST busy, ST0 free from 9; LD1 (addr 20) done at 12; RAW F4 |
| 6 | LD F5, 22 | LD0 | 10 | 11 | 13 | 14 | other address: runs in parallel |

Values: F1 = 1.5, F3 = 2.0, F4 = 3.5, F5 = −4.0; MEM[20] = 3.5, MEM[21] = 3.5.
traceunit `ST0`: Fi and Fj are unused (printed `-`), an unused source counts as ready (Rj = Yes until RO).

## test3 — structural stall, full queue, long program

Config: ADD 1×1, **SUB 0**, MUL 1×3, DIV 1×20, LD 1×1, ST 1×1.

| pc | Instruction | Unit | Issue | RO | End | WR | Why |
|----|-------------|------|-------|----|-----|----|-----|
| 0 | DIV F1, F2, F4 | DIV0 | 1 | 2 | 21 | 22 | delay 20 |
| 1 | DIV F3, F6, F2 | DIV0 | **23** | 24 | 43 | 44 | structural: one DIV unit. Meanwhile the queue fills (16 entries) |
| 2+k (k=0..15) | ADD F5, F5, F1 | ADD0 | 24+3k | 25+3k | 25+3k | 26+3k | one ADD unit → a new ADD every 3 cycles (also WAW/RAW on F5, already cleared) |
| 18 | ST 100, F5 | ST0 | 70 | 72 | 72 | 73 | RAW F5: last ADD writes at 71 |

Values: F1 = 0.5, F3 = 3, F5 = 5 + 16·0.5 = 13; MEM[100] = 13.0.
The ADDs and the ST pass through the queue after it wrapped around, so a bug in the circular buffer would
change the instruction order and the output.
