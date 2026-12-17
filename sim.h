/*
 * sim.h - Shared definitions for the Scoreboard simulator project
 * Computer Architecture, Semester A 5787 (2026-27)
 *
 * This header is the "contract" between the two parts of the project:
 *   [A] scoreboard.c  - the pipeline engine (fetch / issue / read operands /
 *                       execute / write result)
 *   [B] io.c, main.c  - file parsing, instruction decoding, float<->hex
 *                       conversions, and writing all output files
 *
 * Change this file only after both partners agree.
 *
 * =========================================================================
 * CYCLE SEMANTICS (verified against the course example files)
 * =========================================================================
 * The simulator keeps two copies of the processor state: `cur` and `next`.
 *   - At the start of cycle t: next = cur.
 *   - Every stage makes its DECISIONS by reading `cur` only, and writes its
 *     CHANGES into `next` only.
 *   - At the end of cycle t: cur = next.
 * So anything that happens in cycle t is visible to the rest of the
 * processor only from cycle t+1. Examples from example_081126:
 *   - LD0 writes F3 in cycle 9  -> ADD0 reads operands in cycle 10.
 *   - ADD0 is issued in cycle 2 -> traceunit shows ADD0 busy from cycle 3.
 *   - A unit freed by Write Result in cycle t can be re-issued in cycle t+1.
 *
 * Stage order inside sim_step() (matters only for writes into `next`):
 *   1. fetch         - cur.iq not full and not stopped -> push 1 instr to next.iq
 *   2. issue         - head of cur.iq; needs a free unit of the right type
 *                      (structural) and no pending writer of DST (WAW)
 *   3. read operands - Rj && Rk in cur (RAW) and no memory hazard
 *   4. execute       - nothing to do per cycle: exec_end is computed at RO
 *   5. write result  - cycle > exec_end and no WAR hazard. Runs LAST so its
 *                      broadcast (clear Qj/Qk, set Rj/Rk) also reaches a unit
 *                      that was issued in this same cycle.
 *
 * Timing per instruction (from the project spec):
 *   read_operands cycle = first execution cycle
 *   exec_end            = read_operands + delay - 1
 *   write_result        = exec_end + 1 (at the earliest; may wait for WAR)
 *
 * Fetch: cycle 0 fetches pc=0. Issue starts from cycle 1.
 * HALT:  after HALT is fetched, fetching stops. When HALT reaches the head
 *        of the queue, issuing stops. The simulation ends when HALT was
 *        reached and no unit is busy. HALT is not written to traceinst.
 *
 * Rj / Rk (as in the lecture and in the example traceunit):
 *   Yes = operand ready and not yet read; No = waiting for producer, OR
 *   already read (after the Read Operands cycle both become No).
 *   A source that the opcode does not use: F = -1, Q = -1, R = Yes
 *   internally (so it never blocks). How it is PRINTED is decided in io.c.
 *
 * Field mapping: DST -> Fi, SRC0 -> Fj, SRC1 -> Fk.
 *   LD : Fi=DST, Fj=-1,  Fk=-1
 *   ST : Fi=-1,  Fj=-1,  Fk=SRC1   (MEM[IMM] = F[SRC1])
 *
 * Memory hazards (PROPOSED - not covered by the example, document it!):
 *   A LD may not do Read Operands while an earlier-issued ST to the same
 *   address is still busy. A ST may not do Read Operands while an
 *   earlier-issued LD or ST to the same address is still busy.
 *   LD reads memory in its Read Operands cycle; ST writes memory in its
 *   Write Result cycle.
 * =========================================================================
 */

#ifndef SIM_H
#define SIM_H

#define _CRT_SECURE_NO_WARNINGS /* allow fopen/sscanf in Visual Studio */

#include <stdio.h>
#include <stdint.h>

/* ---------------------------------------------------------------------- */
/* Constants                                                              */
/* ---------------------------------------------------------------------- */

#define NUM_REGS            16      /* F0..F15                            */
#define MEM_SIZE            4096    /* words of 32 bits                   */
#define IQ_SIZE             16      /* instruction queue capacity         */
#define MAX_UNITS_PER_TYPE  64      /* upper bound on *_nr_units in cfg   */
#define MAX_INSTRUCTIONS    MEM_SIZE/* no branches -> each pc issues once */
#define UNIT_NAME_LEN       16      /* e.g. "ADD0", "MUL12"               */

#define NONE                (-1)    /* "no register" / "no unit"          */

/* Opcodes - values as encoded in bits 27..24 */
typedef enum {
    OP_LD   = 0,
    OP_ST   = 1,
    OP_ADD  = 2,
    OP_SUB  = 3,
    OP_MULT = 4,
    OP_DIV  = 5,
    OP_HALT = 6
} Opcode;

/* Functional unit types. Order defines the order units are stored in
 * the flat units[] array, and indexes cfg arrays. */
typedef enum {
    UT_ADD = 0,
    UT_SUB,
    UT_MUL,
    UT_DIV,
    UT_LD,
    UT_ST,
    NUM_UNIT_TYPES
} UnitType;

/* Where an instruction currently is inside its functional unit */
typedef enum {
    STAGE_IDLE = 0,     /* unit not busy                                  */
    STAGE_WAIT_OPERANDS,/* issued, waiting for RAW / memory hazards       */
    STAGE_EXECUTING,    /* operands read; done after exec_end             */
    /* after exec_end the unit waits in STAGE_EXECUTING until it may
     * write (no WAR hazard). Write Result frees the unit.                */
} Stage;

/* ---------------------------------------------------------------------- */
/* Configuration (cfg.txt)                                     [B fills]  */
/* ---------------------------------------------------------------------- */

typedef struct {
    int  nr_units[NUM_UNIT_TYPES];      /* indexed by UnitType            */
    int  delay[NUM_UNIT_TYPES];         /* indexed by UnitType            */
    char trace_unit[UNIT_NAME_LEN];     /* e.g. "ADD0"                    */
} Config;

/* ---------------------------------------------------------------------- */
/* Decoded instruction                                                    */
/* ---------------------------------------------------------------------- */

typedef struct {
    uint32_t raw;       /* 32-bit encoding, printed as %08x in traceinst  */
    int      pc;        /* word address it was fetched from               */
    Opcode   opcode;    /* bits 27..24                                    */
    int      dst;       /* bits 23..20                                    */
    int      src0;      /* bits 19..16                                    */
    int      src1;      /* bits 15..12                                    */
    int      imm;       /* bits 11..0 (memory address for LD/ST)          */
} Instruction;

/* ---------------------------------------------------------------------- */
/* Instruction queue - circular buffer                                    */
/* ---------------------------------------------------------------------- */

typedef struct {
    Instruction entries[IQ_SIZE];
    int head;           /* index of oldest instruction                    */
    int count;          /* number of valid entries                        */
} InstQueue;

/* ---------------------------------------------------------------------- */
/* Per-instruction log, one entry per issued instruction (traceinst)      */
/* ---------------------------------------------------------------------- */

typedef struct {
    Instruction inst;
    int unit_id;            /* global unit id (index into units[])        */
    int cycle_issue;
    int cycle_read;         /* read operands = first execution cycle      */
    int cycle_exec_end;     /* last execution cycle                       */
    int cycle_write;        /* write result cycle (also for ST)           */
} InstLog;

/* ---------------------------------------------------------------------- */
/* Functional unit status - one row of the scoreboard                     */
/* ---------------------------------------------------------------------- */

typedef struct {
    /* static identity - set once in sim_init()                          */
    UnitType type;
    int      index;         /* number within its type: ADD0, ADD1, ...    */

    /* scoreboard fields (as in the lecture)                              */
    int      busy;          /* 0 / 1                                      */
    Opcode   op;
    int      Fi;            /* destination register or NONE               */
    int      Fj, Fk;        /* source registers or NONE                   */
    int      Qj, Qk;        /* global id of producing unit, or NONE       */
    int      Rj, Rk;        /* 1 = Yes, 0 = No                            */

    /* simulator bookkeeping                                              */
    Stage    stage;
    int      log_id;        /* index into Simulator.log (= issue order)   */
    int      addr;          /* memory address (LD/ST), = imm              */
    int      exec_end;      /* cycle in which execution ends              */
    float    vj, vk;        /* operand values captured at Read Operands   */
    float    result;        /* value to write in Write Result             */
} Unit;

/* ---------------------------------------------------------------------- */
/* Processor state - everything that is double-buffered (cur / next)      */
/* ---------------------------------------------------------------------- */

typedef struct {
    Unit      units[NUM_UNIT_TYPES * MAX_UNITS_PER_TYPE];
    int       reg_result[NUM_REGS]; /* register result status: unit id
                                       that will write Fi, or NONE        */
    float     regs[NUM_REGS];       /* F0..F15                            */
    uint32_t  mem[MEM_SIZE];        /* main memory (instructions + data)  */
    InstQueue iq;
    int       fetch_pc;             /* next pc to fetch                   */
    int       fetch_stopped;        /* HALT fetched or pc out of memory   */
    int       halt_reached;         /* HALT at queue head -> stop issue   */
} ProcState;

/* ---------------------------------------------------------------------- */
/* The whole simulator                                                    */
/* ---------------------------------------------------------------------- */

typedef struct {
    Config    cfg;
    int       num_units;            /* total units actually configured    */
    int       trace_unit_id;        /* global id of cfg.trace_unit        */
    ProcState cur, next;
    InstLog   log[MAX_INSTRUCTIONS];/* in issue order                     */
    int       log_count;
    int       cycle;                /* current clock cycle, starts at 0   */
} Simulator;

/* ====================================================================== */
/* [B] io.c - files, decoding and conversions                             */
/* ====================================================================== */

/* Parse cfg.txt ("key = value" lines). Returns 0 on success.            */
int  load_config(const char *path, Config *cfg);

/* Read memin.txt into mem[]; missing lines are zero. Returns 0 on success.*/
int  load_memory(const char *path, uint32_t mem[MEM_SIZE]);

/* Split a 32-bit word into its fields.                                   */
Instruction decode_instruction(uint32_t raw, int pc);

/* Reinterpret bits as IEEE-754 single precision and back (memcpy).      */
float    u32_to_float(uint32_t bits);
uint32_t float_to_u32(float value);

/* Unit name strings: "ADD", "SUB", "MUL", "DIV", "LD", "ST".             */
const char *unit_type_name(UnitType type);

/* Writes e.g. "MUL1" into buf. buf must hold UNIT_NAME_LEN chars.       */
void unit_name(const Unit *u, char *buf);

/* Opcode -> unit type (HALT has no unit; returns NUM_UNIT_TYPES).       */
UnitType opcode_to_unit_type(Opcode op);

/* Output files, written at the end of the run (%08x, %f, ...).          */
int  write_memout(const char *path, const uint32_t mem[MEM_SIZE]);
int  write_regout(const char *path, const float regs[NUM_REGS]);
int  write_traceinst(const char *path, const Simulator *sim);

/* One traceunit line for the given cycle ("cycle unit Fi Fj Fk Qj Qk Rj Rk").
 * Called by the engine once EVERY cycle, before any stage runs, so it
 * prints the state at the START of the cycle (sim->cur). The function
 * itself prints nothing if the traced unit is not busy (or not found).  */
void write_traceunit_line(FILE *fp, const Simulator *sim, int cycle);

/* ====================================================================== */
/* [A] scoreboard.c - the engine                                          */
/* ====================================================================== */

/* Build the units[] array from cfg, set regs[i] = (float)i, copy memory,
 * find the trace unit id. Returns 0 on success.                          */
int  sim_init(Simulator *sim, const Config *cfg, const uint32_t mem[MEM_SIZE]);

/* Simulate one clock cycle (sim->cycle). Returns 1 while the program is
 * still running, 0 when finished.                                        */
int  sim_step(Simulator *sim, FILE *traceunit_fp);

/* Run until finished.                                                    */
void sim_run(Simulator *sim, FILE *traceunit_fp);

#endif /* SIM_H */
