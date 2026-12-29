/*
 * scoreboard.c
 * The scoreboard algorithm: Fetch, Issue, Read Operands, Execute, Write Result.
 *
 * Every stage looks at sim->now (the state at the beginning of the cycle)
 * and writes its changes to sim->next (the state of the next cycle).
 */

#include "sim.h"

/* ---------------- Initialization ---------------- */

/* Prepares the simulator for cycle 0.
   The config and the memory were already read from the files. */
void init_simulator(Simulator *sim)
{
    /* The order here is the same as the opcode numbers */
    const char *type_names[NUM_UNIT_TYPES] = {"LD", "ST", "ADD", "SUB", "MUL", "DIV"};
    State *now = &sim->now;

    /* Create all the units: LD0, LD1, ..., ST0, ST1, ..., ADD0, ... */
    sim->num_units = 0;
    for (int type = 0; type < NUM_UNIT_TYPES; type++) {
        for (int i = 0; i < sim->config.num_units[type]; i++) {
            Unit *unit = &now->units[sim->num_units];

            sprintf(unit->name, "%s%d", type_names[type], i);
            unit->type = type;
            unit->busy = false;
            sim->num_units++;
        }
    }

    /* F0 = 0.0, F1 = 1.0, F2 = 2.0 ... */
    for (int i = 0; i < NUM_REGISTERS; i++) {
        now->registers[i] = (float)i;
        now->reg_status[i] = NONE;
    }

    now->queue_count = 0;
    now->pc = 0;
    now->fetch_done = false;
    now->issue_done = false;

    sim->cycle = 0;
    sim->trace_count = 0;
}

/* ---------------- Fetch ---------------- */

/* Reads one instruction from the memory into the queue, if there is room */
static void fetch(Simulator *sim)
{
    State *now = &sim->now;
    State *next = &sim->next;
    Instruction inst;

    if (now->fetch_done || now->queue_count == QUEUE_SIZE) {
        return;
    }

    inst = decode_instruction(now->memory[now->pc], now->pc);

    next->queue[next->queue_count] = inst;
    next->queue_count++;
    next->pc = now->pc + 1;

    /* Stop after HALT, or if we got to the end of the memory */
    if (inst.opcode == OP_HALT || next->pc == MEMORY_SIZE) {
        next->fetch_done = true;
    }
}

/* ---------------- Issue ---------------- */

/* Returns the first free unit of this type, or NONE if all of them are busy */
static int find_free_unit(const Simulator *sim, int type)
{
    for (int i = 0; i < sim->num_units; i++) {
        if (sim->now.units[i].type == type && !sim->now.units[i].busy) {
            return i;
        }
    }
    return NONE;
}

/* Returns the unit that is going to write this register, or NONE */
static int find_writing_unit(const Simulator *sim, int reg)
{
    if (reg == NONE) {
        return NONE;
    }
    return sim->now.reg_status[reg];
}

/* Removes the first instruction and moves all the others one place forward */
static void remove_from_queue(State *state)
{
    for (int i = 1; i < state->queue_count; i++) {
        state->queue[i - 1] = state->queue[i];
    }
    state->queue_count--;
}

/* Moves the first instruction in the queue into a free unit.
   Waits if there is no free unit (structural hazard) or if another unit is
   going to write the same destination register (WAW hazard). */
static void issue(Simulator *sim)
{
    State *now = &sim->now;
    State *next = &sim->next;
    Instruction inst;
    Unit *unit;
    InstTrace *trace;
    int unit_index;
    int Fi, Fj, Fk;

    if (now->issue_done || now->queue_count == 0) {
        return;
    }
    inst = now->queue[0];

    /* HALT doesn't enter a unit, it only stops the issue */
    if (inst.opcode == OP_HALT) {
        next->issue_done = true;
        return;
    }

    /* These two cases should not happen in a legal test. We stop the issue,
       because otherwise the simulator would never finish. */
    if (inst.opcode > OP_HALT) {
        printf("Error: unknown opcode %d in pc %d\n", inst.opcode, inst.pc);
        next->issue_done = true;
        return;
    }
    if (sim->config.num_units[inst.opcode] == 0) {
        printf("Error: there is no unit for the instruction in pc %d\n", inst.pc);
        next->issue_done = true;
        return;
    }

    /* Find which registers this instruction uses */
    if (inst.opcode == OP_LD) {
        Fi = inst.dst;          /* F[dst] = MEM[imm] */
        Fj = NONE;
        Fk = NONE;
    }
    else if (inst.opcode == OP_ST) {
        Fi = NONE;              /* MEM[imm] = F[src1] */
        Fj = NONE;
        Fk = inst.src1;
    }
    else {
        Fi = inst.dst;          /* F[dst] = F[src0] op F[src1] */
        Fj = inst.src0;
        Fk = inst.src1;
    }

    /* Structural hazard */
    unit_index = find_free_unit(sim, inst.opcode);
    if (unit_index == NONE) {
        return;
    }

    /* WAW hazard */
    if (find_writing_unit(sim, Fi) != NONE) {
        return;
    }

    /* No hazards, so fill the row of the unit in the scoreboard */
    unit = &next->units[unit_index];
    unit->busy = true;
    unit->Fi = Fi;
    unit->Fj = Fj;
    unit->Fk = Fk;
    unit->Qj = find_writing_unit(sim, Fj);
    unit->Qk = find_writing_unit(sim, Fk);
    unit->Rj = (unit->Qj == NONE);      /* a source we don't use is ready */
    unit->Rk = (unit->Qk == NONE);
    unit->address = inst.imm;
    unit->operands_read = false;
    unit->inst_index = sim->trace_count;

    if (Fi != NONE) {
        next->reg_status[Fi] = unit_index;
    }

    /* Start a new line for traceinst.txt */
    trace = &sim->trace[sim->trace_count];
    trace->inst = inst;
    trace->unit = unit_index;
    trace->cycle_issue = sim->cycle;
    sim->trace_count++;

    remove_from_queue(next);
}

/* ---------------- Read Operands and Execute ---------------- */

/* Checks if a LD or ST has to wait for an earlier LD or ST that uses the same
   address and didn't finish yet. Two LDs don't have to wait for each other. */
static bool has_memory_hazard(const Simulator *sim, const Unit *unit)
{
    if (unit->type != OP_LD && unit->type != OP_ST) {
        return false;
    }

    for (int i = 0; i < sim->num_units; i++) {
        const Unit *other = &sim->now.units[i];

        if (!other->busy) {
            continue;
        }
        if (other->type != OP_LD && other->type != OP_ST) {
            continue;
        }
        if (other->address != unit->address) {
            continue;
        }
        if (other->inst_index >= unit->inst_index) {
            continue;       /* the same instruction or a later one */
        }
        if (unit->type == OP_ST || other->type == OP_ST) {
            return true;
        }
    }
    return false;
}

/* Every unit that has all its operands reads them and starts the execution.
   Waits if an operand is not ready (RAW hazard) or for a memory hazard. */
static void read_operands(Simulator *sim)
{
    State *now = &sim->now;
    State *next = &sim->next;

    for (int i = 0; i < sim->num_units; i++) {
        const Unit *unit = &now->units[i];
        Unit *next_unit = &next->units[i];
        InstTrace *trace;

        if (!unit->busy || unit->operands_read) {
            continue;
        }

        /* RAW hazard */
        if (!unit->Rj || !unit->Rk) {
            continue;
        }

        if (has_memory_hazard(sim, unit)) {
            continue;
        }

        /* We calculate the result now, but it is written to the register or
           to the memory only in the Write Result stage */
        if (unit->type == OP_LD) {
            next_unit->result = bits_to_float(now->memory[unit->address]);
        }
        else if (unit->type == OP_ST) {
            next_unit->result = now->registers[unit->Fk];
        }
        else {
            next_unit->result = calculate(unit->type,
                                          now->registers[unit->Fj],
                                          now->registers[unit->Fk]);
        }

        /* This cycle is also the first cycle of the execution */
        next_unit->exec_end = sim->cycle + sim->config.delay[unit->type] - 1;
        next_unit->operands_read = true;
        next_unit->Rj = false;
        next_unit->Rk = false;

        trace = &sim->trace[unit->inst_index];
        trace->cycle_read = sim->cycle;
        trace->cycle_exec_end = next_unit->exec_end;
    }
}

/* ---------------- Write Result ---------------- */

/* Checks if another unit still needs to read the old value of the register
   that this unit wants to write */
static bool has_war_hazard(const Simulator *sim, const Unit *unit)
{
    if (unit->Fi == NONE) {
        return false;       /* ST doesn't write a register */
    }

    for (int i = 0; i < sim->num_units; i++) {
        const Unit *other = &sim->now.units[i];

        if (!other->busy) {
            continue;
        }
        if (other->Fj == unit->Fi && other->Rj) {
            return true;
        }
        if (other->Fk == unit->Fi && other->Rk) {
            return true;
        }
    }
    return false;
}

/* Tells all the units that wait for this unit that their operand is ready */
static void wake_up_waiting_units(Simulator *sim, int finished_unit)
{
    for (int i = 0; i < sim->num_units; i++) {
        Unit *unit = &sim->next.units[i];

        if (!unit->busy) {
            continue;
        }
        if (unit->Qj == finished_unit) {
            unit->Qj = NONE;
            unit->Rj = true;
        }
        if (unit->Qk == finished_unit) {
            unit->Qk = NONE;
            unit->Rk = true;
        }
    }
}

/* Every unit that finished its execution writes the result and becomes free.
   Waits if there is a WAR hazard. */
static void write_result(Simulator *sim)
{
    State *now = &sim->now;
    State *next = &sim->next;

    for (int i = 0; i < sim->num_units; i++) {
        const Unit *unit = &now->units[i];

        if (!unit->busy || !unit->operands_read) {
            continue;
        }
        if (sim->cycle <= unit->exec_end) {
            continue;       /* still executing */
        }
        if (has_war_hazard(sim, unit)) {
            continue;
        }

        if (unit->type == OP_ST) {
            next->memory[unit->address] = float_to_bits(unit->result);
        }
        else {
            next->registers[unit->Fi] = unit->result;
            next->reg_status[unit->Fi] = NONE;
            wake_up_waiting_units(sim, i);
        }

        next->units[i].busy = false;
        sim->trace[unit->inst_index].cycle_write = sim->cycle;
    }
}

/* ---------------- Main loop ---------------- */

/* The run is over when there is nothing left to issue and no unit is busy */
static bool is_finished(const Simulator *sim)
{
    const State *now = &sim->now;

    for (int i = 0; i < sim->num_units; i++) {
        if (now->units[i].busy) {
            return false;
        }
    }

    if (now->issue_done) {
        return true;
    }

    /* A program without HALT ends when the memory ends */
    return now->fetch_done && now->queue_count == 0;
}

void run_simulator(Simulator *sim, FILE *traceunit_file)
{
    while (!is_finished(sim)) {
        /* traceunit.txt shows the state at the beginning of the cycle */
        write_traceunit_line(traceunit_file, sim);

        sim->next = sim->now;

        /* write_result must be after issue. If an instruction is issued in the
           same cycle that the unit it waits for writes its result, then
           write_result has to wake it up too. */
        fetch(sim);
        issue(sim);
        read_operands(sim);
        write_result(sim);

        sim->now = sim->next;
        sim->cycle++;
    }
}
