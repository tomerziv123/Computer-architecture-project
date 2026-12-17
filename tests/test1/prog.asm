# test1 - register hazards (based on the lecture example)
#   structural: one LD unit -> pc1 waits for LD0
#   RAW: MULT waits for F2, SUB waits for F2, DIV waits for F0, ADD waits for F8
#   WAR: ADD may not write F6 before DIV has read the old F6
#   WAW: the last MULT may not issue while DIV still has to write F10
LD   F6, 34          # F6  = MEM[34] = 2.0
LD   F2, 45          # F2  = MEM[45] = 3.0
MULT F0, F2, F4      # F0  = 3 * 4   = 12
SUB  F8, F6, F2      # F8  = 2 - 3   = -1
DIV  F10, F0, F6     # F10 = 12 / 2  = 6
ADD  F6, F8, F2      # F6  = -1 + 3  = 2
MULT F10, F1, F1     # F10 = 1 * 1   = 1
HALT
.word 34 2.0
.word 45 3.0
