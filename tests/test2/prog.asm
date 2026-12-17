# test2 - memory hazards and LD/ST units (trace_unit = ST0)
#   pc1 ST  waits for pc0 LD  to the same address (WAR through memory)
#   pc2 LD  waits for pc1 ST  to the same address (RAW through memory)
#   pc5 ST  waits for pc2 LD  to the same address, and for F4 (RAW)
#   pc4 ST  to another address and pc6 LD to another address do not wait
#   structural: two ST units, pc5 waits for a free one
LD   F1, 20          # F1 = MEM[20] = 1.5
ST   20, F2          # MEM[20] = 2.0
LD   F3, 20          # F3 = MEM[20] = 2.0 (the new value)
ADD  F4, F1, F3      # F4 = 3.5
ST   21, F4          # MEM[21] = 3.5
ST   20, F4          # MEM[20] = 3.5
LD   F5, 22          # F5 = MEM[22] = -4.0
HALT
.word 20 1.5
.word 22 -4.0
