/*
 * instruction.c
 * Functions that work on a single instruction or a single number:
 * decoding, calculating the result, and converting between float and bits.
 */

#include "sim.h"
#include <string.h>

/*
 * Splits a 32 bit instruction into its fields:
 *
 *   31-28 | 27-24  | 23-20 | 19-16 | 15-12 | 11-0
 *     0   | opcode |  dst  | src0  | src1  | imm
 */
Instruction decode_instruction(uint32_t code, int pc)
{
    Instruction inst;

    inst.code   = code;
    inst.pc     = pc;
    inst.opcode = (code >> 24) & 0xF;
    inst.dst    = (code >> 20) & 0xF;
    inst.src0   = (code >> 16) & 0xF;
    inst.src1   = (code >> 12) & 0xF;
    inst.imm    = code & 0xFFF;

    return inst;
}

/* Calculates the result of ADD, SUB, MULT and DIV */
float calculate(int opcode, float a, float b)
{
    if (opcode == OP_ADD) {
        return a + b;
    }
    if (opcode == OP_SUB) {
        return a - b;
    }
    if (opcode == OP_MULT) {
        return a * b;
    }
    return a / b;       /* OP_DIV */
}

/*
 * The memory holds 32 bit words, and the registers hold floats.
 * These two functions copy the bits as they are, without changing them.
 * For example, the bits 0x40000000 are the number 2.0.
 * (A regular cast is wrong here, it would give 1073741824.0)
 */
float bits_to_float(uint32_t bits)
{
    float number;

    memcpy(&number, &bits, sizeof(number));
    return number;
}

uint32_t float_to_bits(float number)
{
    uint32_t bits;

    memcpy(&bits, &number, sizeof(bits));
    return bits;
}
