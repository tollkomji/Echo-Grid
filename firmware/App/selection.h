#pragma once
#include "instruments.h"
typedef struct {
    uint8_t candidate, repeats, cell, quiet;
    bool ready;
} Selection;
void select_cell(Selection *s, Result adc, uint16_t horizontal, uint16_t vertical,
                 Result bus, const Motion *m);
