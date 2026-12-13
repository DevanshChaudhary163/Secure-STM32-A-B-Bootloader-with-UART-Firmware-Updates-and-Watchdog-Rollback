/*
 * Power-loss safe boot metadata (see metadata_if.h for the storage layout).
 *
 * KEEP THIS FILE IDENTICAL IN ALL THREE PROJECTS
 * (Bootloader, app_1, app_2). tools/check_shared_files.py checks this.
 */
#include "metadata_if.h"
#include <string.h>

#define RECORD_WORDS   (sizeof(boot_metadata_t) / 4U)
#define BANK_COUNT     2U
#define NO_RECORD      0xFFFFFFFFU

typedef char metadata_record_must_be_64_bytes[(sizeof(boot_metadata_t) == 64U) ? 1 : -1];

/* ---------------------------------------------------------------- helpers */

static uint32_t bank_address(uint32_t bank)
{
    return (bank == 0U) ? METADATA_BANK0_ADDRESS : METADATA_BANK1_ADDRESS;
}

static uint32_t bank_sector(uint32_t bank)
{
    return (bank == 0U) ? METADATA_BANK0_SECTOR : METADATA_BANK1_SECTOR;
}

static uint32_t bank_record_count(uint32_t bank)
{
    uint32_t size = (bank == 0U) ? METADATA_BANK0_SIZE : METADATA_BANK1_SIZE;
    return size / sizeof(boot_metadata_t);
}

static const boot_metadata_t *record_at(uint32_t bank, uint32_t index)
{
    return (const boot_metadata_t *)(bank_address(bank) + index * sizeof(boot_metadata_t));
}

/* Standard CRC-32 (same as zlib / Python binascii.crc32). Kept private so that
 * this file has no dependencies and can be shared with the applications. */
static uint32_t record_crc32(const boot_metadata_t *record)
{
    const uint8_t *data = (const uint8_t *)record;
    uint32_t length = sizeof(boot_metadata_t) - sizeof(uint32_t); /* all but record_crc */
    uint32_t crc = 0xFFFFFFFFU;

    for (uint32_t i = 0; i < length; i++)
    {
        crc ^= data[i];

        for (uint32_t bit = 0; bit < 8U; bit++)
        {
            crc = (crc & 1U) ? ((crc >> 1) ^ 0xEDB88320U) : (crc >> 1);
        }
    }

    return crc ^ 0xFFFFFFFFU;
}

static uint8_t record_is_blank(const boot_metadata_t *record)
{
    const volatile uint32_t *words = (const volatile uint32_t *)record;

    for (uint32_t i = 0; i < RECORD_WORDS; i++)
    {
        if (words[i] != 0xFFFFFFFFU)
        {
            return 0;
        }
    }

    return 1;
}

/* Finds the newest record with a correct CRC. Returns 1 if one exists.
 * Records are appended in order inside a bank, so each bank is scanned from
 * the end and the first good record found is that bank's newest one. The
 * newer of the two banks' records wins. */
static uint8_t find_newest(uint32_t *bank_out, const boot_metadata_t **record_out)
{
    const boot_metadata_t *best = NULL;
    uint32_t best_bank = 0;

    for (uint32_t bank = 0; bank < BANK_COUNT; bank++)
    {
        for (uint32_t i = bank_record_count(bank); i > 0U; i--)
        {
            const boot_metadata_t *record = record_at(bank, i - 1U);

            if (record->magic != METADATA_MAGIC || record->version != METADATA_VERSION)
            {
                continue;
            }

            if (record->record_crc != record_crc32(record) || !Metadata_IsValid(record))
            {
                continue;   /* e.g. a record cut short by a power loss */
            }

            if (best == NULL || record->sequence > best->sequence)
            {
                best = record;
                best_bank = bank;
            }

            break;          /* older records in this bank cannot be newer */
        }
    }

    if (best == NULL)
    {
        return 0;
    }

    *bank_out = best_bank;
    *record_out = best;
    return 1;
}

/* Index of the first record after the last used one, or NO_RECORD if full.
 * Records are only ever appended, so any half-written record lies before it. */
static uint32_t first_free_index(uint32_t bank)
{
    uint32_t count = bank_record_count(bank);

    for (uint32_t i = count; i > 0U; i--)
    {
        if (!record_is_blank(record_at(bank, i - 1U)))
        {
            return (i < count) ? i : NO_RECORD;
        }
    }

    return 0;
}

static void flash_unlock_and_clear_errors(void)
{
    HAL_FLASH_Unlock();
    __HAL_FLASH_CLEAR_FLAG(FLASH_FLAG_EOP | FLASH_FLAG_OPERR | FLASH_FLAG_WRPERR |
                           FLASH_FLAG_PGAERR | FLASH_FLAG_PGPERR | FLASH_FLAG_PGSERR);
}

static HAL_StatusTypeDef erase_bank(uint32_t bank)
{
    HAL_StatusTypeDef status;
    FLASH_EraseInitTypeDef erase_init;
    uint32_t sector_error = 0;

    flash_unlock_and_clear_errors();

    erase_init.TypeErase = FLASH_TYPEERASE_SECTORS;
    erase_init.Sector = bank_sector(bank);
    erase_init.NbSectors = 1;
    erase_init.VoltageRange = FLASH_VOLTAGE_RANGE_3;

    status = HAL_FLASHEx_Erase(&erase_init, &sector_error);

    HAL_FLASH_Lock();

    return status;
}

/* ------------------------------------------------------------- public API */

uint8_t Metadata_IsValid(const boot_metadata_t *metadata)
{
    if (metadata->magic != METADATA_MAGIC)
    {
        return 0;
    }

    if (metadata->version != METADATA_VERSION)
    {
        return 0;
    }

    if (metadata->active_slot != BOOT_SLOT_A &&
        metadata->active_slot != BOOT_SLOT_B)
    {
        return 0;
    }

    return 1;
}

void Metadata_GetDefault(boot_metadata_t *metadata)
{
    memset(metadata, 0, sizeof(boot_metadata_t));

    metadata->magic = METADATA_MAGIC;
    metadata->version = METADATA_VERSION;

    metadata->active_slot = BOOT_SLOT_A;

    /* Slot A is assumed to hold firmware flashed with the debugger.
     * Its size/CRC are unknown (0), so the bootloader skips the CRC check. */
    metadata->slot_a_state = SLOT_STATE_VALID;
    metadata->slot_b_state = SLOT_STATE_EMPTY;
}

void Metadata_Read(boot_metadata_t *metadata)
{
    uint32_t bank;
    const boot_metadata_t *newest;

    if (find_newest(&bank, &newest))
    {
        memcpy(metadata, newest, sizeof(boot_metadata_t));
    }
    else
    {
        memset(metadata, 0xFF, sizeof(boot_metadata_t));
    }
}

HAL_StatusTypeDef Metadata_Write(const boot_metadata_t *metadata)
{
    HAL_StatusTypeDef status = HAL_OK;
    boot_metadata_t record;
    const boot_metadata_t *newest = NULL;
    uint32_t bank = 0;
    uint32_t index;
    uint32_t address;
    const uint32_t *words = (const uint32_t *)&record;

    memcpy(&record, metadata, sizeof(record));
    record.magic = METADATA_MAGIC;
    record.version = METADATA_VERSION;
    record.sequence = 1U;

    if (find_newest(&bank, &newest))
    {
        record.sequence = newest->sequence + 1U;
    }

    record.record_crc = record_crc32(&record);

    index = first_free_index(bank);

    if (index == NO_RECORD)
    {
        /* Current bank full: start over in the other one. The newest record
         * stays intact in this bank until the new one is fully written. */
        bank ^= 1U;

        status = erase_bank(bank);

        if (status != HAL_OK)
        {
            return status;
        }

        index = 0;
    }

    address = bank_address(bank) + index * sizeof(boot_metadata_t);

    flash_unlock_and_clear_errors();

    /* record_crc is the last word, so it is programmed last. */
    for (uint32_t i = 0; i < RECORD_WORDS; i++)
    {
        status = HAL_FLASH_Program(FLASH_TYPEPROGRAM_WORD, address + i * 4U, words[i]);

        if (status != HAL_OK)
        {
            break;
        }
    }

    HAL_FLASH_Lock();

    if (status == HAL_OK &&
        memcmp((const void *)address, &record, sizeof(record)) != 0)
    {
        status = HAL_ERROR;
    }

    return status;
}

HAL_StatusTypeDef Metadata_InitDefault(void)
{
    boot_metadata_t metadata;

    Metadata_GetDefault(&metadata);

    return Metadata_Write(&metadata);
}

static void read_or_default(boot_metadata_t *metadata)
{
    Metadata_Read(metadata);

    if (!Metadata_IsValid(metadata))
    {
        Metadata_GetDefault(metadata);
    }
}

HAL_StatusTypeDef Metadata_MarkSlotPending(uint32_t slot, uint32_t image_size, uint32_t image_crc)
{
    boot_metadata_t metadata;

    if (slot != BOOT_SLOT_A && slot != BOOT_SLOT_B)
    {
        return HAL_ERROR;
    }

    read_or_default(&metadata);

    metadata.active_slot = slot;
    metadata.boot_attempts = 0;

    if (slot == BOOT_SLOT_A)
    {
        metadata.slot_a_state = SLOT_STATE_PENDING_TEST;
        metadata.slot_a_size = image_size;
        metadata.slot_a_crc = image_crc;
    }
    else
    {
        metadata.slot_b_state = SLOT_STATE_PENDING_TEST;
        metadata.slot_b_size = image_size;
        metadata.slot_b_crc = image_crc;
    }

    return Metadata_Write(&metadata);
}

HAL_StatusTypeDef Metadata_MarkSlotEmpty(uint32_t slot)
{
    boot_metadata_t metadata;

    if (slot != BOOT_SLOT_A && slot != BOOT_SLOT_B)
    {
        return HAL_ERROR;
    }

    read_or_default(&metadata);

    if (slot == BOOT_SLOT_A)
    {
        metadata.slot_a_state = SLOT_STATE_EMPTY;
        metadata.slot_a_size = 0;
        metadata.slot_a_crc = 0;
    }
    else
    {
        metadata.slot_b_state = SLOT_STATE_EMPTY;
        metadata.slot_b_size = 0;
        metadata.slot_b_crc = 0;
    }

    return Metadata_Write(&metadata);
}

HAL_StatusTypeDef Metadata_MarkSlotValid(uint32_t slot)
{
    boot_metadata_t metadata;

    if (slot != BOOT_SLOT_A && slot != BOOT_SLOT_B)
    {
        return HAL_ERROR;
    }

    read_or_default(&metadata);

    metadata.active_slot = slot;
    metadata.boot_attempts = 0;

    if (slot == BOOT_SLOT_A)
    {
        metadata.slot_a_state = SLOT_STATE_VALID;
    }
    else
    {
        metadata.slot_b_state = SLOT_STATE_VALID;
    }

    return Metadata_Write(&metadata);
}

HAL_StatusTypeDef Metadata_SetBootAttempts(uint32_t attempts)
{
    boot_metadata_t metadata;

    read_or_default(&metadata);

    metadata.boot_attempts = attempts;

    return Metadata_Write(&metadata);
}

HAL_StatusTypeDef Metadata_RollbackFromPending(void)
{
    boot_metadata_t metadata;
    uint32_t active;
    uint32_t other;

    Metadata_Read(&metadata);

    if (!Metadata_IsValid(&metadata))
    {
        Metadata_GetDefault(&metadata);
        return Metadata_Write(&metadata);
    }

    active = metadata.active_slot;
    other = Metadata_OtherSlot(active);

    if (Metadata_GetSlotState(&metadata, active) != SLOT_STATE_PENDING_TEST)
    {
        return HAL_OK; /* nothing to roll back */
    }

    if (active == BOOT_SLOT_A)
    {
        metadata.slot_a_state = SLOT_STATE_BAD;
    }
    else
    {
        metadata.slot_b_state = SLOT_STATE_BAD;
    }

    if (Metadata_GetSlotState(&metadata, other) == SLOT_STATE_VALID)
    {
        metadata.active_slot = other;
    }

    metadata.boot_attempts = 0;

    return Metadata_Write(&metadata);
}

uint32_t Metadata_GetSlotState(const boot_metadata_t *metadata, uint32_t slot)
{
    if (slot == BOOT_SLOT_A)
    {
        return metadata->slot_a_state;
    }

    if (slot == BOOT_SLOT_B)
    {
        return metadata->slot_b_state;
    }

    return SLOT_STATE_BAD;
}

uint32_t Metadata_OtherSlot(uint32_t slot)
{
    return (slot == BOOT_SLOT_A) ? BOOT_SLOT_B : BOOT_SLOT_A;
}

const char *Metadata_SlotName(uint32_t slot)
{
    if (slot == BOOT_SLOT_A)
    {
        return "SLOT_A";
    }
    else if (slot == BOOT_SLOT_B)
    {
        return "SLOT_B";
    }
    else
    {
        return "UNKNOWN";
    }
}

const char *Metadata_StateName(uint32_t state)
{
    if (state == SLOT_STATE_EMPTY)
    {
        return "EMPTY";
    }
    else if (state == SLOT_STATE_VALID)
    {
        return "VALID";
    }
    else if (state == SLOT_STATE_PENDING_TEST)
    {
        return "PENDING_TEST";
    }
    else if (state == SLOT_STATE_BAD)
    {
        return "BAD";
    }
    else
    {
        return "UNKNOWN";
    }
}
