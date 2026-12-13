#include <stdio.h>
#include <stdlib.h>
#include "fake_hal.h"
uint32_t bank0[16384], bank1[32768]; int cut_after_words = -1, cut_erase = 0, dead = 0, erase_count = 0;
#include "../../Bootloader/Bootloader/Core/Src/metadata_if.c"
static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); puts(""); } } while (0)
static void reboot(void) { dead = 0; cut_after_words = -1; cut_erase = 0; }
static uint32_t cur_attempts(void) { boot_metadata_t m; Metadata_Read(&m); return Metadata_IsValid(&m) ? m.boot_attempts : 0xDEAD; }
int main(void) {
  memset(bank0, 0xFF, sizeof bank0); memset(bank1, 0xFF, sizeof bank1);
  boot_metadata_t m; Metadata_Read(&m);
  CHECK(!Metadata_IsValid(&m), "blank flash must read as invalid");
  /* old v1 record at start of bank 0 and the old flashtest word in bank 1 */
  bank0[0] = METADATA_MAGIC; bank0[1] = 1; bank0[2] = BOOT_SLOT_B; bank1[0] = 0x12345678;
  Metadata_Read(&m); CHECK(!Metadata_IsValid(&m), "v1 record must be ignored");
  CHECK(Metadata_InitDefault() == HAL_OK, "init");
  Metadata_Read(&m); CHECK(Metadata_IsValid(&m) && m.active_slot == BOOT_SLOT_A && m.sequence == 1, "default after init");

  /* 1. 7000 writes: several bank switches, newest value always read back */
  for (uint32_t i = 1; i <= 7000; i++) {
    CHECK(Metadata_SetBootAttempts(i) == HAL_OK, "write %lu", (unsigned long)i);
    if (cur_attempts() != i) { CHECK(0, "after write %lu read %lu", (unsigned long)i, (unsigned long)cur_attempts()); break; }
  }
  printf("7000 writes OK, %d sector erases\n", erase_count);

  /* 2. power cut after k words of a record, at many log positions incl. just before a bank switch */
  int cases = 0;
  for (int round = 0; round < 3200; round++) {
    uint32_t before = cur_attempts();
    int k = round % 17;               /* 0..16 words get through */
    cut_after_words = k;
    HAL_StatusTypeDef st = Metadata_SetBootAttempts(before + 1);
    uint32_t after_cut;
    reboot(); after_cut = cur_attempts();
    if (k < 16) CHECK(st != HAL_OK && after_cut == before, "cut after %d words: read %lu expected old %lu", k, (unsigned long)after_cut, (unsigned long)before);
    else CHECK(st == HAL_OK && after_cut == before + 1, "full write must succeed");
    /* device keeps working after the cut */
    CHECK(Metadata_SetBootAttempts(after_cut + 1) == HAL_OK && cur_attempts() == after_cut + 1, "write after cut");
    cases++;
  }
  printf("%d power-cut-during-program cases OK\n", cases);

  /* 3. power cut in the middle of a bank-switch erase */
  int erase_cuts = 0;
  for (int round = 0; round < 4000 && erase_cuts < 5; round++) {
    uint32_t bank; const boot_metadata_t *n; find_newest(&bank, &n);
    if (first_free_index(bank) == NO_RECORD) {          /* next write will erase the other bank */
      uint32_t before = n->boot_attempts;
      cut_erase = 1; CHECK(Metadata_SetBootAttempts(before + 1) != HAL_OK, "erase cut returns error");
      reboot(); CHECK(cur_attempts() == before, "after erase cut read %lu expected %lu", (unsigned long)cur_attempts(), (unsigned long)before);
      CHECK(Metadata_SetBootAttempts(before + 5) == HAL_OK && cur_attempts() == before + 5, "write after erase cut");
      erase_cuts++;
    } else Metadata_SetBootAttempts(cur_attempts() + 1);
  }
  printf("%d power-cut-during-erase cases OK\n", erase_cuts);

  /* 4. state machine */
  Metadata_InitDefault();
  Metadata_MarkSlotPending(BOOT_SLOT_B, 1000, 0xABCD);
  Metadata_SetBootAttempts(1);                       /* B trial boot, never confirms */
  Metadata_MarkSlotPending(BOOT_SLOT_A, 2000, 0x1234); /* update A while B unconfirmed */
  Metadata_Read(&m);
  CHECK(m.slot_b_state == SLOT_STATE_PENDING_TEST, "B must NOT be promoted to VALID (got %s)", Metadata_StateName(m.slot_b_state));
  CHECK(m.slot_a_crc == 0x1234 && m.slot_a_size == 2000, "A size/crc stored");
  Metadata_RollbackFromPending(); Metadata_Read(&m);
  CHECK(m.slot_a_state == SLOT_STATE_BAD && m.active_slot == BOOT_SLOT_A, "no VALID fallback: A marked BAD, active unchanged");

  Metadata_InitDefault(); Metadata_MarkSlotPending(BOOT_SLOT_B, 10, 1); Metadata_SetBootAttempts(1); Metadata_RollbackFromPending(); Metadata_Read(&m);
  CHECK(m.active_slot == BOOT_SLOT_A && m.slot_a_state == SLOT_STATE_VALID && m.slot_b_state == SLOT_STATE_BAD && m.boot_attempts == 0, "normal rollback to A");
  Metadata_MarkSlotPending(BOOT_SLOT_B, 10, 1); Metadata_MarkSlotValid(BOOT_SLOT_B); Metadata_Read(&m);
  CHECK(m.active_slot == BOOT_SLOT_B && m.slot_b_state == SLOT_STATE_VALID && m.slot_a_state == SLOT_STATE_VALID, "confirm B");

  printf(fails ? "%d FAILURES\n" : "ALL METADATA TESTS PASSED\n", fails);
  return fails != 0;
}
