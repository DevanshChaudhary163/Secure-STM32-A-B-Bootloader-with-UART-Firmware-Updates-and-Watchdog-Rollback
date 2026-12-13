#ifndef BOOT_JUMP_H
#define BOOT_JUMP_H

#include "main.h"
#include "flash_if.h"
#include <stdint.h>

/*
 * Independent watchdog (IWDG) armed by the bootloader just before it jumps to
 * an application. Once started it cannot be stopped (only a reset stops it),
 * so every application MUST reload it (write 0xAAAA to IWDG->KR) regularly.
 *
 * Timeout = (RELOAD + 1) * PRESCALER / f_LSI = 4096 * 64 / 32 kHz ~= 8.2 s.
 * LSI is only accurate to roughly 17-47 kHz on the F401, so the real timeout
 * is somewhere between about 5.6 s and 15.4 s: reload well within 5 s.
 */
#define BOOT_IWDG_PRESCALER_DIV64   4U      /* IWDG_PR value for /64 */
#define BOOT_IWDG_RELOAD            4095U   /* maximum */

void jump_to_app(void);
void jump_to_address(uint32_t app_address);

#endif
