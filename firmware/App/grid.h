#pragma once
#include "selection.h"
typedef struct { uint32_t id; uint16_t mm[3]; uint8_t count, next; } Cell;
typedef struct { uint32_t seq; Cell cells[9]; } Grid;
typedef struct { uint16_t median, spread; bool valid; } Reading;

Reading describe(const Cell *c);
bool accept(Grid *g, uint8_t requested, const Selection *end, Result result, uint16_t mm);
typedef struct {
    const uint8_t *base;
    bool (*erase)(unsigned page);
    bool (*write)(unsigned offset, uint64_t value);
} Store;
int restore(const Store *s, Grid *out);
bool save(const Store *s, const Grid *in);

typedef struct { Grid grid; uint32_t crc, version; uint64_t seal; } Record;
_Static_assert(sizeof(Record)==128,"layout changed");
#define SEAL UINT64_C(0x475249442d454e44)
void encode(Record *r, const Grid *g);
int destination(const Store *s,bool *recycle);
