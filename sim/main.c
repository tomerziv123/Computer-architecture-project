/*
 * main.c
 * The main function of the scoreboard simulator.
 *
 * How to run:
 * sim.exe cfg.txt memin.txt memout.txt regout.txt traceinst.txt traceunit.txt
 */

#include "sim.h"

int main(int argc, char *argv[])
{
    /* static, because this struct is too big for the stack */
    static Simulator sim;
    FILE *traceunit_file;

    /* The program name and 6 file names */
    if (argc != 7) {
        printf("Usage: sim.exe cfg.txt memin.txt memout.txt regout.txt "
               "traceinst.txt traceunit.txt\n");
        return 1;
    }

    /* Read the input files */
    if (!read_config(argv[1], &sim.config)) {
        return 1;
    }
    if (!read_memory(argv[2], sim.now.memory)) {
        return 1;
    }

    /* Run the program. traceunit.txt is written during the run. */
    traceunit_file = fopen(argv[6], "w");
    if (traceunit_file == NULL) {
        printf("Error: cannot open %s\n", argv[6]);
        return 1;
    }
    init_simulator(&sim);
    run_simulator(&sim, traceunit_file);
    fclose(traceunit_file);

    /* Write the other output files */
    if (!write_memout(argv[3], sim.now.memory)) {
        return 1;
    }
    if (!write_regout(argv[4], sim.now.registers)) {
        return 1;
    }
    if (!write_traceinst(argv[5], &sim)) {
        return 1;
    }

    return 0;
}
