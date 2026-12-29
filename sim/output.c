/*
 * output.c
 * Writes the four output files.
 */

#include "sim.h"
#include <string.h>

/* Opens a text file for writing. Returns NULL if it can't be opened. */
static FILE *open_output_file(const char *file_name)
{
    FILE *file = fopen(file_name, "w");

    if (file == NULL) {
        printf("Error: cannot open %s\n", file_name);
    }
    return file;
}

/* memout.txt: the memory at the end of the run, one hex word in a line.
   We don't write the zeros at the end of the memory. */
bool write_memout(const char *file_name, const uint32_t memory[])
{
    int num_lines = MEMORY_SIZE;
    FILE *file = open_output_file(file_name);

    if (file == NULL) {
        return false;
    }

    /* Find the last word that is not zero */
    while (num_lines > 0 && memory[num_lines - 1] == 0) {
        num_lines--;
    }

    for (int i = 0; i < num_lines; i++) {
        fprintf(file, "%08x\n", (unsigned int)memory[i]);
    }
    fclose(file);
    return true;
}

/* regout.txt: the 16 registers at the end of the run */
bool write_regout(const char *file_name, const float registers[])
{
    FILE *file = open_output_file(file_name);

    if (file == NULL) {
        return false;
    }

    for (int i = 0; i < NUM_REGISTERS; i++) {
        fprintf(file, "%f\n", registers[i]);
    }
    fclose(file);
    return true;
}

/* traceinst.txt: one line for every instruction, in the order of the issue */
bool write_traceinst(const char *file_name, const Simulator *sim)
{
    FILE *file = open_output_file(file_name);

    if (file == NULL) {
        return false;
    }

    for (int i = 0; i < sim->trace_count; i++) {
        const InstTrace *trace = &sim->trace[i];

        fprintf(file, "%08x %d %s %d %d %d %d\n",
                (unsigned int)trace->inst.code,
                trace->inst.pc,
                sim->now.units[trace->unit].name,
                trace->cycle_issue,
                trace->cycle_read,
                trace->cycle_exec_end,
                trace->cycle_write);
    }
    fclose(file);
    return true;
}

/* ---------------- traceunit.txt ---------------- */

/* Writes a register name like "F5", or "-" if there is no register */
static void write_register_name(FILE *file, int reg)
{
    if (reg == NONE) {
        fprintf(file, " -");
    }
    else {
        fprintf(file, " F%d", reg);
    }
}

/* Writes a unit name like "ADD0", or "-" if there is no unit */
static void write_unit_name(FILE *file, const Simulator *sim, int unit)
{
    if (unit == NONE) {
        fprintf(file, " -");
    }
    else {
        fprintf(file, " %s", sim->now.units[unit].name);
    }
}

static void write_yes_no(FILE *file, bool value)
{
    if (value) {
        fprintf(file, " Yes");
    }
    else {
        fprintf(file, " No");
    }
}

/* Writes the line: cycle unit Fi Fj Fk Qj Qk Rj Rk
   Only if the unit from the config file is busy in this cycle. */
void write_traceunit_line(FILE *file, const Simulator *sim)
{
    for (int i = 0; i < sim->num_units; i++) {
        const Unit *unit = &sim->now.units[i];

        if (unit->busy && strcmp(unit->name, sim->config.trace_unit) == 0) {
            fprintf(file, "%d %s", sim->cycle, unit->name);
            write_register_name(file, unit->Fi);
            write_register_name(file, unit->Fj);
            write_register_name(file, unit->Fk);
            write_unit_name(file, sim, unit->Qj);
            write_unit_name(file, sim, unit->Qk);
            write_yes_no(file, unit->Rj);
            write_yes_no(file, unit->Rk);
            fprintf(file, "\n");
        }
    }
}
