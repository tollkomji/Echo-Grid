#include "selection.h"

void select_cell(Selection *s, Result adc, uint16_t horizontal, uint16_t vertical,
                 Result bus, const Motion *m)
{
    if (adc != OK || horizontal > 4095 || vertical > 4095) {
        s->repeats = 0;
    } else {
        uint8_t next = 3 * band(vertical) + band(horizontal);
        if (s->candidate != next) {
            s->candidate = next;
            s->repeats = 0;
        }
        if (s->repeats < 2) ++s->repeats;
        if (s->repeats == 2) s->cell = next;
    }
    if (bus != OK || !still(m)) s->quiet = 0;
    else if (s->quiet < 5) ++s->quiet;
    s->ready = s->quiet == 5 && s->repeats == 2;
}
