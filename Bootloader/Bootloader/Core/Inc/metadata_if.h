#ifndef METADATA_IF_H
#define METADATA_IF_H

/*
 * Boot metadata shared by the bootloader and both applications.
 *
 * KEEP THIS FILE AND metadata_if.c IDENTICAL IN ALL THREE PROJECTS
 * (Bootloader, app_1, app_2). tools/check_shared_files.py checks this.
 *
 * Storage layout (power-loss safe):
 *   The metadata is an append-only log of fixed 64-byte records spread over
 *   two flash sectors ("banks"). Every write appends a new record with a
 *   sequence number one higher than the newest one and a CRC32 over the
 *   record. Readers take the newest record whose CRC is correct.
 *
 *   - A power cut while a record is being programmed leaves a record with a
 *     bad CRC, which is ignored: the previous record is still the newest.
 *   - When a bank is full, the OTHER bank is erased and written. The newest
 *     record survives in the full bank until the new one is complete, so an
 *     erase interrupted by a power cut loses nothing either.
 */

#include "main.h"
#include <stdint.h>

/* Bank 0: flash sector 4 (64 KB) */
#ifndef METADATA_BANK0_ADDRESS
#define METADATA_BANK0_ADDRESS   0x08010000U
#endif
#define METADATA_BANK0_SECTOR    FLASH_SECTOR_4
#define METADATA_BANK0_SIZE      (64U * 1024U)

/* Bank 1: flash sector 7 (128 KB) */
#ifndef METADATA_BANK1_ADDRESS
#define METADATA_BANK1_ADDRESS   0x08060000U
#endif
#define METADATA_BANK1_SECTOR    FLASH_SECTOR_7
#define METADATA_BANK1_SIZE      (128U * 1024U)

#define METADATA_MAGIC     0xB00710ADU
#define METADATA_VERSION   2U

#define BOOT_SLOT_A        1U
#define BOOT_SLOT_B        2U

#define SLOT_STATE_EMPTY         0U
#define SLOT_STATE_VALID         1U
#define SLOT_STATE_PENDING_TEST  2U
#define SLOT_STATE_BAD           3U

typedef struct
{
    uint32_t magic;
    uint32_t version;
    uint32_t sequence;        /* increases by one with every write */

    uint32_t active_slot;

    uint32_t slot_a_state;
    uint32_t slot_b_state;

    uint32_t slot_a_size;     /* image size in bytes, 0 = unknown (e.g. flashed by debugger) */
    uint32_t slot_b_size;

    uint32_t slot_a_crc;      /* CRC32 of the image, checked by the bootloader before every boot */
    uint32_t slot_b_crc;

    uint32_t boot_attempts;

    uint32_t reserved[4];

    uint32_t record_crc;      /* CRC32 over all words above; must stay the last field */
} boot_metadata_t;

uint8_t Metadata_IsValid(const boot_metadata_t *metadata);
void Metadata_GetDefault(boot_metadata_t *metadata);

/* Copies the newest valid record. If there is none, fills *metadata with
 * 0xFF so that Metadata_IsValid() returns 0. */
void Metadata_Read(boot_metadata_t *metadata);

/* Appends *metadata as the newest record (sequence and CRC are filled in). */
HAL_StatusTypeDef Metadata_Write(const boot_metadata_t *metadata);

HAL_StatusTypeDef Metadata_InitDefault(void);

/* New image written to 'slot': make it active, PENDING_TEST, attempts = 0.
 * The other slot's state is left as it is. */
HAL_StatusTypeDef Metadata_MarkSlotPending(uint32_t slot, uint32_t image_size, uint32_t image_crc);

/* Called by the bootloader before it erases 'slot' for an update, so that the
 * metadata never claims a half-written slot is VALID. */
HAL_StatusTypeDef Metadata_MarkSlotEmpty(uint32_t slot);

/* Called by an application once it has proven itself healthy. */
HAL_StatusTypeDef Metadata_MarkSlotValid(uint32_t slot);

HAL_StatusTypeDef Metadata_SetBootAttempts(uint32_t attempts);

/* The active slot was PENDING_TEST and did not confirm itself: mark it BAD
 * and, if the other slot is VALID, make that one active. */
HAL_StatusTypeDef Metadata_RollbackFromPending(void);

uint32_t Metadata_GetSlotState(const boot_metadata_t *metadata, uint32_t slot);
uint32_t Metadata_OtherSlot(uint32_t slot);

const char *Metadata_SlotName(uint32_t slot);
const char *Metadata_StateName(uint32_t state);

#endif
