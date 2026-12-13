#ifndef FLASH_IF_H
#define FLASH_IF_H

#include "main.h"
#include <stdint.h>

/*
 * STM32F401RE flash map (512 KB)
 *   Sectors 0-3  0x08000000  64 KB   bootloader
 *   Sector  4    0x08010000  64 KB   metadata bank 0
 *   Sector  5    0x08020000 128 KB   application slot A
 *   Sector  6    0x08040000 128 KB   application slot B
 *   Sector  7    0x08060000 128 KB   metadata bank 1
 */
#define SLOT_A_ADDRESS       0x08020000U
#define SLOT_A_SECTOR        FLASH_SECTOR_5
#define SLOT_A_SIZE          (128U * 1024U)
#define SLOT_B_ADDRESS       0x08040000U
#define SLOT_B_SECTOR        FLASH_SECTOR_6
#define SLOT_B_SIZE          (128U * 1024U)

HAL_StatusTypeDef Flash_Erase_Slot_A(void);
HAL_StatusTypeDef Flash_Erase_Slot_B(void);
HAL_StatusTypeDef Flash_Write_Buffer(uint32_t address, const uint8_t *data, uint32_t length);

#endif
