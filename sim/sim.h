/*
 * sim.h
 * Constants, data structures and function declarations of the
 * scoreboard simulator. All the .c files include this file.
 */

#ifndef SIM_H
#define SIM_H

/* Visual Studio blocks fopen and sscanf without this line.
   It must come before the #include lines. */
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>

/* ---------------- Constants ---------------- */

#define NUM_REGISTERS       16      /* F0 - F15 */
#define MEMORY_SIZE         4096    /* number of 32 bit words */
#define QUEUE_SIZE          16      /* size of the instruction queue */
#define MAX_UNITS_PER_TYPE  64      /* the most units we allow of one type */
#define MAX_NAME_LENGTH     16      /* enough for names like "MUL12" */

/* Used when there is no register or no unit */
#define NONE                (-1)

/* The opcodes, with the numbers from the project instructions */
#define OP_LD               0
#define OP_ST               1
#define OP_ADD              2
#define OP_SUB              3
#define OP_MULT             4
#define OP_DIV              5
#define OP_HALT             6

/* Every opcode except HALT has its own type of unit (LD units, ST units,
   ADD units...), so we use the opcode as the unit type too. */
#define NUM_UNIT_TYPES      6
#define MAX_UNITS           (NUM_UNIT_TYPES * MAX_UNITS_PER_TYPE)

/* ---------------- Data structures ---------------- */

/* The values from cfg.txt.
   Example: num_units[OP_ADD] is add_nr_units, delay[OP_ADD] is add_delay. */
typedef struct {
    int  num_units[NUM_UNIT_TYPES];
    int  delay[NUM_UNIT_TYPES];
    char trace_unit[MAX_NAME_LENGTH];   /* for example "ADD0" */
} Config;

/* One instruction, after we split it into its fields */
typedef struct {
    uint32_t code;      /* the original 32 bits from the memory */
    int      pc;
    int      opcode;
    int      dst;
    int      src0;
    int      src1;
    int      imm;       /* the memory address in LD and ST */
} Instruction;

/* One functional unit = one row in the scoreboard table */
typedef struct {
    char  name[MAX_NAME_LENGTH];    /* for example "ADD0" */
    int   type;                     /* OP_LD, OP_ST, OP_ADD ... */

    /* The fields we learned in class */
    bool  busy;
    int   Fi;           /* destination register, or NONE */
    int   Fj;           /* first source register, or NONE */
    int   Fk;           /* second source register, or NONE */
    int   Qj;           /* the unit that will write Fj, or NONE */
    int   Qk;           /* the unit that will write Fk, or NONE */
    bool  Rj;           /* true = Fj is ready and was not read yet */
    bool  Rk;           /* true = Fk is ready and was not read yet */

    /* More fields that we need for the simulation */
    int   inst_index;       /* index of the instruction in the trace array.
                               a smaller index means it was issued earlier */
    int   address;          /* memory address (only for LD and ST) */
    bool  operands_read;    /* true after the Read Operands stage */
    int   exec_end;         /* the last cycle of the execution */
    float result;           /* the value to write in Write Result */
} Unit;

/* Everything that can change from one clock cycle to the next one */
typedef struct {
    Unit        units[MAX_UNITS];

    float       registers[NUM_REGISTERS];
    int         reg_status[NUM_REGISTERS];  /* the unit that is going to write
                                               this register, or NONE */
    uint32_t    memory[MEMORY_SIZE];

    Instruction queue[QUEUE_SIZE];          /* queue[0] is the oldest */
    int         queue_count;                /* how many are in the queue */

    int         pc;             /* the next instruction to fetch */
    bool        fetch_done;     /* true after we fetched HALT */
    bool        issue_done;     /* true after HALT got to the queue head */
} State;

/* One line of traceinst.txt */
typedef struct {
    Instruction inst;
    int unit;               /* index in the units array */
    int cycle_issue;
    int cycle_read;
    int cycle_exec_end;
    int cycle_write;
} InstTrace;

/* The whole simulator.
   In every cycle we look only at "now" and write the changes only to "next".
   At the end of the cycle we copy next into now. This way a change that was
   made in cycle t is seen by the other units only in cycle t+1, like in
   real hardware. */
typedef struct {
    Config    config;
    int       num_units;            /* how many units we have in total */
    int       cycle;

    State     now;
    State     next;

    /* There are no jumps, so every instruction runs at most once and
       MEMORY_SIZE lines are always enough */
    InstTrace trace[MEMORY_SIZE];
    int       trace_count;
} Simulator;

/* ---------------- input.c ---------------- */

/* Both functions return true if the file was read successfully */
bool read_config(const char *file_name, Config *config);
bool read_memory(const char *file_name, uint32_t memory[]);

/* ---------------- instruction.c ---------------- */

Instruction decode_instruction(uint32_t code, int pc);
float       calculate(int opcode, float a, float b);
float       bits_to_float(uint32_t bits);
uint32_t    float_to_bits(float number);

/* ---------------- scoreboard.c ---------------- */

void init_simulator(Simulator *sim);
void run_simulator(Simulator *sim, FILE *traceunit_file);

/* ---------------- output.c ---------------- */

/* These functions return true if the file was written successfully */
bool write_memout(const char *file_name, const uint32_t memory[]);
bool write_regout(const char *file_name, const float registers[]);
bool write_traceinst(const char *file_name, const Simulator *sim);

/* Writes one line to traceunit.txt, if the traced unit is busy */
void write_traceunit_line(FILE *file, const Simulator *sim);

#endif
