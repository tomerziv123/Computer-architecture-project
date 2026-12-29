/*
 * test_io.c
 * Small tests for the functions in input.c and instruction.c, without running
 * the whole simulator. It is a separate program with its own main, so it is
 * not part of the Visual Studio project.
 *
 * How to build and run (from the main folder of the project, in the
 * Developer PowerShell of Visual Studio):
 *   cl tests\unit\test_io.c sim\input.c sim\instruction.c
 *   .\test_io.exe
 *
 * Some of the tests use illegal files on purpose, so it is OK that error
 * messages are printed. Only the last line is important.
 */

#include "../../sim/sim.h"
#include <string.h>

#define TEST_FILE "test_io_temp.txt"

/* A legal config file. We use parts of it to build illegal files too. */
#define UNITS_LINES "add_nr_units = 2\nsub_nr_units = 0\nmul_nr_units = 64\n" \
                    "div_nr_units = 1\nld_nr_units = 1\nst_nr_units = 1\n"
#define DELAY_LINES "sub_delay = 3\nmul_delay = 4\ndiv_delay = 5\n" \
                    "ld_delay = 6\nst_delay = 7\ntrace_unit = MUL3\n"

static int num_failed = 0;

static void check(bool passed, const char *test_name)
{
    if (!passed) {
        printf("FAILED: %s\n", test_name);
        num_failed++;
    }
}

/* Creates the temporary file that the tests read */
static void create_file(const char *text)
{
    FILE *file = fopen(TEST_FILE, "w");

    if (file != NULL) {
        fprintf(file, "%s", text);
        fclose(file);
    }
}

static void test_decode(void)
{
    Instruction inst;

    inst = decode_instruction(0x02553000, 1);       /* ADD F5, F5, F3 */
    check(inst.opcode == OP_ADD, "opcode of ADD");
    check(inst.dst == 5, "dst of ADD");
    check(inst.src0 == 5, "src0 of ADD");
    check(inst.src1 == 3, "src1 of ADD");
    check(inst.pc == 1, "pc of ADD");

    inst = decode_instruction(0x01005007, 2);       /* ST 7, F5 */
    check(inst.opcode == OP_ST, "opcode of ST");
    check(inst.src1 == 5, "src1 of ST");
    check(inst.imm == 7, "imm of ST");

    inst = decode_instruction(0x00000FFF, 0);       /* LD F0, 4095 */
    check(inst.imm == 4095, "the biggest imm");

    inst = decode_instruction(0x06000000, 4);
    check(inst.opcode == OP_HALT, "opcode of HALT");
}

static void test_calculate(void)
{
    check(calculate(OP_ADD, 6.0f, 2.0f) == 8.0f, "ADD");
    check(calculate(OP_SUB, 6.0f, 2.0f) == 4.0f, "SUB");
    check(calculate(OP_MULT, 6.0f, 2.0f) == 12.0f, "MULT");
    check(calculate(OP_DIV, 6.0f, 2.0f) == 3.0f, "DIV");
}

static void test_float_bits(void)
{
    check(bits_to_float(0x40000000) == 2.0f, "bits to 2.0");
    check(bits_to_float(0xBFC00000) == -1.5f, "bits to -1.5");
    check(float_to_bits(7.0f) == 0x40E00000, "7.0 to bits");
}

static void test_read_config(void)
{
    Config config;

    create_file(UNITS_LINES "add_delay = 2\n" DELAY_LINES);
    check(read_config(TEST_FILE, &config), "legal config");
    check(config.num_units[OP_ADD] == 2, "add_nr_units");
    check(config.num_units[OP_SUB] == 0, "0 units is legal");
    check(config.num_units[OP_MULT] == 64, "64 units is legal");
    check(config.delay[OP_ADD] == 2, "add_delay");
    check(config.delay[OP_ST] == 7, "st_delay");
    check(strcmp(config.trace_unit, "MUL3") == 0, "trace_unit");

    create_file("\n# comment\n" UNITS_LINES "add_delay=2\n" DELAY_LINES);
    check(read_config(TEST_FILE, &config), "empty line, comment, no spaces");

    create_file(UNITS_LINES "add_delay = 0\n" DELAY_LINES);
    check(!read_config(TEST_FILE, &config), "delay 0 is illegal");

    create_file(UNITS_LINES "add_delay = two\n" DELAY_LINES);
    check(!read_config(TEST_FILE, &config), "delay that is not a number");

    create_file(UNITS_LINES DELAY_LINES);
    check(!read_config(TEST_FILE, &config), "missing add_delay");

    check(!read_config("no_such_file.txt", &config), "missing config file");
}

static void test_read_memory(void)
{
    static uint32_t memory[MEMORY_SIZE];

    /* Upper case, an empty line, lower case */
    create_file("0020000A\n\n40e00000\n");
    check(read_memory(TEST_FILE, memory), "legal memory file");
    check(memory[0] == 0x0020000A, "upper case hex");
    check(memory[1] == 0, "an empty line is 0");
    check(memory[2] == 0x40E00000, "lower case hex");
    check(memory[3] == 0, "missing lines are 0");

    create_file("0020000A\nhello\n");
    check(!read_memory(TEST_FILE, memory), "a line that is not hex");

    create_file("123456789\n");
    check(!read_memory(TEST_FILE, memory), "more than 8 digits");
}

int main(void)
{
    test_decode();
    test_calculate();
    test_float_bits();
    test_read_config();
    test_read_memory();
    remove(TEST_FILE);

    if (num_failed > 0) {
        printf("%d tests failed\n", num_failed);
        return 1;
    }
    printf("All the tests passed\n");
    return 0;
}
