/*
 * scoreboard.c - The Scoreboard pipeline engine                 [Partner A]
 *
 * Implements sim_init(), sim_step() and sim_run() declared in sim.h.
 *
 * Every clock cycle:
 *   1. print the traced unit's state at the START of the cycle (traceunit)
 *   2. next = cur
 *   3. run the stages. Each stage DECIDES by reading `cur` and WRITES its
 *      changes into `next`, so the order of the stages does not change
 *      the decisions - a change made in cycle t is seen only in cycle t+1.
 *   4. cur = next, cycle++
 *
 * Stage order (only matters for the writes into `next`):
 *   fetch -> issue -> read operands -> write result
 * Write result runs last so that its broadcast (clearing Qj/Qk and setting
 * Rj/Rk) also reaches a unit issued in this same cycle.
 * There is no separate "execute" stage: when operands are read we compute
 * the result and the last execution cycle (exec_end) right away, and the
 * unit simply waits until cycle > exec_end before writing its result.
 */

#include "sim.h"
#include <string.h>

/* Safety net against an endless loop caused by a bug. */
#define MAX_CYCLES 100000000

/* ---------------------------------------------------------------------- */
/* Small helpers                                                          */
/* ---------------------------------------------------------------------- */

/* Return a unit to the "not busy" state, keeping its identity. */
static void reset_unit(Unit *u)
{
    UnitType type = u->type;
    int index = u->index;

    memset(u, 0, sizeof(*u));
    u->type     = type;
    u->index    = index;
    u->busy     = 0;
    u->stage    = STAGE_IDLE;
    u->Fi = u->Fj = u->Fk = NONE;
    u->Qj = u->Qk = NONE;
    u->Rj = u->Rk = 0;
    u->log_id   = NONE;
    u->addr     = NONE;
    u->exec_end = NONE;
}

/* Is any unit still busy? */
static int any_unit_busy(const Simulator *sim, const ProcState *s)
{
    for (int i = 0; i < sim->num_units; i++)
        if (s->units[i].busy)
            return 1;
    return 0;
}

/* Lowest-index free unit of the given type in `s`, or NONE. Units of one
 * type are stored consecutively in units[], ordered by index. */
static int find_free_unit(const Simulator *sim, const ProcState *s, UnitType type)
{
    for (int i = 0; i < sim->num_units; i++)
        if (s->units[i].type == type && !s->units[i].busy)
            return i;
    return NONE;
}

/* ---------------------------------------------------------------------- */
/* Initialization                                                         */
/* ---------------------------------------------------------------------- */

int sim_init(Simulator *sim, const Config *cfg, const uint32_t mem[MEM_SIZE])
{
    ProcState *s = &sim->cur;
    char name[UNIT_NAME_LEN];

    memset(sim, 0, sizeof(*sim));
    sim->cfg = *cfg;

    /* Build the flat units[] array: ADD0..ADDn, SUB0.., MUL.., DIV.., LD.., ST.. */
    sim->num_units = 0;
    for (int t = 0; t < NUM_UNIT_TYPES; t++) {
        if (cfg->nr_units[t] < 0 || cfg->nr_units[t] > MAX_UNITS_PER_TYPE) {
            fprintf(stderr, "Error: bad number of %s units (%d)\n",
                    unit_type_name((UnitType)t), cfg->nr_units[t]);
            return 1;
        }
        for (int i = 0; i < cfg->nr_units[t]; i++) {
            Unit *u = &s->units[sim->num_units++];
            u->type  = (UnitType)t;
            u->index = i;
            reset_unit(u);
        }
    }

    /* Registers: F[i] = i, nobody is going to write them yet. */
    for (int r = 0; r < NUM_REGS; r++) {
        s->regs[r] = (float)r;
        s->reg_result[r] = NONE;
    }

    memcpy(s->mem, mem, sizeof(s->mem));

    s->iq.head = 0;
    s->iq.count = 0;
    s->fetch_pc = 0;
    s->fetch_stopped = 0;
    s->halt_reached = 0;

    /* Find the unit named in cfg (e.g. "ADD0") for traceunit. */
    sim->trace_unit_id = NONE;
    for (int i = 0; i < sim->num_units; i++) {
        unit_name(&s->units[i], name);
        if (strcmp(name, cfg->trace_unit) == 0) {
            sim->trace_unit_id = i;
            break;
        }
    }

    sim->log_count = 0;
    sim->cycle = 0;
    sim->next = sim->cur;
    return 0;
}

/* ---------------------------------------------------------------------- */
/* Stage 1: Fetch - up to one instruction per cycle into the queue        */
/* ---------------------------------------------------------------------- */

static void stage_fetch(Simulator *sim)
{
    const ProcState *cur = &sim->cur;
    ProcState *nxt = &sim->next;

    if (cur->fetch_stopped || cur->iq.count >= IQ_SIZE)
        return;

    int pc = cur->fetch_pc;
    Instruction inst = decode_instruction(cur->mem[pc], pc);

    /* push at the tail of the queue in `next` */
    int tail = (nxt->iq.head + nxt->iq.count) % IQ_SIZE;
    nxt->iq.entries[tail] = inst;
    nxt->iq.count++;

    nxt->fetch_pc = pc + 1;
    if (inst.opcode == OP_HALT || nxt->fetch_pc >= MEM_SIZE)
        nxt->fetch_stopped = 1;
}

/* ---------------------------------------------------------------------- */
/* Stage 2: Issue - in order, at most one instruction per cycle           */
/*   stalls on: structural hazard (no free unit) or WAW hazard            */
/* ---------------------------------------------------------------------- */

static void stage_issue(Simulator *sim)
{
    const ProcState *cur = &sim->cur;
    ProcState *nxt = &sim->next;

    if (cur->halt_reached || cur->iq.count == 0)
        return;

    Instruction inst = cur->iq.entries[cur->iq.head];

    /* HALT: stop issuing. HALT is not logged and uses no unit. */
    if (inst.opcode == OP_HALT) {
        nxt->halt_reached = 1;
        return;
    }

    UnitType type = opcode_to_unit_type(inst.opcode);
    if (type == NUM_UNIT_TYPES) {
        fprintf(stderr, "Warning: unknown opcode %d at pc %d - treated as HALT\n",
                inst.opcode, inst.pc);
        nxt->halt_reached = 1;
        return;
    }

    /* cfg has 0 units of this type: the instruction can never issue.
     * Report it and stop issuing instead of looping forever. */
    if (sim->cfg.nr_units[type] == 0) {
        fprintf(stderr, "Error: pc %d needs a %s unit but cfg has none - "
                "stopping issue\n", inst.pc, unit_type_name(type));
        nxt->halt_reached = 1;
        return;
    }

    /* Register fields by opcode: DST->Fi, SRC0->Fj, SRC1->Fk */
    int Fi = NONE, Fj = NONE, Fk = NONE;
    switch (inst.opcode) {
    case OP_LD:  Fi = inst.dst;                                  break;
    case OP_ST:                              Fk = inst.src1;     break;
    default:     Fi = inst.dst; Fj = inst.src0; Fk = inst.src1;  break;
    }

    /* Structural hazard */
    int id = find_free_unit(sim, cur, type);
    if (id == NONE)
        return;

    /* WAW hazard: an earlier instruction will still write Fi */
    if (Fi != NONE && cur->reg_result[Fi] != NONE)
        return;

    /* --- issue into `next` --- */
    Unit *u = &nxt->units[id];
    u->busy   = 1;
    u->op     = inst.opcode;
    u->stage  = STAGE_WAIT_OPERANDS;
    u->Fi = Fi;
    u->Fj = Fj;
    u->Fk = Fk;
    /* Q = who will produce the source (read from cur, BEFORE we mark Fi,
     * so e.g. ADD F1,F1,F2 waits on the previous writer of F1, not itself) */
    u->Qj = (Fj != NONE) ? cur->reg_result[Fj] : NONE;
    u->Qk = (Fk != NONE) ? cur->reg_result[Fk] : NONE;
    u->Rj = (u->Qj == NONE);   /* unused source counts as ready */
    u->Rk = (u->Qk == NONE);
    u->addr   = inst.imm;
    u->log_id = sim->log_count;

    if (Fi != NONE)
        nxt->reg_result[Fi] = id;

    /* traceinst log entry */
    InstLog *log = &sim->log[sim->log_count++];
    log->inst           = inst;
    log->unit_id        = id;
    log->cycle_issue    = sim->cycle;
    log->cycle_read     = NONE;
    log->cycle_exec_end = NONE;
    log->cycle_write    = NONE;

    /* pop the queue head in `next` */
    nxt->iq.head = (nxt->iq.head + 1) % IQ_SIZE;
    nxt->iq.count--;
}

/* ---------------------------------------------------------------------- */
/* Stage 3: Read operands - wait for RAW (and memory) hazards to clear    */
/* ---------------------------------------------------------------------- */

/* Memory ordering between LD/ST to the same address (our policy):
 *   LD waits for every earlier-issued ST  to that address to finish.
 *   ST waits for every earlier-issued LD or ST to that address to finish.
 * "Finish" = the unit is no longer busy, i.e. after its Write Result.
 * Two LDs to the same address may run in parallel. */
static int memory_hazard(const Simulator *sim, const ProcState *s, int id)
{
    const Unit *u = &s->units[id];

    if (u->op != OP_LD && u->op != OP_ST)
        return 0;

    for (int i = 0; i < sim->num_units; i++) {
        const Unit *v = &s->units[i];
        if (i == id || !v->busy || v->addr != u->addr)
            continue;
        if (v->op != OP_LD && v->op != OP_ST)
            continue;
        if (v->log_id >= u->log_id)          /* only earlier instructions */
            continue;
        if (u->op == OP_LD && v->op == OP_ST)
            return 1;                        /* RAW through memory */
        if (u->op == OP_ST)
            return 1;                        /* WAR / WAW through memory */
    }
    return 0;
}

static void stage_read_operands(Simulator *sim)
{
    const ProcState *cur = &sim->cur;
    ProcState *nxt = &sim->next;

    for (int id = 0; id < sim->num_units; id++) {
        const Unit *c = &cur->units[id];

        if (!c->busy || c->stage != STAGE_WAIT_OPERANDS)
            continue;
        if (!c->Rj || !c->Rk)                /* RAW hazard */
            continue;
        if (memory_hazard(sim, cur, id))
            continue;

        Unit *u = &nxt->units[id];
        u->vj = (c->Fj != NONE) ? cur->regs[c->Fj] : 0.0f;
        u->vk = (c->Fk != NONE) ? cur->regs[c->Fk] : 0.0f;

        /* operands consumed -> Rj = Rk = No (as in the lecture) */
        u->Rj = 0;
        u->Rk = 0;

        /* The operation itself. Floats follow IEEE (x/0 -> inf). */
        switch (c->op) {
        case OP_ADD:  u->result = u->vj + u->vk;                    break;
        case OP_SUB:  u->result = u->vj - u->vk;                    break;
        case OP_MULT: u->result = u->vj * u->vk;                    break;
        case OP_DIV:  u->result = u->vj / u->vk;                    break;
        case OP_LD:   u->result = u32_to_float(cur->mem[c->addr]);  break;
        case OP_ST:   u->result = u->vk;   /* value to store */      break;
        default:      u->result = 0.0f;                             break;
        }

        /* Read-operands cycle is the first execution cycle. */
        int delay = sim->cfg.delay[c->type];
        if (delay < 1)
            delay = 1;
        u->stage    = STAGE_EXECUTING;
        u->exec_end = sim->cycle + delay - 1;

        sim->log[c->log_id].cycle_read     = sim->cycle;
        sim->log[c->log_id].cycle_exec_end = u->exec_end;
    }
}

/* ---------------------------------------------------------------------- */
/* Stage 4: Write result - wait for WAR hazards, then write & free unit   */
/* ---------------------------------------------------------------------- */

/* WAR: some other unit still has to read the register we are about to
 * overwrite (its Fj/Fk == our Fi and its Rj/Rk is still Yes). */
static int war_hazard(const Simulator *sim, const ProcState *s, int id)
{
    int Fi = s->units[id].Fi;

    if (Fi == NONE)
        return 0;
    for (int i = 0; i < sim->num_units; i++) {
        const Unit *f = &s->units[i];
        if (i == id || !f->busy)
            continue;
        if ((f->Fj == Fi && f->Rj) || (f->Fk == Fi && f->Rk))
            return 1;
    }
    return 0;
}

static void stage_write_result(Simulator *sim)
{
    const ProcState *cur = &sim->cur;
    ProcState *nxt = &sim->next;

    for (int id = 0; id < sim->num_units; id++) {
        const Unit *c = &cur->units[id];

        if (!c->busy || c->stage != STAGE_EXECUTING)
            continue;
        if (sim->cycle <= c->exec_end)       /* still executing */
            continue;
        if (war_hazard(sim, cur, id))
            continue;

        if (c->op == OP_ST) {
            nxt->mem[c->addr] = float_to_u32(c->result);
        } else if (c->Fi != NONE) {
            nxt->regs[c->Fi] = c->result;
            if (nxt->reg_result[c->Fi] == id)
                nxt->reg_result[c->Fi] = NONE;

            /* broadcast: every unit waiting for us now has its operand */
            for (int i = 0; i < sim->num_units; i++) {
                Unit *f = &nxt->units[i];
                if (f->Qj == id) { f->Qj = NONE; f->Rj = 1; }
                if (f->Qk == id) { f->Qk = NONE; f->Rk = 1; }
            }
        }

        sim->log[c->log_id].cycle_write = sim->cycle;
        reset_unit(&nxt->units[id]);
    }
}

/* ---------------------------------------------------------------------- */
/* Main loop                                                              */
/* ---------------------------------------------------------------------- */

int sim_step(Simulator *sim, FILE *traceunit_fp)
{
    /* traceunit shows the state at the START of the cycle */
    if (traceunit_fp != NULL)
        write_traceunit_line(traceunit_fp, sim, sim->cycle);

    sim->next = sim->cur;

    stage_fetch(sim);
    stage_issue(sim);
    stage_read_operands(sim);
    stage_write_result(sim);

    sim->cur = sim->next;
    sim->cycle++;

    /* Finished when issuing is over and every unit is free. Issuing is
     * over after HALT, or if memory ran out without a HALT. */
    const ProcState *s = &sim->cur;
    int issue_done = s->halt_reached || (s->fetch_stopped && s->iq.count == 0);
    return !(issue_done && !any_unit_busy(sim, s));
}

void sim_run(Simulator *sim, FILE *traceunit_fp)
{
    while (sim_step(sim, traceunit_fp)) {
        if (sim->cycle >= MAX_CYCLES) {
            fprintf(stderr, "Error: simulation did not finish after %d cycles\n",
                    MAX_CYCLES);
            break;
        }
    }
}
