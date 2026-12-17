# test3 - structural hazards, WAW chain, ST->LD through memory,
#         22 instructions so the 16-entry instruction queue fills and wraps around
DIV  F1, F2, F4      # F1 = 2/4 = 0.5   (long DIV)
MULT F3, F1, F4      # RAW on F1        F3 = 2
MULT F5, F2, F2      # 1 MUL unit -> structural stall, F5 = 4
SUB  F6, F7, F2      # F6 = 5
SUB  F7, F8, F2      # 1 SUB unit -> structural; WAR: previous SUB reads F7. F7 = 6
ADD  F8, F9, F10     # WAR: SUB above reads F8.  F8 = 19
ADD  F9, F3, F5      # RAW on F3, F5.   F9 = 6
ST   100, F9         # MEM[100] = 6
LD   F10, 100        # waits for the ST (same address). F10 = 6
ADD  F12, F12, F11   # ten times: WAW chain on F12 -> each waits for the previous
ADD  F12, F12, F11
ADD  F12, F12, F11
ADD  F12, F12, F11
ADD  F12, F12, F11
ADD  F12, F12, F11
ADD  F12, F12, F11
ADD  F12, F12, F11
ADD  F12, F12, F11
ADD  F12, F12, F11   # F12 = 12 + 10*11 = 122
ST   101, F12        # MEM[101] = 122
HALT
