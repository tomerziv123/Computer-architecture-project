# asm.py
# A small assembler that we use to build memin.txt for the tests.
#
# How to run:   python asm.py prog.asm memin.txt
#
# The syntax of the .asm file:
#   LD   F3, 9          F3 = MEM[9]
#   ST   7, F5          MEM[7] = F5
#   ADD  F5, F5, F3     F5 = F5 + F3    (also SUB, MULT and DIV)
#   HALT
#   .word 9 2.0         puts the float 2.0 in MEM[9]
#   .word 9 0x40000000  puts these exact bits in MEM[9]
# Everything after a # is a comment.

import struct
import sys

OPCODES = {"LD": 0, "ST": 1, "ADD": 2, "SUB": 3, "MULT": 4, "DIV": 5, "HALT": 6}


def register_number(text):
    """Converts a register name to its number: "F12" -> 12"""
    if text[0] not in "Ff":
        sys.exit("Error: " + text + " is not a register")
    number = int(text[1:])
    if number < 0 or number > 15:
        sys.exit("Error: there is no register " + text)
    return number


def float_to_bits(number):
    """Returns the 32 bits of a float: 2.0 -> 0x40000000"""
    float_bytes = struct.pack("<f", number)
    return struct.unpack("<I", float_bytes)[0]


def word_value(text):
    """The value of a .word line, a hex number or a float"""
    if text.lower().startswith("0x"):
        return int(text, 16)
    return float_to_bits(float(text))


def encode_instruction(words):
    """Builds the 32 bits of one instruction.
    words is the line after we split it, like ["ADD", "F5", "F5", "F3"]"""
    name = words[0].upper()
    dst = 0
    src0 = 0
    src1 = 0
    imm = 0

    if name not in OPCODES:
        sys.exit("Error: unknown instruction " + name)

    if name == "LD":
        dst = register_number(words[1])
        imm = int(words[2], 0)
    elif name == "ST":
        imm = int(words[1], 0)
        src1 = register_number(words[2])
    elif name != "HALT":
        dst = register_number(words[1])
        src0 = register_number(words[2])
        src1 = register_number(words[3])

    return (OPCODES[name] << 24) | (dst << 20) | (src0 << 16) | (src1 << 12) | imm


def main():
    if len(sys.argv) != 3:
        sys.exit("Usage: python asm.py prog.asm memin.txt")

    memory = {}     # address -> value
    pc = 0

    with open(sys.argv[1]) as asm_file:
        for line in asm_file:
            line = line.split("#")[0]       # remove the comment
            line = line.replace(",", " ")
            words = line.split()

            if len(words) == 0:
                continue

            if words[0].lower() == ".word":
                address = int(words[1], 0)
                memory[address] = word_value(words[2])
            else:
                memory[pc] = encode_instruction(words)
                pc += 1

    # Write all the memory until the last address that we used.
    # "\r\n" is the Windows end of line, like in the example of the course.
    last_address = max(memory)
    with open(sys.argv[2], "w", newline="") as memin_file:
        for address in range(last_address + 1):
            value = memory.get(address, 0)
            memin_file.write("%08X\r\n" % value)


main()
