/*
 * io.c - File I/O, instruction decoding and conversions        [Partner B]
 *
 * Everything that touches the outside world lives here:
 *   - parsing cfg.txt and memin.txt
 *   - splitting a 32-bit instruction word into its fields
 *   - float <-> IEEE-754 bit pattern conversions
 *   - unit names ("ADD0", "MUL12", ...)
 *   - writing memout.txt, regout.txt, traceinst.txt and traceunit.txt
 *
 * Output files are opened in text mode ("w"), so on Windows every '\n'
 * becomes CRLF, exactly like the course example files.
 */

#include "sim.h"   /* must be first: defines _CRT_SECURE_NO_WARNINGS */

#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>

#define LINE_BUF_LEN 256    /* longest input line we accept */

/* ---------------------------------------------------------------------- */
/* Small string helpers (file-local)                                      */
/* ---------------------------------------------------------------------- */

/* Remove leading and trailing whitespace (spaces, tabs, CR, LF) in place.
 * Returns a pointer to the first non-space character inside s. */
static char *trim(char *s)
{
    char *end;

    while (*s && isspace((unsigned char)*s))
        s++;
    end = s + strlen(s);
    while (end > s && isspace((unsigned char)end[-1]))
        end--;
    *end = '\0';
    return s;
}

/* Skip a UTF-8 byte order mark at the very start of a file, if present
 * (Notepad on Windows sometimes adds one). */
static char *skip_bom(char *s)
{
    if ((unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB &&
        (unsigned char)s[2] == 0xBF)
        return s + 3;
    return s;
}

/* Convert a string to lower / upper case in place. */
static void str_lower(char *s) { for (; *s; s++) *s = (char)tolower((unsigned char)*s); }
static void str_upper(char *s) { for (; *s; s++) *s = (char)toupper((unsigned char)*s); }

/* Parse a whole string as a decimal int. Returns 0 on success. */
static int parse_int(const char *s, int *out)
{
    char *end;
    long  v;

    errno = 0;
    v = strtol(s, &end, 10);
    if (end == s || *end != '\0' || errno != 0 || v < -1000000L || v > 1000000L)
        return -1;
    *out = (int)v;
    return 0;
}

/* ---------------------------------------------------------------------- */
/* cfg.txt                                                                */
/* ---------------------------------------------------------------------- */

/* One entry per numeric configuration key. */
typedef struct {
    const char *key;
    int         is_delay;   /* 0 -> nr_units[type], 1 -> delay[type] */
    UnitType    type;
} CfgKey;

static const CfgKey cfg_keys[] = {
    { "add_nr_units", 0, UT_ADD }, { "sub_nr_units", 0, UT_SUB },
    { "mul_nr_units", 0, UT_MUL }, { "div_nr_units", 0, UT_DIV },
    { "ld_nr_units",  0, UT_LD  }, { "st_nr_units",  0, UT_ST  },
    { "add_delay",    1, UT_ADD }, { "sub_delay",    1, UT_SUB },
    { "mul_delay",    1, UT_MUL }, { "div_delay",    1, UT_DIV },
    { "ld_delay",     1, UT_LD  }, { "st_delay",     1, UT_ST  },
};
#define NUM_CFG_KEYS ((int)(sizeof(cfg_keys) / sizeof(cfg_keys[0])))

/*
 * Parse cfg.txt. Each meaningful line is "key = value". We tolerate:
 * extra spaces/tabs, no spaces around '=', blank lines, CRLF, a UTF-8 BOM,
 * upper-case keys, and lines starting with '#' (comments).
 *
 * Validation:
 *   - every *_nr_units and *_delay key must appear;
 *   - 0 <= nr_units <= MAX_UNITS_PER_TYPE (0 is legal: a type the program
 *     does not use; the engine reports an error if it is needed);
 *   - delay >= 1 (a unit must execute for at least one cycle);
 *   - trace_unit is optional; if missing, traceunit.txt stays empty.
 * Unknown keys produce a warning and are ignored.
 */
int load_config(const char *path, Config *cfg)
{
    FILE *fp;
    char  line[LINE_BUF_LEN];
    int   seen[NUM_CFG_KEYS] = { 0 };
    int   line_no = 0;
    int   i, ok = 1;

    memset(cfg, 0, sizeof(*cfg));

    fp = fopen(path, "r");
    if (fp == NULL) {
        fprintf(stderr, "Error: cannot open config file '%s'\n", path);
        return -1;
    }

    while (fgets(line, sizeof(line), fp) != NULL) {
        char *s, *eq, *key, *val;
        int   value;

        line_no++;
        s = trim(line_no == 1 ? skip_bom(line) : line);
        if (*s == '\0' || *s == '#')
            continue;

        eq = strchr(s, '=');
        if (eq == NULL) {
            fprintf(stderr, "Error: %s:%d: expected 'key = value'\n", path, line_no);
            ok = 0;
            continue;
        }
        *eq = '\0';
        key = trim(s);
        val = trim(eq + 1);
        str_lower(key);

        if (strcmp(key, "trace_unit") == 0) {
            if (strlen(val) >= UNIT_NAME_LEN) {
                fprintf(stderr, "Error: %s:%d: trace_unit name too long\n", path, line_no);
                ok = 0;
                continue;
            }
            strcpy(cfg->trace_unit, val);
            str_upper(cfg->trace_unit);     /* "add0" -> "ADD0" */
            continue;
        }

        for (i = 0; i < NUM_CFG_KEYS; i++)
            if (strcmp(key, cfg_keys[i].key) == 0)
                break;
        if (i == NUM_CFG_KEYS) {
            fprintf(stderr, "Warning: %s:%d: unknown key '%s' ignored\n", path, line_no, key);
            continue;
        }
        seen[i] = 1;    /* present (an invalid value is reported below) */

        if (parse_int(val, &value) != 0) {
            fprintf(stderr, "Error: %s:%d: '%s' is not an integer\n", path, line_no, val);
            ok = 0;
            continue;
        }

        if (cfg_keys[i].is_delay) {
            if (value < 1) {
                fprintf(stderr, "Error: %s:%d: %s must be >= 1\n", path, line_no, key);
                ok = 0;
                continue;
            }
            cfg->delay[cfg_keys[i].type] = value;
        } else {
            if (value < 0 || value > MAX_UNITS_PER_TYPE) {
                fprintf(stderr, "Error: %s:%d: %s must be between 0 and %d\n",
                        path, line_no, key, MAX_UNITS_PER_TYPE);
                ok = 0;
                continue;
            }
            cfg->nr_units[cfg_keys[i].type] = value;
        }
    }
    fclose(fp);

    for (i = 0; i < NUM_CFG_KEYS; i++) {
        if (!seen[i]) {
            fprintf(stderr, "Error: %s: missing key '%s'\n", path, cfg_keys[i].key);
            ok = 0;
        }
    }
    return ok ? 0 : -1;
}

/* ---------------------------------------------------------------------- */
/* memin.txt                                                              */
/* ---------------------------------------------------------------------- */

/*
 * Read the memory image: line i holds MEM[i] as 8 hex digits (upper or
 * lower case). Memory is zeroed first, so missing trailing lines are 0.
 * Blank lines at the end of the file are ignored. Lines beyond MEM_SIZE
 * produce a warning and are ignored.
 */
int load_memory(const char *path, uint32_t mem[MEM_SIZE])
{
    FILE *fp;
    char  line[LINE_BUF_LEN];
    int   addr = 0, line_no = 0;
    int   pending_blank = 0;    /* blank lines seen but not yet confirmed */

    memset(mem, 0, MEM_SIZE * sizeof(uint32_t));

    fp = fopen(path, "r");
    if (fp == NULL) {
        fprintf(stderr, "Error: cannot open memory file '%s'\n", path);
        return -1;
    }

    while (fgets(line, sizeof(line), fp) != NULL) {
        char         *s, *end;
        unsigned long v;

        line_no++;
        s = trim(line_no == 1 ? skip_bom(line) : line);

        /* A blank line in the middle of the file still occupies an
         * address (value 0); blank lines at the end are ignored. */
        if (*s == '\0') {
            pending_blank++;
            continue;
        }
        addr += pending_blank;
        pending_blank = 0;

        if (addr >= MEM_SIZE) {
            fprintf(stderr, "Warning: %s: more than %d lines, extra lines ignored\n",
                    path, MEM_SIZE);
            break;
        }

        errno = 0;
        v = strtoul(s, &end, 16);
        if (end == s || *end != '\0' || errno != 0 || v > 0xFFFFFFFFUL) {
            fprintf(stderr, "Error: %s:%d: '%s' is not a 32-bit hex word\n", path, line_no, s);
            fclose(fp);
            return -1;
        }
        mem[addr++] = (uint32_t)v;
    }
    fclose(fp);
    return 0;
}

/* ---------------------------------------------------------------------- */
/* Decoding and conversions                                               */
/* ---------------------------------------------------------------------- */

/* Split a 32-bit word into its fields:
 *   [31:28]=0 | [27:24] opcode | [23:20] dst | [19:16] src0 |
 *   [15:12] src1 | [11:0] imm                                           */
Instruction decode_instruction(uint32_t raw, int pc)
{
    Instruction inst;

    inst.raw    = raw;
    inst.pc     = pc;
    inst.opcode = (Opcode)((raw >> 24) & 0xF);
    inst.dst    = (int)((raw >> 20) & 0xF);
    inst.src0   = (int)((raw >> 16) & 0xF);
    inst.src1   = (int)((raw >> 12) & 0xF);
    inst.imm    = (int)(raw & 0xFFF);
    return inst;
}

/* Reinterpret the bits; memcpy is the portable, well-defined way
 * (a pointer cast would break strict aliasing). 0x40000000 <-> 2.0f */
float u32_to_float(uint32_t bits)
{
    float f;
    memcpy(&f, &bits, sizeof(f));
    return f;
}

uint32_t float_to_u32(float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    return bits;
}

/* ---------------------------------------------------------------------- */
/* Unit names                                                             */
/* ---------------------------------------------------------------------- */

const char *unit_type_name(UnitType type)
{
    static const char *const names[NUM_UNIT_TYPES] = {
        "ADD", "SUB", "MUL", "DIV", "LD", "ST"
    };
    if ((int)type < 0 || type >= NUM_UNIT_TYPES)
        return "???";
    return names[type];
}

void unit_name(const Unit *u, char *buf)
{
    snprintf(buf, UNIT_NAME_LEN, "%s%d", unit_type_name(u->type), u->index);
}

UnitType opcode_to_unit_type(Opcode op)
{
    switch (op) {
    case OP_LD:   return UT_LD;
    case OP_ST:   return UT_ST;
    case OP_ADD:  return UT_ADD;
    case OP_SUB:  return UT_SUB;
    case OP_MULT: return UT_MUL;
    case OP_DIV:  return UT_DIV;
    default:      return NUM_UNIT_TYPES;    /* HALT or invalid: no unit */
    }
}

/* ---------------------------------------------------------------------- */
/* Output files                                                           */
/* ---------------------------------------------------------------------- */

/* Open an output file in text mode, reporting failures. */
static FILE *open_output(const char *path)
{
    FILE *fp = fopen(path, "w");
    if (fp == NULL)
        fprintf(stderr, "Error: cannot open output file '%s'\n", path);
    return fp;
}

/* memout.txt: same format as memin.txt, lower-case hex. Trailing zero
 * words are not written (as in the course example). */
int write_memout(const char *path, const uint32_t mem[MEM_SIZE])
{
    FILE *fp = open_output(path);
    int   last = MEM_SIZE - 1;
    int   i;

    if (fp == NULL)
        return -1;
    while (last >= 0 && mem[last] == 0)
        last--;
    for (i = 0; i <= last; i++)
        fprintf(fp, "%08x\n", (unsigned)mem[i]);
    fclose(fp);
    return 0;
}

/* regout.txt: 16 lines, register F[i] as a decimal number ("%f"). */
int write_regout(const char *path, const float regs[NUM_REGS])
{
    FILE *fp = open_output(path);
    int   i;

    if (fp == NULL)
        return -1;
    for (i = 0; i < NUM_REGS; i++)
        fprintf(fp, "%f\n", (double)regs[i]);
    fclose(fp);
    return 0;
}

/* traceinst.txt: one line per issued instruction, in issue order:
 *   instruction pc unit cycle_issued cycle_read cycle_exec_end cycle_write */
int write_traceinst(const char *path, const Simulator *sim)
{
    FILE *fp = open_output(path);
    char  name[UNIT_NAME_LEN];
    int   i;

    if (fp == NULL)
        return -1;
    for (i = 0; i < sim->log_count; i++) {
        const InstLog *e = &sim->log[i];

        unit_name(&sim->cur.units[e->unit_id], name);
        fprintf(fp, "%08x %d %s %d %d %d %d\n",
                (unsigned)e->inst.raw, e->inst.pc, name,
                e->cycle_issue, e->cycle_read, e->cycle_exec_end, e->cycle_write);
    }
    fclose(fp);
    return 0;
}

/* Helpers for traceunit fields: a register ("F5" or "-") and a producing
 * unit ("LD0" or "-"). */
static void reg_field(int reg, char *buf)
{
    if (reg == NONE)
        strcpy(buf, "-");
    else
        snprintf(buf, UNIT_NAME_LEN, "F%d", reg);
}

static void q_field(const Simulator *sim, int unit_id, char *buf)
{
    if (unit_id == NONE)
        strcpy(buf, "-");
    else
        unit_name(&sim->cur.units[unit_id], buf);
}

/*
 * traceunit.txt: called by the engine at the START of every cycle (state
 * in sim->cur). Prints "cycle unit Fi Fj Fk Qj Qk Rj Rk" if the traced
 * unit exists and is busy; otherwise prints nothing.
 * Unused registers / producers are printed as "-"; Rj/Rk print the
 * internal value (an unused source is "Yes" until Read Operands).
 */
void write_traceunit_line(FILE *fp, const Simulator *sim, int cycle)
{
    const Unit *u;
    char name[UNIT_NAME_LEN], fi[UNIT_NAME_LEN], fj[UNIT_NAME_LEN], fk[UNIT_NAME_LEN];
    char qj[UNIT_NAME_LEN], qk[UNIT_NAME_LEN];

    if (fp == NULL || sim->trace_unit_id == NONE)
        return;
    u = &sim->cur.units[sim->trace_unit_id];
    if (!u->busy)
        return;

    unit_name(u, name);
    reg_field(u->Fi, fi);
    reg_field(u->Fj, fj);
    reg_field(u->Fk, fk);
    q_field(sim, u->Qj, qj);
    q_field(sim, u->Qk, qk);

    fprintf(fp, "%d %s %s %s %s %s %s %s %s\n",
            cycle, name, fi, fj, fk, qj, qk,
            u->Rj ? "Yes" : "No", u->Rk ? "Yes" : "No");
}
