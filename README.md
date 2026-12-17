# Tests

Every folder holds the inputs (`cfg.txt`, `memin.txt`), the program source (`prog.asm`)
and the expected outputs (`memout.txt`, `regout.txt`, `traceinst.txt`, `traceunit.txt`).
`memin.txt` is built from `prog.asm` with `python tools/asm.py prog.asm memin.txt`.

Run all tests (Windows, after building the solution):

```
tests\run_tests.bat                 (uses x64\Debug\sim.exe)
tests\run_tests.bat path\to\sim.exe
```

The expected outputs were checked two ways: by hand (scoreboard tables, as in class)
and with an independent reference model, `tools/refsim.py`, written separately from the C engine:
`python tools/refsim.py tests/test1` compares a folder's outputs with the model.

| Folder | What it checks |
|--------|----------------|
| `example` | The course example (`example_081126`), unchanged |
| `test1` | Register hazards, based on the lecture example: structural (1 LD unit), RAW, **WAR on F6** (ADD finishes at 13 but writes only at 21, after DIV reads the old F6 at 20) |
| `test2` | Memory hazards: ST/LD/ST/LD to the same address keep program order; F2=1.0, F4=3.0, MEM[5]=3.0 |
| `test3` | Structural hazards (1 MUL, 1 SUB), WAR on F7/F8, ST→LD through memory, a WAW chain of 10 ADDs on F12, and 22 instructions so the 16-entry queue fills and wraps around |

## test3 timing (expected traceinst)

| pc | Instruction | Unit | Issue | RO | End | WR | Why |
|----|-------------|------|-------|----|-----|----|-----|
| 0 | DIV F1,F2,F4 | DIV0 | 1 | 2 | 9 | 10 | delay 8 |
| 1 | MULT F3,F1,F4 | MUL0 | 2 | 11 | 14 | 15 | RAW F1 (written at 10) |
| 2 | MULT F5,F2,F2 | MUL0 | 16 | 17 | 20 | 21 | structural: only 1 MUL, free from 16 |
| 3 | SUB F6,F7,F2 | SUB0 | 17 | 18 | 20 | 21 | in-order issue behind pc 2 |
| 4 | SUB F7,F8,F2 | SUB0 | 22 | 23 | 25 | 26 | structural: only 1 SUB |
| 5 | ADD F8,F9,F10 | ADD0 | 23 | 24 | 24 | 25 | WAR on F8 already cleared (pc 4 read it at 23) |
| 6 | ADD F9,F3,F5 | ADD1 | 24 | 25 | 25 | 26 | — |
| 7 | ST 100,F9 | ST0 | 25 | 27 | 27 | 28 | RAW F9 (written at 26) |
| 8 | LD F10,100 | LD0 | 26 | 29 | 30 | 31 | memory: waits for ST to address 100 |
| 9–18 | ADD F12,F12,F11 ×10 | ADD0 | 27, 30, …, 54 | +1 | +1 | +2 | WAW chain: each issues the cycle after the previous one wrote F12 |
| 19 | ST 101,F12 | ST0 | 55 | 57 | 57 | 58 | RAW F12 (written at 56) |

Final values: F1=0.5, F3=2, F5=4, F6=5, F7=6, F8=19, F9=6, F10=6, F12=122, MEM[100]=6.0, MEM[101]=122.0
