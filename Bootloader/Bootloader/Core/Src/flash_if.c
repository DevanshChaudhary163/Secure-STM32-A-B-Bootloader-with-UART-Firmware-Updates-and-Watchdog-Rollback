#include "flash_if.h"

static void flash_unlock_and_clear_errors(void)
{
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
}

static HAL_StatusTypeDef erase_sector(uint32_t sector)
{
    HAL_StatusTypeDef status;
    FLASH_EraseInitTypeDef erase_init;
    uint32_t sector_error = 0;

    flash_unlock_and_clear_errors();

    erase_init.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase_init.Sector = sector;
    erase_init.NbSectors = 1;
    erase_init.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    status = HAL_FLASHEx_Erase(&erase_init, &sector_error);

    HAL_FLASH_Lock();

    return status;
}

HAL_StatusTypeDef Flash_Erase_Slot_A(void)
{
    return erase_sector(SLOT_A_SECTOR);
}

HAL_StatusTypeDef Flash_Erase_Slot_B(void)
{
    return erase_sector(SLOT_B_SECTOR);
}

HAL_StatusTypeDef Flash_Write_Buffer(uint32_t address, const uint8_t *data, uint32_t length)
{
    HAL_StatusTypeDef status = HAL_OK;
    uint32_t current_address = address;

    flash_unlock_and_clear_errors();

    for (uint32_t i = 0; i < length; i += 4U)
    {
        /* Bytes past the end of the data stay 0xFF (erased value). */
        uint32_t word = 0xFFFFFFFFU;

        for (uint32_t b = 0; b < 4U && (i + b) < length; b++)
        {
            word &= ~(0xFFUL << (8U * b));
            word |= ((uint32_t)data[i + b] << (8U * b));
        }

        status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, current_address, word);

        if (status != HAL_OK)
        {
            break;
        }

        current_address += 4U;
    }

    HAL_FLASH_Lock();

    return status;
}
