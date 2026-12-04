#include "instruments.h"

Result wake(Transfer io, uint8_t *id)
{
    Result r = io(false, 0x75, id, 1);
    if (r != OK) return r;
    if (*id != 0x68) return WRONG_ID;
    uint8_t zero = 0;
    const uint8_t setup[] = {0x6b, 0x1b, 0x1c};
    for (unsigned i=0; i<sizeof setup; i++) {
        r = io(true, setup[i], &zero, 1);
        if (r != OK) return r;
    }
    return OK;
}

static int16_t word(const uint8_t *b)
{
    return (int16_t)((uint16_t)b[0] << 8 | b[1]);
}

Result sample(Transfer io, Motion *m)
{
    uint8_t b[14];
    Result r = io(false, 0x3b, b, sizeof b);
    if (r == OK) {
        for (int i=0; i<3; i++) {
            m->a[i] = word(b+2*i);
            m->g[i] = word(b+8+2*i);
        }
    }
    return r;
}

bool still(const Motion *m)
{
    uint32_t norm2 = 0;
    for (int i=0; i<3; i++) {
        int32_t a = m->a[i];
        norm2 += (uint32_t)(a*a);
        if (m->g[i] < -655 || m->g[i] > 655) return false;
    }
    // 0.9^2 and 1.1^2 in squared raw units, rounded inward.
    return norm2 >= 217432720u && norm2 <= 324806901u;
}

Result distance(uint32_t pulse_us, uint16_t *mm)
{
    if (pulse_us > 30000) return TIMEOUT;
    // The simulator controls distance in whole cm. Quantize before comparing
    // boundaries, so sub-step polling jitter cannot drop a 3 or 390 cm input.
    uint32_t d = 10 * ((pulse_us * 17 + 500) / 1000);
    if (d < 30 || d > 3900) return OUTSIDE;
    *mm = (uint16_t)d;
    return OK;
}

uint8_t band(uint16_t code)
{
    return code < 1365 ? 2 : code > 2730 ? 0 : 1;
}
