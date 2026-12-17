# test3 - structural hazard, full instruction queue, long program (trace_unit = DIV0)
#   one DIV unit with delay 20: pc1 waits 22 cycles for it, meanwhile
#   the 16-entry queue fills up and the circular buffer wraps around
#   one ADD unit: the 16 ADDs issue every 3 cycles (structural + WAW/RAW on F5)
#   sub_nr_units = 0 is legal because the program has no SUB
DIV  F1, F2, F4      # F1 = 2 / 4 = 0.5
DIV  F3, F6, F2      # F3 = 6 / 2 = 3
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ADD  F5, F5, F1
ST   100, F5         # MEM[100] = F5
HALT
