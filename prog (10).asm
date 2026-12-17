# test2 - memory hazards: LD/ST to the same address must keep program order
# ST0 MEM[5]=F1(1.0) -> LD0 F2=MEM[5] waits for ST0 (RAW through memory)
# ST1 MEM[5]=F3(3.0) waits for LD0 and ST0 (WAR/WAW through memory)
# LD1 F4=MEM[5] waits for ST1.  Expected: F2=1.0, F4=3.0, MEM[5]=3.0
ST   5, F1
LD   F2, 5
ST   5, F3
LD   F4, 5
HALT
