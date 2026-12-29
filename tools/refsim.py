# refsim.py
# A second version of the simulator, written in Python. We use it only to check
# the C simulator: if both of them give the same output, a bug is less likely.
#
# How to run:   python refsim.py ../tests/test1
#
# It runs cfg.txt and memin.txt from the folder, and compares the results with
# the output files that are in the same folder.

import copy
import os
import struct
import sys

LD, ST, ADD, SUB, MULT, DIV, HALT = range(7)
UNIT_NAMES = ["LD", "ST", "ADD", "SUB", "MUL", "DIV"]     # index = opcode

MEMORY_SIZE = 4096
QUEUE_SIZE = 16


class Unit:
    """One functional unit. None means no register / no unit."""
    def __init__(self, name, opcode):
        self.name = name
        self.opcode = opcode
        self.busy = False
        self.Fi = None
        self.Fj = None
        self.Fk = None
        self.Qj = None
        self.Qk = None
        self.Rj = False
        self.Rk = False
        self.address = 0
        self.number = 0             # which instruction it is, in issue order
        self.operands_read = False
        self.exec_end = 0
        self.result = 0.0


class State:
    """Everything that changes from cycle to cycle"""
    def __init__(self, units, memory):
        self.units = units
        self.memory = memory
        self.registers = [float(i) for i in range(16)]
        self.writer = [None] * 16   # the name of the unit that will write Fi
        self.queue = []             # pairs of (pc, code)
        self.pc = 0
        self.fetch_done = False
        self.issue_done = False


# ---------------- Floats ----------------

def bits_to_float(bits):
    return struct.unpack("<f", struct.pack("<I", bits))[0]


def float_to_bits(number):
    return struct.unpack("<I", struct.pack("<f", number))[0]


def round_to_32_bits(number):
    """Python uses 64 bit floats, so we round every result to 32 bits"""
    try:
        return bits_to_float(float_to_bits(number))
    except OverflowError:
        # The number is too big for 32 bits
        return float("inf") if number > 0 else float("-inf")


def divide(a, b):
    """Division like in C. In Python, dividing by zero is an error."""
    if b != 0:
        return a / b
    if a == 0 or a != a:            # 0/0 or nan/0
        return float("nan")
    same_sign = (str(a)[0] == "-") == (str(b)[0] == "-")
    return float("inf") if same_sign else float("-inf")


def calculate(opcode, a, b):
    if opcode == ADD:
        return round_to_32_bits(a + b)
    if opcode == SUB:
        return round_to_32_bits(a - b)
    if opcode == MULT:
        return round_to_32_bits(a * b)
    return round_to_32_bits(divide(a, b))


# ---------------- Reading the input files ----------------

def read_config(path):
    config = {}
    with open(path) as file:
        for line in file:
            if "=" in line:
                name, value = line.split("=")
                config[name.strip()] = value.strip()
    return config


def read_memory(path):
    memory = [0] * MEMORY_SIZE
    with open(path) as file:
        for address, word in enumerate(file.read().split()):
            memory[address] = int(word, 16)
    return memory


# ---------------- The stages ----------------
# Like in the C code: decide by "now", and change only "next".

def fetch(now, next):
    if now.fetch_done or len(now.queue) == QUEUE_SIZE:
        return
    code = now.memory[now.pc]
    next.queue.append((now.pc, code))
    next.pc = now.pc + 1
    if (code >> 24) & 0xF == HALT or next.pc == MEMORY_SIZE:
        next.fetch_done = True


def issue(now, next, cycle, trace):
    if now.issue_done or len(now.queue) == 0:
        return

    pc, code = now.queue[0]
    opcode = (code >> 24) & 0xF
    dst = (code >> 20) & 0xF
    src0 = (code >> 16) & 0xF
    src1 = (code >> 12) & 0xF

    if opcode == HALT:
        next.issue_done = True
        return

    if opcode == LD:
        Fi, Fj, Fk = dst, None, None
    elif opcode == ST:
        Fi, Fj, Fk = None, None, src1
    else:
        Fi, Fj, Fk = dst, src0, src1

    # Structural hazard
    free_units = []
    for i, unit in enumerate(now.units):
        if unit.opcode == opcode and not unit.busy:
            free_units.append(i)
    if len(free_units) == 0:
        return

    # WAW hazard
    if Fi is not None and now.writer[Fi] is not None:
        return

    unit = next.units[free_units[0]]
    unit.busy = True
    unit.Fi = Fi
    unit.Fj = Fj
    unit.Fk = Fk
    unit.Qj = now.writer[Fj] if Fj is not None else None
    unit.Qk = now.writer[Fk] if Fk is not None else None
    unit.Rj = unit.Qj is None
    unit.Rk = unit.Qk is None
    unit.address = code & 0xFFF
    unit.number = len(trace)
    unit.operands_read = False

    if Fi is not None:
        next.writer[Fi] = unit.name

    trace.append({"code": code, "pc": pc, "unit": unit.name, "issue": cycle})
    next.queue.pop(0)


def has_memory_hazard(now, unit):
    if unit.opcode not in (LD, ST):
        return False
    for other in now.units:
        if (other.busy and other.opcode in (LD, ST)
                and other.address == unit.address
                and other.number < unit.number
                and ST in (unit.opcode, other.opcode)):
            return True
    return False


def read_operands(now, next, cycle, trace, config):
    for i, unit in enumerate(now.units):
        if not unit.busy or unit.operands_read:
            continue
        if not unit.Rj or not unit.Rk:              # RAW hazard
            continue
        if has_memory_hazard(now, unit):
            continue

        if unit.opcode == LD:
            result = bits_to_float(now.memory[unit.address])
        elif unit.opcode == ST:
            result = now.registers[unit.Fk]
        else:
            result = calculate(unit.opcode, now.registers[unit.Fj],
                               now.registers[unit.Fk])

        delay = int(config[UNIT_NAMES[unit.opcode].lower() + "_delay"])
        next.units[i].result = result
        next.units[i].exec_end = cycle + delay - 1
        next.units[i].operands_read = True
        next.units[i].Rj = False
        next.units[i].Rk = False
        trace[unit.number]["read"] = cycle
        trace[unit.number]["exec_end"] = cycle + delay - 1


def has_war_hazard(now, unit):
    if unit.Fi is None:
        return False
    for other in now.units:
        if other.busy and other.Fj == unit.Fi and other.Rj:
            return True
        if other.busy and other.Fk == unit.Fi and other.Rk:
            return True
    return False


def write_result(now, next, cycle, trace):
    for i, unit in enumerate(now.units):
        if not unit.busy or not unit.operands_read or cycle <= unit.exec_end:
            continue
        if has_war_hazard(now, unit):
            continue

        if unit.opcode == ST:
            next.memory[unit.address] = float_to_bits(unit.result)
        else:
            next.registers[unit.Fi] = unit.result
            next.writer[unit.Fi] = None
            # Tell the units that wait for us that the operand is ready
            for other in next.units:
                if other.busy and other.Qj == unit.name:
                    other.Qj = None
                    other.Rj = True
                if other.busy and other.Qk == unit.name:
                    other.Qk = None
                    other.Rk = True

        next.units[i].busy = False
        trace[unit.number]["write"] = cycle


# ---------------- Running and comparing ----------------

def traceunit_line(cycle, unit):
    line = str(cycle) + " " + unit.name
    for register in (unit.Fi, unit.Fj, unit.Fk):
        line += " -" if register is None else " F" + str(register)
    for producer in (unit.Qj, unit.Qk):
        line += " -" if producer is None else " " + producer
    for ready in (unit.Rj, unit.Rk):
        line += " Yes" if ready else " No"
    return line


def is_finished(state):
    for unit in state.units:
        if unit.busy:
            return False
    return state.issue_done or (state.fetch_done and len(state.queue) == 0)


def run(config, memory):
    """Runs the program. Returns the lines of the 4 output files."""
    units = []
    for opcode, name in enumerate(UNIT_NAMES):
        for i in range(int(config[name.lower() + "_nr_units"])):
            units.append(Unit(name + str(i), opcode))

    now = State(units, memory)
    trace = []
    traceunit = []
    cycle = 0

    while not is_finished(now):
        for unit in now.units:
            if unit.busy and unit.name == config["trace_unit"]:
                traceunit.append(traceunit_line(cycle, unit))

        next = copy.deepcopy(now)
        fetch(now, next)
        issue(now, next, cycle, trace)
        read_operands(now, next, cycle, trace, config)
        write_result(now, next, cycle, trace)
        now = next
        cycle += 1

    # Don't write the zeros at the end of the memory
    num_lines = MEMORY_SIZE
    while num_lines > 0 and now.memory[num_lines - 1] == 0:
        num_lines -= 1

    traceinst = []
    for t in trace:
        traceinst.append("%08x %d %s %d %d %d %d" % (
            t["code"], t["pc"], t["unit"],
            t["issue"], t["read"], t["exec_end"], t["write"]))

    return {
        "memout.txt": ["%08x" % word for word in now.memory[:num_lines]],
        "regout.txt": ["%f" % register for register in now.registers],
        "traceinst.txt": traceinst,
        "traceunit.txt": traceunit,
    }


def main():
    if len(sys.argv) != 2:
        sys.exit("Usage: python refsim.py test_folder")

    folder = sys.argv[1]
    config = read_config(os.path.join(folder, "cfg.txt"))
    memory = read_memory(os.path.join(folder, "memin.txt"))
    results = run(config, memory)

    all_match = True
    for file_name, expected_lines in results.items():
        with open(os.path.join(folder, file_name)) as file:
            lines = file.read().splitlines()
        if lines == expected_lines:
            print(file_name, "MATCH")
        else:
            print(file_name, "DIFFERENT")
            all_match = False

    if not all_match:
        sys.exit(1)


main()
