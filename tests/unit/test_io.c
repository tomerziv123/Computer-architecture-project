/*
 * test_io.c - Unit tests for io.c, independent of the engine.    [Partner B]
 *
 * Rebuilds, by hand, the simulator state that the course example
 * (tests/example) reaches, and checks that io.c prints exactly the
 * expected files. Run:
 *   test_io <example_dir> <out_dir>
 * then compare the .txt files in <out_dir> with those in <example_dir>.
 */

#include "../../sim/sim.h"

#include <stdlib.h>
#include <string.h>
#include <math.h>

static int failures = 0;

#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static void path_join(char *buf, size_t n, const char *dir, const char *file)
{
    snprintf(buf, n, "%s/%s", dir, file);
}

/* Build the units[] array the way sim_init should: type by type, in
 * UnitType order. Returns the global id of the first unit of `type`. */
static int first_id(const Config *cfg, UnitType type)
{
    int t, id = 0;
    for (t = 0; t < (int)type; t++)
        id += cfg->nr_units[t];
    return id;
}

static void build_units(Simulator *sim)
{
    int t, k, id = 0;
    for (t = 0; t < NUM_UNIT_TYPES; t++)
        for (k = 0; k < sim->cfg.nr_units[t]; k++, id++) {
            memset(&sim->cur.units[id], 0, sizeof(Unit));
            sim->cur.units[id].type = (UnitType)t;
            sim->cur.units[id].index = k;
            sim->cur.units[id].Fi = sim->cur.units[id].Fj = sim->cur.units[id].Fk = NONE;
            sim->cur.units[id].Qj = sim->cur.units[id].Qk = NONE;
        }
    sim->num_units = id;
}

/* ---- pure function tests --------------------------------------------- */

static void test_pure(void)
{
    Instruction in;
    Unit u;
    char buf[UNIT_NAME_LEN];

    /* decode: ADD F5, F5, F3 */
    in = decode_instruction(0x02553000u, 1);
    CHECK(in.opcode == OP_ADD && in.dst == 5 && in.src0 == 5 && in.src1 == 3 && in.imm == 0);
    CHECK(in.pc == 1 && in.raw == 0x02553000u);
    /* decode: ST 7, F5 */
    in = decode_instruction(0x01005007u, 2);
    CHECK(in.opcode == OP_ST && in.src1 == 5 && in.imm == 7);
    /* decode: LD F2, 10 and HALT */
    in = decode_instruction(0x0020000Au, 3);
    CHECK(in.opcode == OP_LD && in.dst == 2 && in.imm == 10);
    CHECK(decode_instruction(0x06000000u, 4).opcode == OP_HALT);
    /* full 12-bit immediate */
    CHECK(decode_instruction(0x00000FFFu, 0).imm == 4095);

    /* float conversions */
    CHECK(u32_to_float(0x40000000u) == 2.0f);
    CHECK(u32_to_float(0x40e00000u) == 7.0f);
    CHECK(float_to_u32(3.0f) == 0x40400000u);
    CHECK(float_to_u32(-1.5f) == 0xBFC00000u);
    CHECK(float_to_u32(u32_to_float(0x7f800000u)) == 0x7f800000u); /* +inf */

    /* names */
    u.type = UT_MUL; u.index = 12;
    unit_name(&u, buf);
    CHECK(strcmp(buf, "MUL12") == 0);
    u.type = UT_LD; u.index = 0;
    unit_name(&u, buf);
    CHECK(strcmp(buf, "LD0") == 0);
    CHECK(opcode_to_unit_type(OP_MULT) == UT_MUL);
    CHECK(opcode_to_unit_type(OP_LD) == UT_LD);
    CHECK(opcode_to_unit_type(OP_ST) == UT_ST);
    CHECK(opcode_to_unit_type(OP_HALT) == NUM_UNIT_TYPES);
}

/* ---- config parser edge cases ---------------------------------------- */

static int write_text(const char *path, const char *text)
{
    FILE *fp = fopen(path, "wb");
    if (!fp) return -1;
    fputs(text, fp);
    fclose(fp);
    return 0;
}

static const char *GOOD_CFG =
    "\xEF\xBB\xBF"                       /* BOM */
    "# comment\r\n"
    "add_nr_units=2\r\n"
    "  sub_nr_units\t =  0 \r\n"         /* 0 units is legal */
    "\r\n"
    "MUL_NR_UNITS = 64\r\n"
    "div_nr_units = 1\r\nld_nr_units = 2\r\nst_nr_units = 1\r\n"
    "add_delay = 2\r\nsub_delay = 5\r\nmul_delay = 10\r\n"
    "div_delay = 20\r\nld_delay = 7\r\nst_delay = 1\r\n"
    "trace_unit = mul3\r\n";

static void test_config(const char *tmp_dir)
{
    char path[512];
    Config cfg;

    path_join(path, sizeof(path), tmp_dir, "cfg_test.txt");

    write_text(path, GOOD_CFG);
    CHECK(load_config(path, &cfg) == 0);
    CHECK(cfg.nr_units[UT_ADD] == 2 && cfg.nr_units[UT_SUB] == 0);
    CHECK(cfg.nr_units[UT_MUL] == 64 && cfg.delay[UT_ST] == 1);
    CHECK(strcmp(cfg.trace_unit, "MUL3") == 0);

    fprintf(stderr, "(the following errors are expected)\n");
    /* delay 0 -> rejected */
    write_text(path, "add_nr_units=1\nsub_nr_units=1\nmul_nr_units=1\ndiv_nr_units=1\n"
                     "ld_nr_units=1\nst_nr_units=1\nadd_delay=0\nsub_delay=1\nmul_delay=1\n"
                     "div_delay=1\nld_delay=1\nst_delay=1\ntrace_unit=ADD0\n");
    CHECK(load_config(path, &cfg) != 0);
    /* 65 units -> rejected */
    write_text(path, "add_nr_units=65\nsub_nr_units=1\nmul_nr_units=1\ndiv_nr_units=1\n"
                     "ld_nr_units=1\nst_nr_units=1\nadd_delay=1\nsub_delay=1\nmul_delay=1\n"
                     "div_delay=1\nld_delay=1\nst_delay=1\n");
    CHECK(load_config(path, &cfg) != 0);
    /* missing key -> rejected */
    write_text(path, "add_nr_units=1\n");
    CHECK(load_config(path, &cfg) != 0);
    /* non-numeric -> rejected */
    write_text(path, "add_nr_units=two\nsub_nr_units=1\nmul_nr_units=1\ndiv_nr_units=1\n"
                     "ld_nr_units=1\nst_nr_units=1\nadd_delay=1\nsub_delay=1\nmul_delay=1\n"
                     "div_delay=1\nld_delay=1\nst_delay=1\n");
    CHECK(load_config(path, &cfg) != 0);
    /* missing file */
    CHECK(load_config("no_such_file.txt", &cfg) != 0);
    fprintf(stderr, "(end of expected errors)\n");
}

static void test_memory_edge(const char *tmp_dir)
{
    char path[512];
    static uint32_t mem[MEM_SIZE];

    path_join(path, sizeof(path), tmp_dir, "mem_test.txt");
    /* upper/lower case, blank line in the middle = zero word, trailing blanks */
    write_text(path, "0020000A\r\n\r\n40e00000\r\n\r\n\r\n");
    CHECK(load_memory(path, mem) == 0);
    CHECK(mem[0] == 0x0020000Au && mem[1] == 0 && mem[2] == 0x40e00000u && mem[3] == 0);

    fprintf(stderr, "(the following error is expected)\n");
    write_text(path, "0020000A\nxyz\n");
    CHECK(load_memory(path, mem) != 0);
    fprintf(stderr, "(end of expected errors)\n");
}

/* ---- full example: produce the 5 output files ------------------------ */

static void run_example(const char *ex_dir, const char *out_dir)
{
    char path[512];
    Simulator *sim = (Simulator *)calloc(1, sizeof(Simulator));
    static uint32_t mem[MEM_SIZE];
    int ld0, ld1, add0, st0, i, cycle;
    FILE *fp;

    path_join(path, sizeof(path), ex_dir, "cfg.txt");
    CHECK(load_config(path, &sim->cfg) == 0);
    CHECK(strcmp(sim->cfg.trace_unit, "ADD0") == 0);
    path_join(path, sizeof(path), ex_dir, "memin.txt");
    CHECK(load_memory(path, mem) == 0);
    CHECK(mem[3] == 0x0020000Au && mem[10] == 0x40400000u && mem[11] == 0);

    build_units(sim);
    add0 = first_id(&sim->cfg, UT_ADD);
    ld0  = first_id(&sim->cfg, UT_LD);
    ld1  = ld0 + 1;
    st0  = first_id(&sim->cfg, UT_ST);
    sim->trace_unit_id = add0;

    /* traceunit: replay the ADD0 states at the start of cycles 0..21 */
    path_join(path, sizeof(path), out_dir, "traceunit.txt");
    fp = fopen(path, "w");
    for (cycle = 0; cycle <= 21; cycle++) {
        Unit *u = &sim->cur.units[add0];
        u->busy = (cycle >= 3 && cycle <= 12);
        u->op = OP_ADD; u->Fi = 5; u->Fj = 5; u->Fk = 3;
        u->Qj = NONE;
        u->Qk = (cycle <= 9) ? ld0 : NONE;
        u->Rj = (cycle <= 10);
        u->Rk = (cycle == 10);
        write_traceunit_line(fp, sim, cycle);
    }
    fclose(fp);

    /* traceinst */
    {
        static const struct { uint32_t raw; int pc, issue, read, end, wr; } t[] = {
            { 0x00300009u, 0, 1,  2,  8,  9 },
            { 0x02553000u, 1, 2, 10, 11, 12 },
            { 0x01005007u, 2, 3, 13, 19, 20 },
            { 0x0020000Au, 3, 4,  5, 11, 12 },
        };
        int ids[4];
        ids[0] = ld0; ids[1] = add0; ids[2] = st0; ids[3] = ld1;
        for (i = 0; i < 4; i++) {
            sim->log[i].inst = decode_instruction(t[i].raw, t[i].pc);
            sim->log[i].unit_id = ids[i];
            sim->log[i].cycle_issue = t[i].issue;
            sim->log[i].cycle_read = t[i].read;
            sim->log[i].cycle_exec_end = t[i].end;
            sim->log[i].cycle_write = t[i].wr;
        }
        sim->log_count = 4;
    }
    path_join(path, sizeof(path), out_dir, "traceinst.txt");
    CHECK(write_traceinst(path, sim) == 0);

    /* final registers and memory */
    for (i = 0; i < NUM_REGS; i++)
        sim->cur.regs[i] = (float)i;
    sim->cur.regs[3] = u32_to_float(mem[9]);                     /* LD F3 */
    sim->cur.regs[5] = 5.0f + sim->cur.regs[3];                  /* ADD   */
    sim->cur.regs[2] = u32_to_float(mem[10]);                    /* LD F2 */
    memcpy(sim->cur.mem, mem, sizeof(mem));
    sim->cur.mem[7] = float_to_u32(sim->cur.regs[5]);            /* ST    */

    path_join(path, sizeof(path), out_dir, "regout.txt");
    CHECK(write_regout(path, sim->cur.regs) == 0);
    path_join(path, sizeof(path), out_dir, "memout.txt");
    CHECK(write_memout(path, sim->cur.mem) == 0);

    free(sim);
}

int main(int argc, char *argv[])
{
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <example_dir> <out_dir>\n", argv[0]);
        return 2;
    }
    test_pure();
    test_config(argv[2]);
    test_memory_edge(argv[2]);
    run_example(argv[1], argv[2]);

    if (failures)
        fprintf(stderr, "%d check(s) FAILED\n", failures);
    else
        printf("all io.c checks passed\n");
    return failures ? 1 : 0;
}
