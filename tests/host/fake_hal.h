#pragma once
#define __MAIN_H   /* stop the real main.h (and the real HAL) from being included */
/* Minimal fake of the STM32 HAL flash API for host tests. Flash banks are RAM arrays;
 * power cuts can be injected while programming or erasing. */
#include <stdint.h>
#include <string.h>
typedef enum { HAL_OK = 0, HAL_ERROR = 1 } HAL_StatusTypeDef;
typedef struct { uint32_t TypeErase, Banks, Sector, NbSectors, VoltageRange; } FLASH_EraseInitTypeDef;
#define FLASH_TYPEERASE_SECTORS 0
#define FLASH_VOLTAGE_RANGE_3 2
#define FLASH_TYPEPROGRAM_WORD 2
#define FLASH_SECTOR_4 4
#define FLASH_SECTOR_7 7
#define FLASH_FLAG_EOP 1
#define FLASH_FLAG_OPERR 2
#define FLASH_FLAG_WRPERR 4
#define FLASH_FLAG_PGAERR 8
#define FLASH_FLAG_PGPERR 16
#define FLASH_FLAG_PGSERR 32
#define __HAL_FLASH_CLEAR_FLAG(x) ((void)(x))
extern uint32_t bank0[16384], bank1[32768];
#define METADATA_BANK0_ADDRESS ((uint32_t)(uintptr_t)bank0)
#define METADATA_BANK1_ADDRESS ((uint32_t)(uintptr_t)bank1)
extern int cut_after_words;  /* -1 = no power cut; else words programmed before power dies */
extern int cut_erase;        /* 1 = power dies half way through the next erase */
extern int dead;             /* MCU is "off" until reboot */
extern int erase_count;
static inline void HAL_FLASH_Unlock(void) {}
static inline void HAL_FLASH_Lock(void) {}
static inline HAL_StatusTypeDef HAL_FLASHEx_Erase(FLASH_EraseInitTypeDef *e, uint32_t *err) {
  if (dead) return HAL_ERROR;
  uint32_t *b = e->Sector == 4 ? bank0 : bank1; size_t n = e->Sector == 4 ? 16384 : 32768;
  erase_count++;
  if (cut_erase) { for (size_t i = 0; i < n / 2; i++) b[i] = 0xFFFFFFFF; for (size_t i = n/2; i < n; i += 7) b[i] ^= 0x00F0F00F; cut_erase = 0; dead = 1; return HAL_ERROR; }
  for (size_t i = 0; i < n; i++) b[i] = 0xFFFFFFFF; *err = 0xFFFFFFFF; return HAL_OK; }
static inline HAL_StatusTypeDef HAL_FLASH_Program(uint32_t t, uint32_t addr, uint64_t d) {
  if (dead) return HAL_ERROR;
  if (cut_after_words == 0) { *(volatile uint32_t *)addr &= ((uint32_t)d | 0x5A5A0000u); dead = 1; return HAL_ERROR; } /* half-programmed word */
  if (cut_after_words > 0) cut_after_words--;
  *(volatile uint32_t *)addr &= (uint32_t)d; return HAL_OK; }
