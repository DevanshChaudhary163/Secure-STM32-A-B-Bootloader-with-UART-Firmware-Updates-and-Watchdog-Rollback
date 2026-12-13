# Host tests

`test_metadata.c` compiles the real `metadata_if.c` on a PC against a fake
flash (`fake_hal.h`) and checks:

- thousands of metadata writes across several bank switches;
- a power cut after every possible number of programmed words of a record;
- a power cut in the middle of a bank (sector) erase;
- the slot state machine (no unconfirmed slot is ever promoted to VALID,
  rollback with and without a VALID fallback).

The fake flash addresses are cast to `uint32_t`, so build as 32-bit:

```
gcc -m32 -O2 -Wall -I Bootloader/Bootloader/Core/Inc tests/host/test_metadata.c -o test_metadata
./test_metadata
```

Run from the repository root. Expected last line: `ALL METADATA TESTS PASSED`.
