#pragma once
#include <ctype.h>
#include <stdbool.h>
#include "gblink.h"
typedef struct { void *ctx; void (*tick)(void *, int cycles); void (*pace)(void *); bool (*barrier)(void *, int id); bool (*stop)(void *); } sim_host_t;
typedef struct { const char *rom, *sram, *script, *prefix, *name; uint32_t node_id; int start_delay; } sim_args_t;
typedef int (*sim_core_main_t)(const sim_host_t *, const gblink_port_t *, const sim_args_t *);
