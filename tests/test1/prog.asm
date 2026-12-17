# test1 - register hazards, based on the lecture example (Hennessy & Patterson)
# Checks: structural (1 LD unit), RAW (MULT waits F2, DIV waits F0),
#         WAR on F6 (ADD may not write F6 before DIV reads the old F6),
#         values: F0=3*4=12, F8=2-3=-1, F10=12/2=6, F6=-1+3=2
LD   F6, 34
LD   F2, 45
MULT F0, F2, F4
SUB  F8, F6, F2
DIV  F10, F0, F6
ADD  F6, F8, F2
HALT
.word 34 2.0
.word 45 3.0
