/*
 * input.c
 * Reads the two input files: cfg.txt and memin.txt.
 */

#include "sim.h"
#include <string.h>
#include <ctype.h>

#define MAX_LINE_LENGTH 256

/* Opens a text file for reading. Returns NULL if it can't be opened. */
static FILE *open_input_file(const char *file_name)
{
    FILE *file = fopen(file_name, "r");

    if (file == NULL) {
        printf("Error: cannot open %s\n", file_name);
        return NULL;
    }

    /* Some text editors add 3 hidden bytes (EF BB BF) at the beginning of
       the file. If they are there we skip them, and if not we go back to
       the beginning. */
    if (fgetc(file) != 0xEF || fgetc(file) != 0xBB || fgetc(file) != 0xBF) {
        rewind(file);
    }
    return file;
}

static void make_lower_case(char *text)
{
    for (int i = 0; text[i] != '\0'; i++) {
        text[i] = (char)tolower((unsigned char)text[i]);
    }
}

static void make_upper_case(char *text)
{
    for (int i = 0; text[i] != '\0'; i++) {
        text[i] = (char)toupper((unsigned char)text[i]);
    }
}

/* Converts text to a number. Returns -1 if the text is not a number. */
static int text_to_number(const char *text)
{
    int number;
    char extra;

    /* If sscanf also finds an extra character, it is something like "5abc" */
    if (sscanf(text, "%d%c", &number, &extra) != 1) {
        return -1;
    }
    return number;
}

/* Saves one parameter of cfg.txt in the right place in the config struct */
static void set_parameter(Config *config, const char *name, char *value)
{
    int number = text_to_number(value);

    if (strcmp(name, "add_nr_units") == 0) {
        config->num_units[OP_ADD] = number;
    }
    else if (strcmp(name, "sub_nr_units") == 0) {
        config->num_units[OP_SUB] = number;
    }
    else if (strcmp(name, "mul_nr_units") == 0) {
        config->num_units[OP_MULT] = number;
    }
    else if (strcmp(name, "div_nr_units") == 0) {
        config->num_units[OP_DIV] = number;
    }
    else if (strcmp(name, "ld_nr_units") == 0) {
        config->num_units[OP_LD] = number;
    }
    else if (strcmp(name, "st_nr_units") == 0) {
        config->num_units[OP_ST] = number;
    }
    else if (strcmp(name, "add_delay") == 0) {
        config->delay[OP_ADD] = number;
    }
    else if (strcmp(name, "sub_delay") == 0) {
        config->delay[OP_SUB] = number;
    }
    else if (strcmp(name, "mul_delay") == 0) {
        config->delay[OP_MULT] = number;
    }
    else if (strcmp(name, "div_delay") == 0) {
        config->delay[OP_DIV] = number;
    }
    else if (strcmp(name, "ld_delay") == 0) {
        config->delay[OP_LD] = number;
    }
    else if (strcmp(name, "st_delay") == 0) {
        config->delay[OP_ST] = number;
    }
    else if (strcmp(name, "trace_unit") == 0) {
        make_upper_case(value);
        strcpy(config->trace_unit, value);
    }
    else {
        printf("Warning: unknown parameter %s in the config file\n", name);
    }
}

/* Checks that all the numbers in the config are legal.
   A parameter that is missing in the file is still -1, so it fails here. */
static bool check_config(const Config *config)
{
    for (int type = 0; type < NUM_UNIT_TYPES; type++) {
        /* 0 units is legal, if the program doesn't use this type */
        if (config->num_units[type] < 0 ||
            config->num_units[type] > MAX_UNITS_PER_TYPE) {
            printf("Error: a nr_units parameter is missing or not between "
                   "0 and %d\n", MAX_UNITS_PER_TYPE);
            return false;
        }
        if (config->delay[type] < 1) {
            printf("Error: a delay parameter is missing or smaller than 1\n");
            return false;
        }
    }
    return true;
}

/* Reads cfg.txt. Every line looks like "name = value". */
bool read_config(const char *file_name, Config *config)
{
    char line[MAX_LINE_LENGTH];
    char name[MAX_LINE_LENGTH];
    char value[MAX_NAME_LENGTH];
    int  count;
    FILE *file;

    /* -1 means that we didn't read this parameter yet */
    for (int type = 0; type < NUM_UNIT_TYPES; type++) {
        config->num_units[type] = -1;
        config->delay[type] = -1;
    }
    config->trace_unit[0] = '\0';

    file = open_input_file(file_name);
    if (file == NULL) {
        return false;
    }

    while (fgets(line, MAX_LINE_LENGTH, file) != NULL) {
        /* The name is everything until a space or '='.
           The value is the word after the '=' (up to 15 characters). */
        count = sscanf(line, " %255[^= \t\r\n] = %15s", name, value);

        if (count < 1 || name[0] == '#') {
            continue;       /* an empty line or a comment */
        }
        if (count != 2) {
            printf("Warning: ignoring a bad line in the config file: %s\n", line);
            continue;
        }
        make_lower_case(name);
        set_parameter(config, name, value);
    }
    fclose(file);

    return check_config(config);
}

/* Reads memin.txt. Line number i has the value of memory[i] in hex. */
bool read_memory(const char *file_name, uint32_t memory[])
{
    char line[MAX_LINE_LENGTH];
    char extra[2];
    unsigned int word;
    int count;
    int address = 0;
    FILE *file;

    /* Lines that are missing at the end of the file are zeros */
    for (int i = 0; i < MEMORY_SIZE; i++) {
        memory[i] = 0;
    }

    file = open_input_file(file_name);
    if (file == NULL) {
        return false;
    }

    while (fgets(line, MAX_LINE_LENGTH, file) != NULL) {
        /* Read up to 8 hex digits, and check that nothing comes after them */
        count = sscanf(line, "%8x %1s", &word, extra);

        if (count == EOF) {
            address++;      /* an empty line, the memory there stays 0 */
            continue;
        }
        if (count != 1) {
            printf("Error: line %d in %s is not a hex number\n",
                   address + 1, file_name);
            fclose(file);
            return false;
        }
        if (address >= MEMORY_SIZE) {
            printf("Warning: %s has more than %d lines\n", file_name, MEMORY_SIZE);
            break;
        }
        memory[address] = word;
        address++;
    }
    fclose(file);

    return true;
}
