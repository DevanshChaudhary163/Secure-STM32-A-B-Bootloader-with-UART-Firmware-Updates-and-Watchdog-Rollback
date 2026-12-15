# Secure STM32 Dual-Slot (A/B) Bootloader with UART Updates & Watchdog Rollback

[![MCU](https://img.shields.io/badge/MCU-STM32F401RE-00205B?style=for-the-badge&logo=stmicroelectronics&logoColor=white)](https://www.st.com/en/microcontrollers-microprocessors/stm32f401re.html)
[![Core](https://img.shields.io/badge/Core-ARM%20Cortex--M4%20%40%2084MHz-0091BD?style=for-the-badge&logo=arm&logoColor=white)](https://developer.arm.com/Processors/Cortex-M4)
[![Language](https://img.shields.io/badge/Language-C%20%2F%20Python-00599C?style=for-the-badge&logo=c&logoColor=white)](https://en.wikipedia.org/wiki/C_(programming_language))
[![Interface](https://img.shields.io/badge/Interface-UART%20%40%20115200-orange?style=for-the-badge)](https://en.wikipedia.org/wiki/Universal_asynchronous_receiver-transmitter)
[![Status](https://img.shields.io/badge/Status-Prototype-blue?style=for-the-badge)](https://github.com/DevanshChaudhary163/Secure-STM32-A-B-Bootloader-with-UART-Firmware-Updates-and-Watchdog-Rollback)

> **A fail-safe dual-slot (A/B) bootloader for the STM32F401RE featuring ACK-paced UART firmware updates, CRC32 checks on every update and before every boot, vector table validation, trial-boot staging, watchdog-backed rollback and power-loss-safe metadata.**

---

<p align="center">
  <img src="https://github.com/user-attachments/assets/610c6de6-b9f3-4a1c-913b-72ec086deb3b" alt="Python GUI Firmware Uploader" width="720" />
  <br />
  <em>Figure 1: Desktop GUI Firmware Uploader built with Python / Tkinter displaying slot state, CRC calculation, and live UART telemetry.</em>
</p>

---

## Table of Contents

- [1. Project Overview](#1-project-overview)
- [2. Quick Start Guide](#2-quick-start-guide)
- [3. Hardware Specifications](#3-hardware-specifications)
- [4. System Architecture](#4-system-architecture)
- [5. Flash Memory Layout](#5-flash-memory-layout)
- [6. Project Structure](#6-project-structure)
- [7. Linker Script Configuration](#7-linker-script-configuration)
- [8. Vector Table Relocation](#8-vector-table-relocation)
- [9. Metadata System & Slot Lifecycle](#9-metadata-system--slot-lifecycle)
- [10. Boot Flow & Decision Logic](#10-boot-flow--decision-logic)
- [11. Entering Bootloader Mode](#11-entering-bootloader-mode)
- [12. Bootloader Command Interface](#12-bootloader-command-interface)
- [13. Firmware Update Protocol](#13-firmware-update-protocol)
- [14. CRC32 Firmware Validation](#14-crc32-firmware-validation)
- [15. Pre-Boot Integrity & Vector Sanity Checks](#15-pre-boot-integrity--vector-sanity-checks)
- [16. Application Self-Confirmation Mechanism](#16-application-self-confirmation-mechanism)
- [17. Automated Watchdog Rollback Flow](#17-automated-watchdog-rollback-flow)
- [18. Host Upload Tools (CLI & GUI)](#18-host-upload-tools-cli--gui)
- [19. Firmware Selection & Slot Matching](#19-firmware-selection--slot-matching)
- [20. Verification & Demo Test Cases](#20-verification--demo-test-cases)
- [21. Completed Features](#21-completed-features)
- [22. Known Limitations & Future Roadmap](#22-known-limitations--future-roadmap)
- [23. Summary](#23-summary)

---

## 1. Project Overview

In mission-critical embedded systems and IoT devices, firmware updates over-the-air (OTA) or over communication buses (UART, CAN, USB) present a major point of failure. If an update is interrupted, corrupted, or contains fatal bugs that prevent normal execution, the device can be bricked.

This project implements a **Dual-Slot (A/B) Bootloader** on the **STM32 NUCLEO-F401RE**. The bootloader executes on reset and safely mediates execution between two symmetric application slots:

* **Slot A** (`0x08020000` - 128 KB)
* **Slot B** (`0x08040000` - 128 KB)

### Key Architectural Highlights
* **Active / Inactive Dual-Banking:** The device runs from one slot while updates are written exclusively to the inactive slot, eliminating downtime during transfer.
* **Integrity Guard:** CRC32 computed over the flashed bytes rejects corrupt updates, and the stored CRC is checked again **before every boot**.
* **Pre-Boot Sanity Checks:** Verifies the initial stack pointer is in SRAM and the reset handler is a Thumb address inside the slot being booted.
* **Trial-Boot Staging (`PENDING_TEST`):** Newly flashed firmware gets exactly one trial boot.
* **Self-Confirmation:** The new application must mark itself `VALID` in the metadata.
* **Watchdog-Backed Rollback:** The bootloader arms the Independent Watchdog (IWDG, ~8 s) right before every jump. An application that hangs or crashes before confirming itself stops reloading it, the IWDG resets the MCU, and the bootloader marks the slot `BAD` and boots the previous `VALID` firmware.
* **Power-Loss-Safe Metadata:** Metadata is an append-only log of CRC-protected records over two flash sectors, so a power cut during any metadata write or erase never loses the last good state.

> [!IMPORTANT]
> **What "secure" means here:** CRC32 detects *accidental* corruption only. Images are not signed or authenticated, and anyone with access to the UART in bootloader mode can flash firmware. See [Known limitations](#22-known-limitations--future-roadmap).

---

## 2. Quick Start Guide

```mermaid
flowchart LR
    A["1. Build in STM32CubeIDE<br/>(Bootloader, app_1, app_2)"] --> B["2. Flash Bootloader<br/>via ST-LINK"]
    B --> C["3. Hold B1 & Reset<br/>Enter Bootloader Mode"]
    C --> D["4. Run GUI / CLI Uploader<br/>Flash Inactive Slot"]
    D --> E["5. Reset MCU<br/>Firmware Validates & Boots"]
```

### 1. Prerequisites
* **IDE:** [STM32CubeIDE](https://www.st.com/en/development-tools/stm32cubeide.html) (v1.14+ recommended)
* **Python:** Python 3.8+ with `pyserial` installed:
  ```bash
  pip install pyserial
  ```

### 2. Build Binaries
Open the projects in STM32CubeIDE and build all three configurations (`Release` or `Debug`):
1. `Bootloader/Bootloader` &rarr; generates `Bootloader.elf`
2. `app/app_1` (linked to Slot A) &rarr; generates `app_1.bin`
3. `app_2/app_2` (linked to Slot B) &rarr; generates `app_2.bin`

### 3. Flash Bootloader
Flash `Bootloader.elf` onto the NUCLEO-F401RE board via the onboard ST-LINK debugger.

### 4. Enter Bootloader Mode & Upload
1. Hold down the blue **USER Button (B1 / PC13)** and press the black **RESET Button (B2)**.
2. Release B1 after ~1 second. The onboard LED/UART will confirm `BOOTLOADER MODE ACTIVE`.
3. Launch the Python GUI uploader:
   ```bash
   python tools/gui_uploader.py
   ```
4. Select your COM port, click **Read Metadata**, select the recommended application binary (`app_1.bin` or `app_2.bin`), and click **Upload Firmware**.

> [!IMPORTANT]
> **Upgrading from the previous version:** rebuild and reflash **both** applications as well as the bootloader. The bootloader now arms the watchdog before every jump, and older application builds do not reload it, so they would be reset about 8 s after starting. Old (version 1) metadata is ignored; run `metainit` once in bootloader mode, or let the first `update` create fresh metadata.

---

## 3. Hardware Specifications

<p align="center">
  <img src="https://github.com/user-attachments/assets/b20f896d-d244-4406-bfdb-30f38c235d37" alt="STM32 NUCLEO-F401RE Board" width="480" />
  <br />
  <em>Figure 2: STMicroelectronics NUCLEO-F401RE Development Board.</em>
</p>

| Parameter | Specification | Details |
| :--- | :--- | :--- |
| **Development Board** | STMicroelectronics NUCLEO-F401RE | Onboard ST-LINK/V2-1 debugger & VCP |
| **Microcontroller (MCU)** | STM32F401RET6 | ARM 32-bit Cortex-M4 CPU with FPU |
| **Clock Frequency** | 84 MHz | HSI + PLL configuration |
| **Flash Memory** | 512 KB | Partitioned into 8 variable sectors |
| **SRAM** | 96 KB | `0x20000000` to `0x20018000` |
| **UART Interface** | USART2 | `115200 baud, 8-N-1` over ST-LINK VCP |
| **User Push Button** | B1 (`PC13`) | Active LOW (Trigger for Bootloader CLI) |
| **User Status LED** | LD2 (`PA5`) | Green LED (Status & Error Indication) |

---

## 4. System Architecture

The overall hardware-to-software architecture bridges the host PC update tools with the STM32 on-chip memory and boot control logic:

```mermaid
flowchart LR
    subgraph Host["Host PC (Operator / CI Station)"]
        CLI["Python CLI Flasher<br/><code>tools/uart_update.py</code>"]
        GUI["Tkinter GUI Flasher<br/><code>tools/gui_uploader.py</code>"]
    end

    subgraph Hardware["Hardware Interface"]
        VCP["ST-LINK V2.1 VCP<br/>(Virtual COM Port @ 115200)"]
    end

    subgraph MCU["STM32F401RE MCU"]
        UART["USART2 Peripheral<br/>PA2 (TX) / PA3 (RX)"]
        BL_CORE["Bootloader Engine<br/><code>0x08000000</code>"]
        
        subgraph FLASH_MEM["Internal Flash Memory (512 KB)"]
            META[("Metadata bank 0 (Sector 4)<br/><code>0x08010000</code><br/>[State, Size, CRC, Attempts]")]
            SLOT_A["Slot A (Sector 5)<br/><code>0x08020000</code> (128 KB)"]
            SLOT_B["Slot B (Sector 6)<br/><code>0x08040000</code> (128 KB)"]
            META1[("Metadata bank 1 (Sector 7)<br/><code>0x08060000</code> (128 KB)")]
        end
    end

    CLI -->|USB CDC Serial| VCP
    GUI -->|USB CDC Serial| VCP
    VCP -->|TTL UART| UART
    UART --> BL_CORE
    BL_CORE <-->|Read / Write State| META
    BL_CORE <-->|Read / Write State| META1
    BL_CORE -->|Erase / Write / Verify| SLOT_A
    BL_CORE -->|Erase / Write / Verify| SLOT_B
    BL_CORE -.->|Vector Table Relocation & Jump| SLOT_A
    BL_CORE -.->|Vector Table Relocation & Jump| SLOT_B
```

---

## 5. Flash Memory Layout

The STM32F401RE has **512 KB** of on-chip flash structured in non-uniform sector sizes. The memory map is strictly partitioned to guarantee isolation between the bootloader, persistent operational metadata, and executable application slots:

```mermaid
flowchart TD
    subgraph MAP["STM32F401RE Flash Memory Partitioning (512 KB Total)"]
        direction TB
        SEC0["<b>Sectors 0 - 3 (64 KB Total)</b><br/><code>0x08000000 - 0x0800FFFF</code><br/>Bootloader Firmware (Hardware Init, UART Engine, CRC32, Boot Jump)"]
        SEC4["<b>Sector 4 (64 KB)</b><br/><code>0x08010000 - 0x0801FFFF</code><br/>Metadata bank 0 (append-only log of 64-byte records)"]
        SEC5["<b>Sector 5 (128 KB)</b><br/><code>0x08020000 - 0x0803FFFF</code><br/>Application Slot A (Active / Inactive App Image 1)"]
        SEC6["<b>Sector 6 (128 KB)</b><br/><code>0x08040000 - 0x0805FFFF</code><br/>Application Slot B (Active / Inactive App Image 2)"]
        SEC7["<b>Sector 7 (128 KB)</b><br/><code>0x08060000 - 0x0807FFFF</code><br/>Metadata bank 1 (used when bank 0 is full, and vice versa)"]
    end
    SEC0 --- SEC4 --- SEC5 --- SEC6 --- SEC7
```

### Partition Reference Table

| Sector | Memory Range | Size | Allocation | Description |
| :--- | :--- | :--- | :--- | :--- |
| **Sectors 0–3** | `0x08000000 - 0x0800FFFF` | 64 KB | **Bootloader** | Core bootloader runtime, UART driver, parser, CRC engine |
| **Sector 4** | `0x08010000 - 0x0801FFFF` | 64 KB | **Metadata bank 0** | Append-only log of CRC-protected metadata records |
| **Sector 5** | `0x08020000 - 0x0803FFFF` | 128 KB | **Slot A** | Application image slot A (`app_1`) |
| **Sector 6** | `0x08040000 - 0x0805FFFF` | 128 KB | **Slot B** | Application image slot B (`app_2`) |
| **Sector 7** | `0x08060000 - 0x0807FFFF` | 128 KB | **Metadata bank 1** | Second log bank, so one bank can be erased while the other holds the newest record |

### Address Definitions (`flash_if.h`, `metadata_if.h`)

```c
#define METADATA_BANK0_ADDRESS   0x08010000U   /* FLASH_SECTOR_4,  64 KB */
#define METADATA_BANK1_ADDRESS   0x08060000U   /* FLASH_SECTOR_7, 128 KB */

#define SLOT_A_ADDRESS           0x08020000U   /* FLASH_SECTOR_5, 128 KB */
#define SLOT_B_ADDRESS           0x08040000U   /* FLASH_SECTOR_6, 128 KB */
```

---

## 6. Project Structure

The repository is organized cleanly into the bootloader project, the two independent application firmware projects (Slot A and Slot B), and the Python host tooling:

```text
Secure-STM32-A-B-Bootloader-with-UART-Firmware-Updates-and-Watchdog-Rollback/
│
├── Bootloader/
│   └── Bootloader/
│       ├── Core/
│       │   ├── Inc/
│       │   │   ├── boot_jump.h          # Stack pointer & reset handler validation and jump
│       │   │   ├── crc_if.h             # Software IEEE 802.3 CRC32 calculation routines
│       │   │   ├── flash_if.h           # Flash sector erase and word/buffer write drivers
│       │   │   ├── metadata_if.h        # Metadata record + API (shared with both apps)
│       │   │   ├── main.h               # Peripheral mapping and pin definitions
│       │   │   └── stm32f4xx_it.h       # Interrupt handlers
│       │   └── Src/
│       │       ├── boot_jump.c          # Cortex-M jump logic, VTOR switch, de-init
│       │       ├── crc_if.c             # CRC32 flash computation implementation
│       │       ├── flash_if.c           # Low-level HAL flash programming wrappers
│       │       ├── metadata_if.c        # Power-loss-safe metadata log (shared with both apps)
│       │       └── main.c               # Boot decision engine & UART CLI loop
│       ├── Drivers/                     # CMSIS and STM32F4xx HAL drivers
│       ├── Bootloader.ioc               # STM32CubeMX hardware configuration
│       └── STM32F401RETX_FLASH.ld       # Linker script: ORIGIN = 0x08000000, LENGTH = 64K
│
├── app/
│   └── app_1/                           # Slot A Application Project
│       ├── Core/Src/ & Core/Inc/        # Application code (Blinks LED / UART logs)
│       ├── app_1.ioc
│       └── STM32F401RETX_FLASH.ld       # Linker script: ORIGIN = 0x08020000, LENGTH = 128K
│
├── app_2/
│   └── app_2/                           # Slot B Application Project
│       ├── Core/Src/ & Core/Inc/        # Application code (Blinks LED / UART logs)
│       ├── app_2.ioc
│       └── STM32F401RETX_FLASH.ld       # Linker script: ORIGIN = 0x08040000, LENGTH = 128K
│
├── tests/
│   └── host/                            # PC tests of metadata_if.c with a fake flash
│
└── tools/
    ├── uart_update.py                   # Command-line firmware uploader (ACK-paced)
    ├── gui_uploader.py                  # Tkinter desktop GUI for slot monitoring & update
    └── check_shared_files.py            # Checks metadata_if.[ch] are identical in all 3 projects
```

> [!NOTE]
> The bootloader and both applications read and write the same metadata, so `metadata_if.h` / `metadata_if.c` must be **identical** in all three projects. `python tools/check_shared_files.py` checks this.

---

## 7. Linker Script Configuration

Because ARM Cortex-M microcontrollers execute firmware directly in place from internal flash (XIP), each binary image must be linked against the exact base address of its destination flash partition.

### 1. Bootloader Linker (`Bootloader/STM32F401RETX_FLASH.ld`)
```ld
MEMORY
{
  RAM    (xrw) : ORIGIN = 0x20000000, LENGTH = 96K
  FLASH  (rx)  : ORIGIN = 0x08000000, LENGTH = 64K
}
```

### 2. Slot A Application Linker (`app/app_1/STM32F401RETX_FLASH.ld`)
```ld
MEMORY
{
  RAM    (xrw) : ORIGIN = 0x20000000, LENGTH = 96K
  FLASH  (rx)  : ORIGIN = 0x08020000, LENGTH = 128K
}
```

### 3. Slot B Application Linker (`app_2/app_2/STM32F401RETX_FLASH.ld`)
```ld
MEMORY
{
  RAM    (xrw) : ORIGIN = 0x20000000, LENGTH = 96K
  FLASH  (rx)  : ORIGIN = 0x08040000, LENGTH = 128K
}
```

> [!WARNING]
> Flashing a binary compiled for Slot A (`0x08020000`) into Slot B (`0x08040000`) will cause immediate HardFaults upon boot because all absolute function pointers, literal pools, and interrupt vector entries reference Slot A memory addresses. The bootloader pre-boot validator explicitly blocks this condition.

---

## 8. Vector Table Relocation

When an application starts, the Cortex-M4 CPU fetches interrupt service routines (ISRs) from the Vector Table. After the bootloader executes and jumps to the application, the CPU's **Vector Table Offset Register (`SCB->VTOR`)** must point to the application's base address.

In STM32Cube HAL projects, this is configured in `Core/Src/system_stm32f4xx.c`:

### Slot A Configuration (`app_1`)
```c
#define USER_VECT_TAB_ADDRESS
#define VECT_TAB_OFFSET  0x00020000U  /* Base: 0x08000000 + 0x00020000 = 0x08020000 */
```

### Slot B Configuration (`app_2`)
```c
#define USER_VECT_TAB_ADDRESS
#define VECT_TAB_OFFSET  0x00040000U  /* Base: 0x08000000 + 0x00040000 = 0x08040000 */
```

In addition, during the jump sequence in `boot_jump.c`, the bootloader explicitly reconfigures `SCB->VTOR` to the target application slot base address before passing control:

```c
SCB->VTOR = app_address;
```

---

## 9. Metadata System & Slot Lifecycle

The bootloader keeps its persistent state in two flash sectors used as an **append-only log**:

* Every write appends a new 64-byte record with a sequence number one higher than the newest one and a CRC32 over the record (the CRC word is programmed last).
* Readers use the newest record whose CRC is correct. A record half-written during a power cut has a bad CRC and is ignored, so the previous record still wins.
* When a bank is full, the *other* bank is erased and written. The newest record stays intact in the full bank until the new one is complete, so a power cut during an erase loses nothing either.
* With 64-byte records, bank 0 holds 1024 and bank 1 2048 records, so sectors are erased rarely (flash endurance is about 10,000 cycles).

`tests/host/test_metadata.c` exercises this on a PC with injected power cuts.

### Metadata Data Structure (`metadata_if.h`)

```c
typedef struct
{
    uint32_t magic;           /* 0xB00710AD                                         */
    uint32_t version;         /* 2 (version-1 records from older firmware are ignored) */
    uint32_t sequence;        /* increases by one with every write                  */

    uint32_t active_slot;     /* 1 (A) or 2 (B)                                     */

    uint32_t slot_a_state;    /* EMPTY, VALID, PENDING_TEST, BAD                    */
    uint32_t slot_b_state;

    uint32_t slot_a_size;     /* image size in bytes, 0 = unknown (debugger-flashed) */
    uint32_t slot_b_size;

    uint32_t slot_a_crc;      /* CRC32 of the image, checked before every boot      */
    uint32_t slot_b_crc;

    uint32_t boot_attempts;   /* trial boot counter (0 or 1)                        */

    uint32_t reserved[4];

    uint32_t record_crc;      /* CRC32 over all words above                         */
} boot_metadata_t;            /* 64 bytes */
```

### Slot States

| State Macro | Value | Description |
| :--- | :---: | :--- |
| `SLOT_STATE_EMPTY` | `0U` | No valid application binary has been programmed into this slot. |
| `SLOT_STATE_VALID` | `1U` | Trusted firmware image. Has passed CRC32 and successful self-confirmation. |
| `SLOT_STATE_PENDING_TEST` | `2U` | Newly flashed image staged for trial boot. Awaiting self-confirmation. |
| `SLOT_STATE_BAD` | `3U` | Failed its trial boot (no self-confirmation before a reset, e.g. a watchdog reset). Never booted again until overwritten. |

### Slot Lifecycle State Machine

```mermaid
stateDiagram-v2
    [*] --> EMPTY : Factory Default / Erase
    
    VALID --> EMPTY : Marked EMPTY before an update erases the slot
    BAD --> EMPTY : Marked EMPTY before an update erases the slot
    EMPTY --> PENDING_TEST : UART upload, vector table + CRC OK

    state PENDING_TEST {
        [*] --> TrialBoot : Reset / Power Cycle
        TrialBoot --> SelfTest : App Starts & Inits System
    }

    PENDING_TEST --> VALID : App Calls Metadata_MarkSlotValid()
    PENDING_TEST --> BAD : Reset before confirmation (watchdog, crash, power cut)

    VALID --> [*] : Normal Execution
    BAD --> [*] : Locked (Ignored during normal boot)
```

---

## 10. Boot Flow & Decision Logic

Upon MCU reset or power-on, the bootloader initializes basic clock and GPIO peripherals, inspects the user button, evaluates the metadata record, and executes the boot decision algorithm:

```mermaid
flowchart TD
    Start(["MCU Reset / Power-On"]) --> InitHW["Initialize Clock, GPIO, USART2<br/>Print reset cause (e.g. IWDG)"]
    InitHW --> BtnCheck{"User Button (B1 / PC13)<br/>Held Pressed?"}

    BtnCheck -- "Yes (Active LOW)" --> EnterCLI["Enter UART Bootloader Mode<br/>(no watchdog running)"]
    BtnCheck -- "No" --> ReadMeta["Read newest valid metadata record<br/>(both banks)"]

    ReadMeta --> MetaValid{"Valid record found?"}
    MetaValid -- "No" --> TryAB["Try Slot A, then Slot B<br/>(vector table check only)"]

    MetaValid -- "Yes" --> EvaluateActive{"Active Slot State?"}

    EvaluateActive -- "PENDING_TEST" --> CheckAttempts{"boot_attempts == 0?"}
    CheckAttempts -- "Yes (First Trial)" --> SetAttempt["Set boot_attempts = 1"] --> Boot["CRC check -> arm IWDG -> jump"]
    CheckAttempts -- "No (reset before confirmation)" --> DoRollback["Metadata_RollbackFromPending():<br/>pending slot = BAD,<br/>active = other slot if it is VALID"]
    DoRollback --> EvaluateValid{"Active Slot VALID?"}

    EvaluateActive -- "VALID" --> EvaluateValid
    EvaluateActive -- "BAD / EMPTY" --> Fallback
    EvaluateValid -- "Yes" --> Boot
    EvaluateValid -- "No" --> Fallback{"Other Slot VALID?"}
    Boot -- "CRC or vector check fails" --> Fallback
    Fallback -- "Yes" --> Boot2["CRC check -> arm IWDG -> jump to other slot"]
    Fallback -- "No" --> PanicHalt["Blink LD2 (PA5)<br/>'NO VALID APP FOUND'"]
```

### Cortex-M Hardware Jump Implementation (`boot_jump.c`)

When passing execution to an application slot, the bootloader validates the vector table, arms the watchdog and tears down its own hardware state:

```c
void jump_to_address(uint32_t app_address)
{
    uint32_t app_stack = *(volatile uint32_t *)app_address;
    uint32_t app_reset = *(volatile uint32_t *)(app_address + 4U);

    /* 1. MSP must be word-aligned and inside SRAM; the reset handler must be
     *    a Thumb address inside the slot being booted. */
    if (!valid_stack_pointer(app_stack) || !valid_reset_handler(app_reset, app_address))
        return;

    /* 2. Arm the IWDG (~8 s). From here on the application must reload it. */
    watchdog_start();

    /* 3. De-initialize HAL, stop SysTick, disable and clear all NVIC interrupts */
    HAL_DeInit();
    __disable_irq();
    SysTick->CTRL = 0; SysTick->LOAD = 0; SysTick->VAL = 0;
    for (uint32_t i = 0; i < 8; i++) { NVIC->ICER[i] = 0xFFFFFFFF; NVIC->ICPR[i] = 0xFFFFFFFF; }

    /* 4. Relocate the vector table, load the application's MSP and jump */
    SCB->VTOR = app_address;
    __set_MSP(app_stack);
    __enable_irq();
    ((app_entry_t)app_reset)();
}
```

---

## 11. Entering Bootloader Mode

To enter interactive UART command / firmware update mode:

```mermaid
flowchart LR
    Step1["1. Press & Hold<br/>USER Button (B1 / PC13)"] --> Step2["2. Press & Release<br/>RESET Button (B2)"]
    Step2 --> Step3["3. Wait ~1 Second<br/>(Bootloader detects B1 LOW)"]
    Step3 --> Step4["4. Release USER Button (B1)"]
    Step4 --> Step5["5. UART Terminal Displays:<br/><code>BOOTLOADER MODE ACTIVE</code>"]
```

---

## 12. Bootloader Command Interface

When Bootloader Mode is active, USART2 exposes an interactive command-line interface running at **115200 baud (8N1)**:

| Command | Arguments | Description |
| :--- | :--- | :--- |
| `info` | None | Prints the flash map, image check and watchdog settings. |
| `metainfo` | None | Prints the newest metadata record and the slot the next `update` will write. |
| `update` | Stream | Firmware update (4-byte size, 4-byte CRC32, then ACK-paced 128-byte chunks). The target slot is chosen so that a `VALID` fallback image is always kept. |
| `updateb` | Stream | Legacy: always writes Slot B (refused if Slot B holds the only `VALID` image). |
| `jump` | None | Runs the normal boot selection (same as a reset without the button). |
| `metainit` | None | Appends a default record (Slot A active & `VALID`, Slot B `EMPTY`). |
| `recvtest` | 16 bytes | Receives 16 bytes and prints them. |
| `recvfile` | Stream | Tests the ACK-paced transfer without writing flash. |
| `ping` | None | Health check; responds with `pong`. |

### Example CLI Session

```text
BOOTLOADER MODE ACTIVE
Commands: ping, info, metainfo, metainit, recvtest, recvfile, update, updateb, jump
> metainfo
Metadata: VALID (record #12)
Active slot: SLOT_A
Slot A state: VALID
Slot B state: VALID
Slot A size: 9532 bytes, CRC32: 0x1F0C33A2
Slot B size: 9560 bytes, CRC32: 0x8E51D7C4
Boot attempts: 0
Next update target: SLOT_B
```

(Sizes and CRCs are illustrative.)

---

## 13. Firmware Update Protocol

The host waits for an acknowledgement after every chunk, so no byte can be lost while the bootloader is busy programming flash, and every receive in the bootloader has a timeout, so a lost byte ends the update with an error instead of hanging:

```mermaid
sequenceDiagram
    autonumber
    actor Host as Host PC (Python Uploader)
    participant BL as STM32 Bootloader
    participant FL as Internal Flash
    participant MT as Metadata Log

    Host->>BL: "update\r"
    BL-->>Host: "Target update slot: SLOT_B / Send file size as 4 bytes..."
    Host->>BL: 4-byte size (little endian)
    BL-->>Host: "Send expected CRC32 as 4 bytes..."
    Host->>BL: 4-byte CRC32 (little endian)
    BL->>MT: Mark target slot EMPTY
    BL->>FL: Erase target sector
    BL-->>Host: "Receiving and writing firmware..."

    loop every 128-byte chunk (5 s timeout)
        Host->>BL: chunk
        BL->>FL: program chunk
        BL-->>Host: ACK (0x06)  [NAK (0x15) + error text on failure]
    end

    BL->>BL: Check vector table (MSP in SRAM, reset handler in target slot)
    BL->>FL: Read back image, compute CRC32
    alt CRC32 matches
        BL->>MT: target = PENDING_TEST, active, size + CRC stored
        BL-->>Host: "UPDATE PASSED"
    else any check fails
        BL-->>Host: "... UPDATE FAILED" (target slot stays EMPTY)
    end
```

### Choosing the target slot

| Active slot state | Other slot state | `update` writes | Why |
| :--- | :--- | :--- | :--- |
| `VALID` | any | the other slot | the running image stays as fallback |
| not `VALID` | `VALID` | the active slot | keep the only known-good image |
| not `VALID` | not `VALID` | the other slot | no known-good image to protect |

An update is always refused if it would erase the only `VALID` image.

---

## 14. CRC32 Firmware Validation

To detect data corruption caused by transmission errors or flash write failures, the bootloader computes an **IEEE 802.3 CRC32** checksum over the newly flashed memory region and compares it against the expected checksum provided by the host.

### Software CRC32 Implementation (`crc_if.c`)
```c
#define CRC32_POLY 0xEDB88320U

uint32_t CRC32_Calculate_Buffer(const uint8_t *data, uint32_t length)
{
    uint32_t crc = 0xFFFFFFFFU;

    for (uint32_t i = 0; i < length; i++)
    {
        crc ^= data[i];
        for (uint32_t bit = 0; bit < 8; bit++)
        {
            if (crc & 1U)
                crc = (crc >> 1) ^ CRC32_POLY;
            else
                crc = (crc >> 1);
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

uint32_t CRC32_Calculate_Flash(uint32_t flash_address, uint32_t length)
{
    const uint8_t *flash_data = (const uint8_t *)flash_address;
    return CRC32_Calculate_Buffer(flash_data, length);
}
```

### Python Host Equivalency (`tools/gui_uploader.py`)
```python
import binascii

expected_crc = binascii.crc32(firmware_bytes) & 0xFFFFFFFF
```

> [!NOTE]
> If a CRC mismatch occurs, the update is rejected and the target slot stays marked `EMPTY` (it was marked before it was erased). The other slot and the active slot pointer are untouched, so the previous firmware keeps booting.

---

## 15. Pre-Boot Integrity & Vector Sanity Checks

Before accepting newly written firmware **and before every jump**, the bootloader validates the image:

1. **Initial Stack Pointer (word 0):** word-aligned and inside SRAM (`0x20000000` to `0x20018000`).
2. **Reset Handler (word 1):** Thumb address (bit 0 set) inside the slot being written or booted. This rejects an image linked for the other slot.
3. **CRC32 before boot:** if the metadata holds a size and CRC for the slot, the bootloader recomputes the CRC over the flash and refuses to boot on a mismatch (it then tries the other `VALID` slot). Images flashed with the debugger have no stored size (0) and skip this check.

```text
Target address: 0x08040000
Stack pointer: 0x20018000
Reset vector:  0x080402FD
...
SLOT_B: CRC OK (0x8E51D7C4)
Booting SLOT_B (IWDG armed, ~8 s timeout)
```

---

## 16. Application Self-Confirmation Mechanism

When a new image is flashed, the bootloader marks the slot **`PENDING_TEST`** and resets `boot_attempts = 0`. The application must reload the watchdog and confirm itself during startup:

```c
/* The bootloader armed the IWDG before jumping here: reload it regularly. */
static void watchdog_kick(void)
{
    IWDG->KR = 0xAAAAU;
}

/* After the application's own health checks have passed: */
boot_metadata_t metadata;
Metadata_Read(&metadata);

if (metadata.active_slot == BOOT_SLOT_B &&
    metadata.slot_b_state == SLOT_STATE_PENDING_TEST)
{
    Metadata_MarkSlotValid(BOOT_SLOT_B);
}
```

`Metadata_MarkSlotValid()` appends a record that moves the slot from `PENDING_TEST` to `VALID`. The demo applications confirm after a fixed 3 s delay; a real product would confirm only after its self-tests pass.

> [!WARNING]
> Because the bootloader always arms the IWDG, **every application must reload it** (at least every ~5 s, allowing for LSI clock tolerance). An application that never reloads it will be reset about 8 s after it starts.

---

## 17. Automated Watchdog Rollback Flow

If an updated firmware hangs or crashes before confirming itself, the watchdog armed by the bootloader resets the MCU and the bootloader rolls back:

```mermaid
flowchart TD
    subgraph STAGE1["1. Firmware Staging"]
        A1["New firmware written + CRC OK"] --> A2["Slot = PENDING_TEST, active = new slot"]
    end

    subgraph STAGE2["2. Trial Boot"]
        A2 --> B1["Reset -> bootloader sees PENDING_TEST, boot_attempts == 0"]
        B1 --> B2["boot_attempts = 1"]
        B2 --> B3["CRC check -> arm IWDG (~8 s) -> jump"]
        B3 --> B4["Application hangs / crashes before confirming"]
        B4 --> B5["IWDG not reloaded -> MCU reset"]
    end

    subgraph STAGE3["3. Rollback"]
        B5 --> C1["Bootloader prints 'Reset cause: IWDG'"]
        C1 --> C2["PENDING_TEST with boot_attempts == 1"]
        C2 --> C3["Metadata_RollbackFromPending():<br/>slot = BAD, active = previous VALID slot"]
        C3 --> C4["CRC check -> arm IWDG -> boot previous firmware"]
    end
```

Any reset before confirmation counts as a failed trial (watchdog, HardFault followed by a reset, power cut, or pressing RESET).

### Reproducing the rollback

1. Set `#define APP2_SIMULATE_FAULT 1` in `app_2/app_2/Core/Src/main.c` and build `app_2.bin`. This build hangs before confirming and stops reloading the watchdog.
2. With Slot A active and `VALID`, upload it (it goes to Slot B) and reset.
3. Expected console output (abridged):

```text
APP2: SIMULATED FAULT - hanging without confirming or reloading the watchdog
                      (about 8 s later)
BOOTLOADER START
Reset cause: IWDG PIN
The application stopped reloading the watchdog.
Active slot: SLOT_B
Slot B state: PENDING_TEST
Boot attempts: 1
SLOT_B did not confirm itself after its trial boot (crash, hang or watchdog reset).
Rolling back...
Rollback metadata update OK
Active slot: SLOT_A
Slot A state: VALID
Slot B state: BAD
SLOT_A: ...
Booting SLOT_A (IWDG armed, ~8 s timeout)
```

---

## 18. Host Upload Tools (CLI & GUI)

The repository provides two Python host update utilities under `tools/`:

### 1. Tkinter GUI Uploader (`tools/gui_uploader.py`)
Features an intuitive desktop UI designed for easy flashing and real-time telemetry:
* Automatic serial port discovery and baud rate selection.
* **Read Metadata** button: sends `metainfo` and shows the slot the bootloader will write next (`Next update target`), and recommends `app_1.bin` or `app_2.bin` accordingly.
* File size and CRC32 computation, ACK-paced upload with progress.
* Live console showing bootloader output and errors.

```bash
python tools/gui_uploader.py
```

### 2. Command-Line Uploader (`tools/uart_update.py`)
A scriptable uploader for automated tests:

```bash
python tools/uart_update.py COM8 app_2/app_2/Debug/app_2.bin
```

---

## 19. Firmware Selection & Slot Matching

Because each slot has a distinct flash origin, the uploaded binary must be the one linked for the target slot:

| Target slot | Required firmware binary | Linker flash origin |
| :---: | :---: | :---: |
| **Slot A** | `app_1.bin` | `0x08020000` |
| **Slot B** | `app_2.bin` | `0x08040000` |

> [!TIP]
> Run **Read Metadata** first: the GUI then knows the target slot and warns if the selected file does not match. The bootloader rejects an image linked for the wrong slot anyway (reset handler outside the slot).

---

## 20. Verification & Demo Test Cases

### Host-side tests (run on a PC)

`tests/host/test_metadata.c` compiles the real `metadata_if.c` against a fake flash and checks 7,000 writes across bank switches, a power cut after every possible number of programmed words, power cuts during a sector erase, and the slot state machine. See `tests/host/README.md`.

### Hardware test plan

| # | Test Scenario | Action | Expected Result |
| :-: | :--- | :--- | :--- |
| **1** | Normal update A &rarr; B | Upload `app_2.bin` while Slot A is active | Slot B `PENDING_TEST` &rarr; trial boot &rarr; confirms `VALID` |
| **2** | Normal update B &rarr; A | Upload `app_1.bin` while Slot B is active | Slot A `PENDING_TEST` &rarr; trial boot &rarr; confirms `VALID` |
| **3** | Watchdog rollback | Upload `app_2.bin` built with `APP2_SIMULATE_FAULT 1` | IWDG reset after ~8 s &rarr; Slot B `BAD` &rarr; Slot A boots |
| **4** | Corrupted binary | Change one byte of the binary after computing its CRC | `CRC MISMATCH` &rarr; update rejected &rarr; previous firmware keeps booting |
| **5** | Power cut during update | Unplug USB while chunks are being sent | Target slot stays `EMPTY`; previous firmware boots |
| **6** | Wrong-slot binary | Upload `app_1.bin` when Slot B is the target | Rejected: reset vector outside target slot |

Tests 1, 2 and 4 passed on hardware with the previous firmware version. **The current version (watchdog, metadata log, ACK protocol) still has to be re-run on the board.**

---

## 21. Completed Features

- [x] Custom Cortex-M4 bootloader linked at `0x08000000` (64 KB).
- [x] Dual application slots: Slot A (`0x08020000`) and Slot B (`0x08040000`).
- [x] Power-loss-safe metadata: append-only CRC-protected log over sectors 4 and 7.
- [x] Push-button bootloader entry (`PC13` active LOW during reset).
- [x] UART command-line interface at 115200 baud.
- [x] Update target chosen so a `VALID` fallback is always kept.
- [x] ACK-paced transfer with timeouts on every receive.
- [x] CRC32 check on update and before every boot.
- [x] Vector table check (MSP in SRAM, Thumb reset handler inside the slot).
- [x] `PENDING_TEST` trial boot with application self-confirmation (`Metadata_MarkSlotValid`).
- [x] IWDG armed by the bootloader before every jump; rollback after a failed trial.
- [x] Reset-cause reporting (IWDG, power-on, pin, software...).
- [x] Python command-line and Tkinter GUI uploaders.
- [x] Host tests for the metadata log with injected power cuts.

---

## 22. Known Limitations & Future Roadmap

**Known limitations**

* **No authentication:** CRC32 only detects accidental corruption. Anyone with UART access in bootloader mode can install any firmware. The project is "secure" in the sense of fail-safe, not tamper-proof.
* **Bootloader is not protected:** flash write protection / readout protection (RDP) are not configured, so the bootloader itself can be overwritten by an application or a debugger.
* **One trial boot:** a single reset before confirmation (even a manual one) marks the new image `BAD`.
* **Demo confirmation:** the demo apps confirm themselves after a fixed delay rather than after real self-tests.
* **Shared code by copy:** `metadata_if.[ch]` is copied into each project (checked by `tools/check_shared_files.py`).

**Roadmap**

* **Signature verification:** Ed25519 or ECDSA (P-256) image signatures checked before an image is marked `PENDING_TEST` and before boot.
* **Firmware header:** version, build ID, target slot and signature in a fixed header.
* **Anti-rollback:** refuse images older than a stored minimum version.
* **Flash protection:** write-protect the bootloader sectors and enable RDP level 1.
* **Transport extensibility:** CAN, USB DFU or BLE in addition to UART.

---

## 23. Summary

This project implements a fail-safe **A/B bootloader** on the STM32F401RE. Dual-slot staging, vector table checks, CRC32 on update and boot, a single trial boot guarded by the independent watchdog, and a power-loss-safe metadata log together keep a known-good firmware bootable when an update is interrupted, corrupted or crashes before it confirms itself.

---

