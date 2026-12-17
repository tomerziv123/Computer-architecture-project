/*
 * main.c - Entry point of the Scoreboard simulator               [Partner B]
 *
 * Usage:
 *   sim.exe cfg.txt memin.txt memout.txt regout.txt traceinst.txt traceunit.txt
 *
 * Flow:
 *   1. read the configuration and the initial memory image
 *   2. initialize the simulator (engine, scoreboard.c)
 *   3. run it; the engine writes traceunit.txt line by line while running
 *   4. write the final memory, registers and per-instruction trace
 */

#include "sim.h"   /* must be first: defines _CRT_SECURE_NO_WARNINGS */

#include <stdlib.h>

/* Positions of the file names in argv[] */
enum {
    ARG_CFG = 1,
    ARG_MEMIN,
    ARG_MEMOUT,
    ARG_REGOUT,
    ARG_TRACEINST,
    ARG_TRACEUNIT,
    NUM_ARGS            /* = 7, including the program name */
};

int main(int argc, char *argv[])
{
    Config     cfg;
    uint32_t  *mem;
    Simulator *sim;             /* ~286KB: must not live on the stack */
    FILE      *traceunit_fp;
    int        status = 0;

    if (argc != NUM_ARGS) {
        fprintf(stderr,
                "Usage: %s cfg.txt memin.txt memout.txt regout.txt "
                "traceinst.txt traceunit.txt\n",
                argc > 0 ? argv[0] : "sim.exe");
        return 1;
    }

    if (load_config(argv[ARG_CFG], &cfg) != 0)
        return 1;

    mem = (uint32_t *)malloc(MEM_SIZE * sizeof(uint32_t));
    sim = (Simulator *)malloc(sizeof(Simulator));
    if (mem == NULL || sim == NULL) {
        fprintf(stderr, "Error: out of memory\n");
        free(mem);
        free(sim);
        return 1;
    }

    if (load_memory(argv[ARG_MEMIN], mem) != 0 ||
        sim_init(sim, &cfg, mem) != 0) {
        free(mem);
        free(sim);
        return 1;
    }
    free(mem);                  /* sim_init copied it into sim->cur.mem */

    traceunit_fp = fopen(argv[ARG_TRACEUNIT], "w");
    if (traceunit_fp == NULL) {
        fprintf(stderr, "Error: cannot open output file '%s'\n", argv[ARG_TRACEUNIT]);
        free(sim);
        return 1;
    }

    sim_run(sim, traceunit_fp);
    fclose(traceunit_fp);

    if (write_memout(argv[ARG_MEMOUT], sim->cur.mem) != 0 ||
        write_regout(argv[ARG_REGOUT], sim->cur.regs) != 0 ||
        write_traceinst(argv[ARG_TRACEINST], sim) != 0)
        status = 1;

    free(sim);
    return status;
}
