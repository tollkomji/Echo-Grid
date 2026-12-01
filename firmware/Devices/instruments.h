#pragma once
#include <stdint.h>
#include <stdbool.h>

typedef enum { OK, NACK, TIMEOUT, WRONG_ID, OUTSIDE, IO_ERROR } Result;
typedef Result (*Transfer)(bool write, uint8_t reg, uint8_t *buf, uint8_t n);
typedef struct { int16_t a[3], g[3]; } Motion;
Result wake(Transfer io, uint8_t *id);
Result sample(Transfer io, Motion *m);
Result distance(uint32_t pulse_us, uint16_t *mm);
uint8_t band(uint16_t code);
bool still(const Motion *m);
