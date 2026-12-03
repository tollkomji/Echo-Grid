#pragma once
#include "instruments.h"
Result imu_io(bool write, uint8_t reg, uint8_t *buf, uint8_t n);
Result joystick(uint16_t *x, uint16_t *y);
uint32_t micros(void);
void trigger(void);
void bench(void);
void paint(void);
extern bool fault;
Result ping(uint32_t *pulse, uint16_t *mm);
