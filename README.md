# Secure STM32 Dual-Slot (A/B) Bootloader with UART Updates & Watchdog Rollback

[![MCU](https://img.shields.io/badge/MCU-STM32F401RE-00205B?style=for-the-badge&logo=stmicroelectronics&logoColor=white)](https://www.st.com/en/microcontrollers-microprocessors/stm32f401re.html)
[![Core](https://img.shields.io/badge/Core-ARM%20Cortex--M4%20%40%2084MHz-0091BD?style=for-the-badge&logo=arm&logoColor=white)](https://developer.arm.com/Processors/Cortex-M4)
[![Language](https://img.shields.io/badge/Language-C%20%2F%20Python-00599C?style=for-the-badge&logo=c&logoColor=white)](https://en.wikipedia.org/wiki/C_(programming_language))
[![Interface](https://img.shields.io/badge/Interface-UART%20%40%20115200-orange?style=for-the-badge)](https://en.wikipedia.org/wiki/Universal_asynchronous_receiver-transmitter)
[![Status](https://img.shields.io/badge/Status-Active%20%2F%20Verified-success?style=for-the-badge)](https://github.com/DevanshChaudhary163/Secure-STM32-A-B-Bootloader-with-UART-Firmware-Updates-and-Watchdog-Rollback)

> **A robust, production-grade A/B fail-safe bootloader for ARM Cortex-M microcontrollers featuring UART firmware flashing, CRC32 integrity verification, pre-boot vector table sanity validation, trial-boot staging, and automated hardware watchdog rollback.**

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
- [22. Future Roadmap](#22-future-roadmap)
- [23. Summary](#23-summary)

---

## 1. Project Overview

In mission-critical embedded systems and IoT devices, firmware updates over-the-air (OTA) or over communication buses (UART, CAN, USB) present a major point of failure. If an update is interrupted, corrupted, or contains fatal bugs that prevent normal execution, the device can be bricked.

This project implements an **enterprise-grade Dual-Slot (A/B) Bootloader** on the **STM32 NUCLEO-F401RE**. The bootloader executes on reset and safely mediates execution between two symmetric application slots:

* **Slot A** (`0x08020000` - 128 KB)
* **Slot B** (`0x08040000` - 128 KB)

### Key Architectural Highlights
* **Active / Inactive Dual-Banking:** The device runs from one slot while updates are written exclusively to the inactive slot, eliminating downtime during transfer.
* **Integrity Guard:** End-to-end CRC32 checksum computed directly over flashed bytes prevents flashing corrupt images.
* **Pre-Boot Sanity Checks:** Verifies Initial Stack Pointer (MSP) in SRAM bounds and Reset Handler address inside the target slot partition.
* **Trial-Boot Staging (`PENDING_TEST`):** Newly flashed firmware is executed in a probationary trial state.
* **Self-Confirmation:** The new application must prove healthy operation by writing back to metadata.
* **Automated Watchdog Rollback:** If a buggy application hangs or crashes before confirmation, the hardware Independent Watchdog (IWDG) triggers a reset, and the bootloader automatically marks the slot as `BAD` and rolls back to the previous known-good `VALID` firmware.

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
            META[("Metadata Sector 4<br/><code>0x08010000</code><br/>[State, Size, CRC, Attempts]")]
            SLOT_A["Slot A (Sector 5)<br/><code>0x08020000</code> (128 KB)"]
            SLOT_B["Slot B (Sector 6)<br/><code>0x08040000</code> (128 KB)"]
            TEST_SEC["Test / Logs (Sector 7)<br/><code>0x08060000</code> (128 KB)"]
        end
    end

    CLI -->|USB CDC Serial| VCP
    GUI -->|USB CDC Serial| VCP
    VCP -->|TTL UART| UART
    UART --> BL_CORE
    BL_CORE <-->|Read / Write State| META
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
        SEC4["<b>Sector 4 (64 KB)</b><br/><code>0x08010000 - 0x0801FFFF</code><br/>Boot Metadata Record (Magic: <code>0xB00710AD</code>, Active Slot, Slot States, CRCs)"]
        SEC5["<b>Sector 5 (128 KB)</b><br/><code>0x08020000 - 0x0803FFFF</code><br/>Application Slot A (Active / Inactive App Image 1)"]
        SEC6["<b>Sector 6 (128 KB)</b><br/><code>0x08040000 - 0x0805FFFF</code><br/>Application Slot B (Active / Inactive App Image 2)"]
        SEC7["<b>Sector 7 (128 KB)</b><br/><code>0x08060000 - 0x0807FFFF</code><br/>Diagnostic & Test Sector (Flash Verification / Log Storage)"]
    end
    SEC0 --- SEC4 --- SEC5 --- SEC6 --- SEC7
```

### Partition Reference Table

| Sector | Memory Range | Size | Allocation | Description |
| :--- | :--- | :--- | :--- | :--- |
| **Sectors 0–3** | `0x08000000 - 0x0800FFFF` | 64 KB | **Bootloader** | Core bootloader runtime, UART driver, parser, CRC engine |
| **Sector 4** | `0x08010000 - 0x0801FFFF` | 64 KB | **Metadata** | Persistent state struct, active slot pointer, slot statuses |
| **Sector 5** | `0x08020000 - 0x0803FFFF` | 128 KB | **Slot A** | Application image slot A (`app_1`) |
| **Sector 6** | `0x08040000 - 0x0805FFFF` | 128 KB | **Slot B** | Application image slot B (`app_2`) |
| **Sector 7** | `0x08060000 - 0x0807FFFF` | 128 KB | **Test / Logs** | Flash R/W diagnostic testing and persistent logging |

### Firmware Slot Address Definitions (`flash_if.h`)

```c
#define METADATA_ADDRESS   0x08010000U
#define METADATA_SECTOR    FLASH_SECTOR_4

#define SLOT_A_ADDRESS     0x08020000U
#define SLOT_A_SECTOR      FLASH_SECTOR_5
#define SLOT_A_SIZE        (128U * 1024U)

#define SLOT_B_ADDRESS     0x08040000U
#define SLOT_B_SECTOR      FLASH_SECTOR_6
#define SLOT_B_SIZE        (128U * 1024U)

#define FLASH_TEST_ADDRESS 0x08060000U
#define FLASH_TEST_SECTOR  FLASH_SECTOR_7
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
│       │   │   ├── metadata_if.h        # Metadata struct definition and CRUD operations
│       │   │   ├── main.h               # Peripheral mapping and pin definitions
│       │   │   └── stm32f4xx_it.h       # Interrupt handlers
│       │   └── Src/
│       │       ├── boot_jump.c          # Cortex-M jump logic, VTOR switch, de-init
│       │       ├── crc_if.c             # CRC32 flash computation implementation
│       │       ├── flash_if.c           # Low-level HAL flash programming wrappers
│       │       ├── metadata_if.c        # Sector 4 read/write/rollback logic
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
└── tools/
    ├── uart_update.py                   # Headless Python command-line firmware flasher
    └── gui_uploader.py                  # Tkinter desktop GUI for slot monitoring & update
```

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

The bootloader maintains persistent state in **Flash Sector 4 (`0x08010000`)**. This structure tracks active slots, integrity hashes, and staging trial states.

### Metadata Data Structure (`metadata_if.h`)

```c
typedef struct
{
    uint32_t magic;           /* Magic Number: 0xB00710AD                        */
    uint32_t version;         /* Metadata Structure Version: 1                   */

    uint32_t active_slot;     /* Currently Active Boot Slot: 1 (A) or 2 (B)      */

    uint32_t slot_a_state;    /* Slot A State: EMPTY, VALID, PENDING_TEST, BAD   */
    uint32_t slot_b_state;    /* Slot B State: EMPTY, VALID, PENDING_TEST, BAD   */

    uint32_t slot_a_size;     /* Exact Byte Size of Slot A Binary                */
    uint32_t slot_b_size;     /* Exact Byte Size of Slot B Binary                */

    uint32_t slot_a_crc;      /* Computed CRC32 of Slot A Flash Image            */
    uint32_t slot_b_crc;      /* Computed CRC32 of Slot B Flash Image            */

    uint32_t boot_attempts;   /* Trial Boot Attempt Counter (0 or 1)             */

    uint32_t reserved[5];     /* Reserved for Future Expansion (Version / Auth)  */

} boot_metadata_t;
```

### Slot States

| State Macro | Value | Description |
| :--- | :---: | :--- |
| `SLOT_STATE_EMPTY` | `0U` | No valid application binary has been programmed into this slot. |
| `SLOT_STATE_VALID` | `1U` | Trusted firmware image. Has passed CRC32 and successful self-confirmation. |
| `SLOT_STATE_PENDING_TEST` | `2U` | Newly flashed image staged for trial boot. Awaiting self-confirmation. |
| `SLOT_STATE_BAD` | `3U` | Corrupted image or failed trial boot (watchdog timeout triggered). Locked out. |

### Slot Lifecycle State Machine

```mermaid
stateDiagram-v2
    [*] --> EMPTY : Factory Default / Erase
    
    EMPTY --> PENDING_TEST : UART Firmware Upload (CRC OK)
    VALID --> PENDING_TEST : Inactive Slot Overwritten via UART
    BAD --> PENDING_TEST : Inactive Slot Overwritten via UART

    state PENDING_TEST {
        [*] --> TrialBoot : Reset / Power Cycle
        TrialBoot --> SelfTest : App Starts & Inits System
    }

    PENDING_TEST --> VALID : App Calls Metadata_MarkSlotValid()
    PENDING_TEST --> BAD : Crash / Watchdog Timeout Reset (boot_attempts >= 1)

    VALID --> [*] : Normal Execution
    BAD --> [*] : Locked (Ignored during normal boot)
```

---

## 10. Boot Flow & Decision Logic

Upon MCU reset or power-on, the bootloader initializes basic clock and GPIO peripherals, inspects the user button, evaluates the metadata record, and executes the boot decision algorithm:

```mermaid
flowchart TD
    Start(["MCU Reset / Power-On"]) --> InitHW["Initialize System Clock, GPIO, USART2"]
    InitHW --> BtnCheck{"User Button (B1 / PC13)<br/>Held Pressed?"}
    
    BtnCheck -- "Yes (Active LOW)" --> EnterCLI["Enter UART Bootloader Mode<br/>(Wait for CLI / GUI commands)"]
    BtnCheck -- "No" --> ReadMeta["Read Metadata from Sector 4 (0x08010000)"]
    
    ReadMeta --> MetaValid{"Metadata Valid?<br/>(magic == 0xB00710AD)"}
    MetaValid -- "No" --> InitDefault["Init Default Metadata<br/>Active = Slot A, State = VALID"] --> JumpA["Jump to Slot A (0x08020000)"]
    
    MetaValid -- "Yes" --> EvaluateActive{"Active Slot State?"}
    
    EvaluateActive -- "VALID" --> JumpActive["Jump to Active Slot Application"]
    
    EvaluateActive -- "PENDING_TEST" --> CheckAttempts{"boot_attempts == 0?"}
    CheckAttempts -- "Yes (First Trial)" --> SetAttempt["Set boot_attempts = 1<br/>Write Metadata to Flash"] --> JumpTrial["Jump to Pending Slot Application"]
    CheckAttempts -- "No (Crash / Watchdog Reset)" --> DoRollback["Execute Metadata_RollbackFromPending():<br/>1. Mark Active Slot = BAD<br/>2. Set Active Slot = Alternate Slot<br/>3. Set boot_attempts = 0<br/>4. Save Metadata"] --> CheckRollbackValid{"Alternate Slot<br/>VALID?"}
    
    CheckRollbackValid -- "Yes" --> JumpRollback["Jump to Fallback Valid Slot Application"]
    CheckRollbackValid -- "No" --> PanicHalt["Halt & Blink LD2 (PA5)<br/>'NO VALID APP FOUND'"]
    
    EvaluateActive -- "BAD / EMPTY" --> CheckAlt{"Alternate Slot<br/>VALID?"}
    CheckAlt -- "Yes" --> JumpAlt["Jump to Alternate Valid Slot"]
    CheckAlt -- "No" --> PanicHalt
```

### Cortex-M Hardware Jump Implementation (`boot_jump.c`)

When passing execution to an application slot, the bootloader performs clean hardware teardown:

```c
void jump_to_address(uint32_t app_address)
{
    uint32_t app_stack = *(volatile uint32_t *)app_address;
    uint32_t app_reset = *(volatile uint32_t *)(app_address + 4U);

    /* 1. Sanity check Stack Pointer and Reset Vector */
    if (!valid_stack_pointer(app_stack) || !valid_reset_handler(app_reset))
        return;

    /* 2. De-initialize HAL and peripherals */
    HAL_DeInit();

    /* 3. Disable all interrupts */
    __disable_irq();

    /* 4. Disable SysTick timer and clear pending flag */
    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL  = 0;

    /* 5. Clear all pending NVIC interrupts */
    for (uint32_t i = 0; i < 8; i++) {
        NVIC->ICER[i] = 0xFFFFFFFF;
        NVIC->ICPR[i] = 0xFFFFFFFF;
    }

    /* 6. Relocate Vector Table to Target Application Base */
    SCB->VTOR = app_address;

    /* 7. Set Main Stack Pointer (MSP) */
    __set_MSP(app_stack);

    /* 8. Re-enable interrupts */
    __enable_irq();

    /* 9. Jump to Application Reset Handler */
    app_entry_t app_entry = (app_entry_t)app_reset;
    app_entry();

    while (1); /* Unreachable */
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
| `info` | None | Prints bootloader version, MCU specs, flash memory mapping, and CRC engine status. |
| `metainfo` | None | Dumps current metadata struct (active slot, slot states, binary sizes, CRCs, boot attempts). |
| `update` | Stream | Initiates automatic firmware update into the **inactive slot** (expects 4-byte size + 4-byte CRC). |
| `updateb` | Stream | Legacy update command forcing update targeting Slot B specifically. |
| `jump` | None | Manually jumps to Application Slot A (`0x08020000`). |
| `metainit` | None | Re-initializes Sector 4 metadata to factory defaults (Slot A active & valid). |
| `flashtest` | None | Performs erase, write, and verify test on Sector 7 (`0x08060000`). |
| `recvfile` | Stream | Tests raw UART packet streaming buffer without writing to application slots. |
| `ping` | None | Health check; responds with `pong`. |

### Example CLI Session

```text
BOOTLOADER MODE ACTIVE
Commands: ping, info, metainfo, metainit, flashtest, recvtest, writetest, recvfile, update, updateb, jump
> info
Bootloader: STM32F401RE custom bootloader
Bootloader address: 0x08000000
Bootloader size: 64 KB
Metadata address: 0x08010000
App Slot A address: 0x08020000
App Slot A size: 128 KB
App Slot B address: 0x08040000
App Slot B size: 128 KB
CRC check: ENABLED

> metainfo
Metadata: VALID
Active slot: SLOT_A
Slot A state: VALID
Slot B state: VALID
Slot A size: 14336 bytes
Slot B size: 14336 bytes
Boot attempts: 0
```

---

## 13. Firmware Update Protocol

The update protocol ensures synchronized, reliable binary transfer over UART between the host uploader (Python CLI/GUI) and the target STM32:

```mermaid
sequenceDiagram
    autonumber
    actor Host as Host PC (Python Uploader)
    participant BL as STM32 Bootloader
    participant FL as Internal Flash (STM32)
    participant MT as Metadata Sector 4

    Host->>BL: Command: "update\r"
    BL-->>Host: "Current active slot: SLOT_A\r\nTarget update slot: SLOT_B\r\nSend file size as 4 bytes...\r\n"
    
    Host->>BL: Transmit 4-Byte Size (Little-Endian uint32_t)
    BL-->>Host: "Received file size: 14336 bytes\r\nSend expected CRC32 as 4 bytes...\r\n"
    
    Host->>BL: Transmit 4-Byte CRC32 (Little-Endian uint32_t)
    BL-->>Host: "Expected CRC32: 0x7E3A9102\r\nErasing Slot B...\r\n"
    
    BL->>FL: Erase Target Sector (Sector 6 for Slot B)
    FL-->>BL: Sector Erase OK
    BL-->>Host: "Slot B erase OK\r\nReceiving and writing firmware...\r\n"
    
    loop 128-Byte Chunk Stream
        Host->>BL: Send 128-Byte Binary Packet
        BL->>FL: Write 128-Byte Buffer to Flash
        FL-->>BL: Flash Write OK
        BL-->>Host: "Written X / Total bytes\r\n"
    end

    BL-->>Host: "Firmware write complete\r\n"
    BL->>BL: Sanity Check Vector Table (SP in SRAM & Reset in Slot B)
    
    alt Vector Table Check Fails
        BL-->>Host: "Invalid stack pointer / reset vector. Update rejected.\r\nUPDATE FAILED\r\n"
    else Vector Table Valid
        BL->>FL: Read back entire flashed binary & compute CRC32
        FL-->>BL: Return actual CRC32
        
        alt CRC32 Mismatch
            BL-->>Host: "CRC MISMATCH\r\nUpdate rejected. Metadata not changed.\r\nUPDATE FAILED\r\n"
        else CRC32 Match OK
            BL->>MT: Update Metadata (Slot B = PENDING_TEST, active_slot = SLOT_B, size, CRC)
            MT-->>BL: Flash Write OK
            BL-->>Host: "CRC OK\r\nMetadata update OK\r\nUPDATE PASSED\r\n"
        end
    end
```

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
> If a CRC mismatch occurs, the bootloader completely discards the update and **leaves the metadata unchanged**. The previously active firmware continues to boot normally on next reset.

---

## 15. Pre-Boot Integrity & Vector Sanity Checks

Before accepting newly written firmware or jumping into an application, the bootloader validates the binary's Cortex-M vector table located at the slot's base address:

1. **Initial Stack Pointer (Word 0):** Must point to a valid SRAM address within the STM32F401RE 96 KB boundary (`0x20000000` to `0x20018000`).
2. **Reset Handler Address (Word 1):** Must point within the targeted application slot partition and have the Thumb-mode bit set (odd address / LSB = 1).

```c
static int is_valid_stack_pointer(uint32_t sp)
{
    return (sp >= 0x20000000U) && (sp <= 0x20018000U);
}

static int is_valid_reset_vector_for_slot(uint32_t reset_vector, uint32_t slot_addr, uint32_t slot_size)
{
    return (reset_vector >= slot_addr) && (reset_vector < (slot_addr + slot_size));
}
```

```text
Target slot: SLOT_B
Target address: 0x08040000
First word (MSP):   0x20018000  -> [VALID SRAM]
Reset vector:       0x080402FD  -> [VALID SLOT B]
```

---

## 16. Application Self-Confirmation Mechanism

When a new image is flashed, the bootloader marks the slot state as **`PENDING_TEST`** and resets `boot_attempts = 0`. The application must verify its own health and confirm itself during startup.

### Application Self-Confirmation Code Example
In `main.c` of the application project (`app_1` or `app_2`), call the metadata confirmation API after peripheral initialization:

```c
/* Read current bootloader metadata */
boot_metadata_t metadata;
Metadata_Read(&metadata);

/* Confirm Slot B if running in trial mode */
if (metadata.active_slot == BOOT_SLOT_B &&
    metadata.slot_b_state == SLOT_STATE_PENDING_TEST)
{
    printf("Application healthy. Confirming Slot B as VALID...\r\n");
    Metadata_MarkSlotBValid();
}
```

Once `Metadata_MarkSlot*Valid()` writes to Sector 4, the state transitions from `PENDING_TEST` &rarr; `VALID`, and the firmware is permanently trusted.

---

## 17. Automated Watchdog Rollback Flow

If an updated firmware contains fatal bugs (e.g., memory corruption, infinite loops, bus faults) that prevent it from executing self-confirmation, the **Independent Watchdog (IWDG)** forces an automated rollback:

```mermaid
flowchart TD
    subgraph STAGE1["1. Firmware Staging"]
        A1["New Firmware Flashed to Inactive Slot"] --> A2["Metadata Updated: Slot = PENDING_TEST, Active = New Slot"]
    end

    subgraph STAGE2["2. First Trial Boot"]
        A2 --> B1["MCU Reset -> Bootloader Starts"]
        B1 --> B2["Bootloader detects PENDING_TEST with boot_attempts == 0"]
        B2 --> B3["Bootloader sets boot_attempts = 1 in Metadata"]
        B3 --> B4["Bootloader Jumps to New Application"]
        B4 --> B5["Application Starts & Initializes IWDG Watchdog"]
        B5 --> B6["Application Hangs / Crashes (Fails to confirm)"]
        B6 --> B7["IWDG Watchdog Timer Expires -> Triggers MCU Reset"]
    end

    subgraph STAGE3["3. Automated Recovery"]
        B7 --> C1["MCU Reset -> Bootloader Starts Again"]
        C1 --> C2["Bootloader detects PENDING_TEST with boot_attempts == 1"]
        C2 --> C3["Bootloader Executes Metadata_RollbackFromPending():<br/>• Marks Faulty Slot = BAD<br/>• Switches Active Slot back to Previous VALID Slot<br/>• Resets boot_attempts = 0"]
        C3 --> C4["Bootloader Jumps to Known-Good VALID Application"]
        C4 --> C5["Device Restores Full Normal Operation"]
    end
```

### Rollback Console Telemetry

```text
BOOTLOADER START
No button press detected
Booting selected slot from metadata
Metadata valid
Active slot: SLOT_B
Slot A state: VALID
Slot B state: PENDING_TEST
Boot attempts: 1
Slot B pending test failed. Rolling back...
Rollback metadata update OK
Metadata: VALID
Active slot: SLOT_A
Slot A state: VALID
Slot B state: BAD
Boot attempts: 0
Booting rollback Slot A
```

---

## 18. Host Upload Tools (CLI & GUI)

The repository provides two Python host update utilities under `tools/`:

### 1. Tkinter GUI Uploader (`tools/gui_uploader.py`)
Features an intuitive desktop UI designed for easy flashing and real-time telemetry:
* Automatic serial port discovery and baud rate selection.
* **Read Metadata** button: Queries bootloader, displays active/target slot, and automatically recommends `app_1.bin` or `app_2.bin`.
* Real-time file size inspection and CRC32 computation.
* Live console monitor streaming bootloader feedback and error diagnostics.

```bash
python tools/gui_uploader.py
```

### 2. Headless CLI Uploader (`tools/uart_update.py`)
A lightweight, scriptable command-line flasher suitable for continuous integration (CI/CD) pipelines and automated test harnesses:

```bash
python tools/uart_update.py
```

---

## 19. Firmware Selection & Slot Matching

Because each slot has a distinct flash origin, the host uploader must send the binary compiled for the target inactive slot:

| Current Active Slot | Target Inactive Slot | Required Firmware Binary | Linker Flash Origin |
| :---: | :---: | :---: | :---: |
| **Slot A** (`0x08020000`) | **Slot B** | `app_2.bin` | `0x08040000` |
| **Slot B** (`0x08040000`) | **Slot A** | `app_1.bin` | `0x08020000` |

> [!TIP]
> The GUI uploader automatically inspects the target slot from metadata and highlights the recommended binary to eliminate operator error.

---

## 20. Verification & Demo Test Cases

The bootloader was verified against four rigorous test cases:

```mermaid
flowchart TD
    subgraph TESTS["Bootloader Verification Matrix"]
        T1["<b>Test 1: Slot A -> Slot B Update</b><br/>Upload app_2.bin | CRC OK | Boots Slot B | Confirms VALID"]
        T2["<b>Test 2: Slot B -> Slot A Update</b><br/>Upload app_1.bin | CRC OK | Boots Slot A | Confirms VALID"]
        T3["<b>Test 3: Faulty Firmware Rollback</b><br/>Upload buggy app | Hangs before confirmation | IWDG Reset | Rollback to Slot A"]
        T4["<b>Test 4: Corrupted Binary Rejection</b><br/>Corrupt 1 byte | CRC Mismatch | Flash Rejected | Metadata Unchanged"]
    end
```

### Test Case Results Summary

| # | Test Scenario | Input / Action | Observed Result | Status |
| :-: | :--- | :--- | :--- | :-: |
| **1** | Normal Update: Slot A &rarr; B | Upload `app_2.bin` while Slot A is active | Slot B programmed &rarr; `PENDING_TEST` &rarr; Boots Slot B &rarr; Marked `VALID` | **PASSED** |
| **2** | Normal Update: Slot B &rarr; A | Upload `app_1.bin` while Slot B is active | Slot A programmed &rarr; `PENDING_TEST` &rarr; Boots Slot A &rarr; Marked `VALID` | **PASSED** |
| **3** | Fault Injection & Watchdog Rollback | Upload buggy firmware that hangs in a loop | Trial boots &rarr; IWDG reset fires &rarr; Bootloader detects `boot_attempts=1` &rarr; Marks `BAD` &rarr; Boots Slot A | **PASSED** |
| **4** | Corrupted Binary Rejection | Invert single byte in binary after CRC generation | Bootloader detects `CRC MISMATCH` &rarr; Rejects update &rarr; Keeps previous metadata | **PASSED** |

---

## 21. Completed Features

- [x] Custom Cortex-M4 Bootloader linked at `0x08000000` (64 KB).
- [x] Dual symmetric application slots: Slot A (`0x08020000`) and Slot B (`0x08040000`).
- [x] Dedicated persistent Flash metadata storage in Sector 4 (`0x08010000`).
- [x] Hardware push-button bootloader entry (`PC13` active LOW during reset).
- [x] Interactive UART command-line interface running at 115200 baud.
- [x] Automatic inactive slot targeting during firmware updates.
- [x] Low-level flash sector erase and buffer programming drivers.
- [x] End-to-end IEEE 802.3 CRC32 firmware integrity verification.
- [x] Vector Table pre-boot sanity check (MSP in SRAM & Reset vector within slot).
- [x] `PENDING_TEST` probationary trial boot staging.
- [x] Application self-confirmation API (`Metadata_MarkSlot*Valid`).
- [x] Automated Hardware Watchdog (IWDG) rollback upon trial boot failure.
- [x] Python terminal flasher (`tools/uart_update.py`).
- [x] Python Tkinter GUI flasher with slot recommendation and telemetry (`tools/gui_uploader.py`).

---

## 22. Future Roadmap

Planned enhancements for future revisions:

* **Cryptographic Signature Verification:** Asymmetric ECDSA (secp256r1) or Ed25519 image signatures to prevent unauthorized firmware execution.
* **Encrypted Firmware Delivery:** AES-128/256-GCM encrypted binary stream decrypted on-the-fly during flash write.
* **Firmware Header Structure:** Standardized 64-byte binary header containing semantic version numbers, build timestamp, target hardware ID, and signature.
* **Anti-Rollback Security:** Monotonic hardware counters to block downgrades to vulnerable firmware versions.
* **Redundant Metadata Mirroring:** Dual-sector metadata mirroring (ping-pong sectors) with power-loss fault tolerance.
* **Transport Extensibility:** Modular transport layer supporting CAN bus, USB DFU, and BLE update streams.

---

## 23. Summary

This project implements a complete, robust, and industry-aligned **Fail-Safe A/B Bootloader** on the STM32F401RE microcontroller. By combining dual-bank flash staging, pre-boot vector validation, CRC32 checksumming, trial execution, and automated watchdog recovery, the system guarantees uninterrupted device availability even in the face of communication drops or flawed firmware releases.

---
