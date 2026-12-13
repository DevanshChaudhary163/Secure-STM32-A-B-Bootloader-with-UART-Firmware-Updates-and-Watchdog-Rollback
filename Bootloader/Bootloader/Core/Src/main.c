/* USER CODE BEGIN Header */
/**
  ******************************************************************************
  * @file           : main.c
  * @brief          : A/B bootloader: UART updates, CRC32 checks, IWDG trial boot and rollback
  ******************************************************************************
  */
/* USER CODE END Header */

/* Includes ------------------------------------------------------------------*/
#include "main.h"
#include <stdio.h>
#include <string.h>
#include "boot_jump.h"
#include "flash_if.h"
#include "metadata_if.h"
#include "crc_if.h"

/* Private variables ---------------------------------------------------------*/
UART_HandleTypeDef huart2;

/* Private function prototypes -----------------------------------------------*/
void SystemClock_Config(void);
static void MX_GPIO_Init(void);
static void MX_USART2_UART_Init(void);

/* USER CODE BEGIN 0 */

/*
 * UART update protocol
 * --------------------
 *   Host -> "update\r"
 *   BL   -> "Send file size as 4 bytes..."       Host -> uint32 little endian
 *   BL   -> "Send expected CRC32 as 4 bytes..."  Host -> uint32 little endian
 *   BL   -> marks the target slot EMPTY, erases it,
 *           then "Receiving and writing firmware..."
 *   Then for every chunk of up to UPDATE_CHUNK_SIZE bytes:
 *     Host -> chunk
 *     BL   -> programs it into flash, then sends ACK (0x06)
 *   On any error the bootloader sends NAK (0x15) and an error text.
 *
 * The host waits for the ACK before it sends the next chunk, so bytes can
 * never be lost while the bootloader is busy programming flash. Every receive
 * has a timeout, so a dropped byte ends the update instead of hanging forever.
 */
#define UPDATE_CHUNK_SIZE        128U
#define UART_ACK                 0x06U
#define UART_NAK                 0x15U
#define UART_HEADER_TIMEOUT_MS   10000U
#define UART_CHUNK_TIMEOUT_MS    5000U

int __io_putchar(int ch)
{
    HAL_UART_Transmit(&huart2, (uint8_t *)&ch, 1, HAL_MAX_DELAY);
    return ch;
}

static uint8_t is_user_button_pressed(void)
{
    return HAL_GPIO_ReadPin(GPIOC, GPIO_PIN_13) == GPIO_PIN_RESET;
}

static uint32_t read_u32_le(const uint8_t *bytes)
{
    return  ((uint32_t)bytes[0]) |
            ((uint32_t)bytes[1] << 8) |
            ((uint32_t)bytes[2] << 16) |
            ((uint32_t)bytes[3] << 24);
}

static void uart_send_byte(uint8_t value)
{
    HAL_UART_Transmit(&huart2, &value, 1, HAL_MAX_DELAY);
}

static void uart_discard_pending_rx(void)
{
    /* Drop a stale byte and clear an overrun before a binary transfer. */
    __HAL_UART_CLEAR_OREFLAG(&huart2);

    while (__HAL_UART_GET_FLAG(&huart2, UART_FLAG_RXNE))
    {
        (void)huart2.Instance->DR;
    }
}

static uint8_t is_valid_stack_pointer(uint32_t sp)
{
    return (sp >= 0x20000000U && sp <= 0x20018000U && (sp & 0x3U) == 0U);
}

static uint8_t is_valid_reset_vector_for_slot(uint32_t reset_vector,
                                              uint32_t slot_address,
                                              uint32_t slot_size)
{
    return ((reset_vector & 1U) != 0U) &&     /* Thumb bit */
           (reset_vector >= slot_address) &&
           (reset_vector < (slot_address + slot_size));
}

static uint32_t slot_address(uint32_t slot)
{
    return (slot == BOOT_SLOT_A) ? SLOT_A_ADDRESS : SLOT_B_ADDRESS;
}

static uint32_t slot_size(uint32_t slot)
{
    return (slot == BOOT_SLOT_A) ? SLOT_A_SIZE : SLOT_B_SIZE;
}

static void print_reset_cause(void)
{
    uint32_t csr = RCC->CSR;

    printf("Reset cause:");

    if (csr & RCC_CSR_IWDGRSTF)  printf(" IWDG");
    if (csr & RCC_CSR_WWDGRSTF)  printf(" WWDG");
    if (csr & RCC_CSR_SFTRSTF)   printf(" SOFTWARE");
    if (csr & RCC_CSR_PORRSTF)   printf(" POWER-ON");
    else if (csr & RCC_CSR_BORRSTF) printf(" BROWN-OUT");
    if (csr & RCC_CSR_PINRSTF)   printf(" PIN");
    if (csr & RCC_CSR_LPWRRSTF)  printf(" LOW-POWER");

    printf("\r\n");

    if (csr & RCC_CSR_IWDGRSTF)
    {
        printf("The application stopped reloading the watchdog.\r\n");
    }

    RCC->CSR |= RCC_CSR_RMVF;   /* clear the flags for the next reset */
}

/*
 * Which slot an "update" writes to:
 *  - active slot VALID           -> the other slot (the running image stays as fallback)
 *  - active slot not VALID, but
 *    the other slot VALID        -> the active slot (keep the known-good one)
 *  - neither VALID               -> the other slot
 */
static uint32_t choose_update_target(const boot_metadata_t *metadata)
{
    uint32_t active = metadata->active_slot;
    uint32_t other = Metadata_OtherSlot(active);

    if (Metadata_GetSlotState(metadata, active) == SLOT_STATE_VALID)
    {
        return other;
    }

    if (Metadata_GetSlotState(metadata, other) == SLOT_STATE_VALID)
    {
        return active;
    }

    return other;
}

static void print_metadata(void)
{
    boot_metadata_t metadata;

    Metadata_Read(&metadata);

    if (!Metadata_IsValid(&metadata))
    {
        printf("Metadata: INVALID / EMPTY\r\n");
        return;
    }

    printf("Metadata: VALID (record #%lu)\r\n", metadata.sequence);
    printf("Active slot: %s\r\n", Metadata_SlotName(metadata.active_slot));
    printf("Slot A state: %s\r\n", Metadata_StateName(metadata.slot_a_state));
    printf("Slot B state: %s\r\n", Metadata_StateName(metadata.slot_b_state));
    printf("Slot A size: %lu bytes, CRC32: 0x%08lX\r\n", metadata.slot_a_size, metadata.slot_a_crc);
    printf("Slot B size: %lu bytes, CRC32: 0x%08lX\r\n", metadata.slot_b_size, metadata.slot_b_crc);
    printf("Boot attempts: %lu\r\n", metadata.boot_attempts);
}

static void handle_update_command(uint8_t fixed_slot_mode, uint32_t fixed_slot)
{
    boot_metadata_t metadata;

    uint8_t header[4];
    uint8_t buffer[UPDATE_CHUNK_SIZE];

    uint32_t file_size = 0;
    uint32_t expected_crc = 0;
    uint32_t actual_crc = 0;
    uint32_t received = 0;

    uint32_t target_slot;
    uint32_t other_slot;
    uint32_t target_address;
    uint32_t target_size;

    uint32_t first_word;
    uint32_t reset_vector;

    Metadata_Read(&metadata);

    if (!Metadata_IsValid(&metadata))
    {
        printf("Metadata invalid. Initializing default metadata...\r\n");

        if (Metadata_InitDefault() != HAL_OK)
        {
            printf("Metadata init failed\r\nUPDATE FAILED\r\n");
            return;
        }

        Metadata_Read(&metadata);
    }

    printf("Current active slot: %s\r\n", Metadata_SlotName(metadata.active_slot));

    target_slot = fixed_slot_mode ? fixed_slot : choose_update_target(&metadata);
    other_slot = Metadata_OtherSlot(target_slot);
    target_address = slot_address(target_slot);
    target_size = slot_size(target_slot);

    printf("Target update slot: %s\r\n", Metadata_SlotName(target_slot));

    if (Metadata_GetSlotState(&metadata, target_slot) == SLOT_STATE_VALID &&
        Metadata_GetSlotState(&metadata, other_slot) != SLOT_STATE_VALID)
    {
        printf("Refusing to overwrite %s: it holds the only VALID firmware.\r\n",
               Metadata_SlotName(target_slot));
        printf("Update rejected.\r\nUPDATE FAILED\r\n");
        return;
    }

    uart_discard_pending_rx();

    printf("Send file size as 4 bytes...\r\n");

    if (HAL_UART_Receive(&huart2, header, 4, UART_HEADER_TIMEOUT_MS) != HAL_OK)
    {
        printf("Failed to receive file size (timeout)\r\nUPDATE FAILED\r\n");
        return;
    }

    file_size = read_u32_le(header);
    printf("Received file size: %lu bytes\r\n", file_size);

    if (file_size < 8U || file_size > target_size)
    {
        printf("Invalid file size\r\nUPDATE FAILED\r\n");
        return;
    }

    printf("Send expected CRC32 as 4 bytes...\r\n");

    if (HAL_UART_Receive(&huart2, header, 4, UART_HEADER_TIMEOUT_MS) != HAL_OK)
    {
        printf("Failed to receive CRC32 (timeout)\r\nUPDATE FAILED\r\n");
        return;
    }

    expected_crc = read_u32_le(header);
    printf("Expected CRC32: 0x%08lX\r\n", expected_crc);

    /* Invalidate the slot in metadata BEFORE erasing it. */
    if (Metadata_MarkSlotEmpty(target_slot) != HAL_OK)
    {
        printf("Metadata update FAILED\r\nUPDATE FAILED\r\n");
        return;
    }

    printf("Erasing %s...\r\n", Metadata_SlotName(target_slot));

    if (((target_slot == BOOT_SLOT_A) ? Flash_Erase_Slot_A() : Flash_Erase_Slot_B()) != HAL_OK)
    {
        printf("Erase failed\r\nUPDATE FAILED\r\n");
        return;
    }

    printf("Erase OK\r\n");
    printf("Receiving and writing firmware...\r\n");

    while (received < file_size)
    {
        uint32_t chunk_size = file_size - received;

        if (chunk_size > sizeof(buffer))
        {
            chunk_size = sizeof(buffer);
        }

        if (HAL_UART_Receive(&huart2, buffer, chunk_size, UART_CHUNK_TIMEOUT_MS) != HAL_OK)
        {
            uart_send_byte(UART_NAK);
            printf("\r\nUART receive failed or timed out after %lu bytes\r\nUPDATE FAILED\r\n", received);
            return;
        }

        if (Flash_Write_Buffer(target_address + received, buffer, chunk_size) != HAL_OK)
        {
            uart_send_byte(UART_NAK);
            printf("\r\nFlash write failed at 0x%08lX\r\nUPDATE FAILED\r\n", target_address + received);
            return;
        }

        received += chunk_size;

        if ((received % 8192U) == 0U || received == file_size)
        {
            printf("Written %lu / %lu bytes\r\n", received, file_size);
        }

        uart_send_byte(UART_ACK);
    }

    printf("Firmware write complete\r\n");

    first_word = *(volatile uint32_t *)target_address;
    reset_vector = *(volatile uint32_t *)(target_address + 4U);

    printf("Target address: 0x%08lX\r\n", target_address);
    printf("Stack pointer: 0x%08lX\r\n", first_word);
    printf("Reset vector:  0x%08lX\r\n", reset_vector);

    if (!is_valid_stack_pointer(first_word))
    {
        printf("Invalid stack pointer. Update rejected.\r\nUPDATE FAILED\r\n");
        return;
    }

    if (!is_valid_reset_vector_for_slot(reset_vector, target_address, target_size))
    {
        printf("Invalid reset vector for target slot (image built for the other slot?). Update rejected.\r\n");
        printf("UPDATE FAILED\r\n");
        return;
    }

    printf("Calculating CRC from flash...\r\n");

    actual_crc = CRC32_Calculate_Flash(target_address, file_size);

    printf("Actual CRC32:   0x%08lX\r\n", actual_crc);
    printf("Expected CRC32: 0x%08lX\r\n", expected_crc);

    if (actual_crc != expected_crc)
    {
        printf("CRC MISMATCH\r\nUpdate rejected.\r\nUPDATE FAILED\r\n");
        return;
    }

    printf("CRC OK\r\n");
    printf("Updating metadata: %s = PENDING_TEST, active\r\n", Metadata_SlotName(target_slot));

    if (Metadata_MarkSlotPending(target_slot, file_size, expected_crc) != HAL_OK)
    {
        printf("Metadata update FAILED\r\nUPDATE FAILED\r\n");
        return;
    }

    print_metadata();
    printf("UPDATE PASSED\r\n");
}

static void handle_recvfile_command(void)
{
    uint8_t header[4];
    uint8_t buffer[UPDATE_CHUNK_SIZE];
    uint32_t file_size;
    uint32_t received = 0;

    uart_discard_pending_rx();

    printf("Send file size as 4 bytes...\r\n");

    if (HAL_UART_Receive(&huart2, header, 4, UART_HEADER_TIMEOUT_MS) != HAL_OK)
    {
        printf("Failed to receive file size\r\n");
        return;
    }

    file_size = read_u32_le(header);
    printf("Received file size: %lu bytes\r\n", file_size);

    if (file_size == 0U || file_size > SLOT_A_SIZE)
    {
        printf("Invalid file size\r\n");
        return;
    }

    printf("Receiving file...\r\n");

    while (received < file_size)
    {
        uint32_t chunk_size = file_size - received;

        if (chunk_size > sizeof(buffer))
        {
            chunk_size = sizeof(buffer);
        }

        if (HAL_UART_Receive(&huart2, buffer, chunk_size, UART_CHUNK_TIMEOUT_MS) != HAL_OK)
        {
            uart_send_byte(UART_NAK);
            printf("\r\nFile receive test FAILED after %lu bytes\r\n", received);
            return;
        }

        received += chunk_size;
        uart_send_byte(UART_ACK);
    }

    printf("File receive test PASSED (%lu bytes)\r\n", received);
}

/* Checks the stored CRC of a slot. Returns 1 if the image may be booted. */
static uint8_t slot_image_ok(uint32_t slot, const boot_metadata_t *metadata)
{
    uint32_t size = (slot == BOOT_SLOT_A) ? metadata->slot_a_size : metadata->slot_b_size;
    uint32_t crc = (slot == BOOT_SLOT_A) ? metadata->slot_a_crc : metadata->slot_b_crc;
    uint32_t actual;

    if (size == 0U)
    {
        printf("%s: no stored size/CRC (flashed with debugger?), skipping CRC check\r\n",
               Metadata_SlotName(slot));
        return 1;
    }

    if (size > slot_size(slot))
    {
        printf("%s: stored size %lu is too large\r\n", Metadata_SlotName(slot), size);
        return 0;
    }

    actual = CRC32_Calculate_Flash(slot_address(slot), size);

    if (actual != crc)
    {
        printf("%s: CRC MISMATCH (stored 0x%08lX, flash 0x%08lX) - not booting it\r\n",
               Metadata_SlotName(slot), crc, actual);
        return 0;
    }

    printf("%s: CRC OK (0x%08lX)\r\n", Metadata_SlotName(slot), actual);
    return 1;
}

/* Verifies the slot and jumps to it. Only returns if the slot is not bootable. */
static void try_boot_slot(uint32_t slot, const boot_metadata_t *metadata)
{
    if (!slot_image_ok(slot, metadata))
    {
        return;
    }

    printf("Booting %s (IWDG armed, ~8 s timeout)\r\n", Metadata_SlotName(slot));
    HAL_Delay(50);   /* let the UART finish */

    jump_to_address(slot_address(slot));

    printf("%s jump failed (invalid vector table)\r\n", Metadata_SlotName(slot));
}

static void boot_selected_slot(void)
{
    boot_metadata_t metadata;
    uint32_t active;
    uint32_t other;

    Metadata_Read(&metadata);

    if (!Metadata_IsValid(&metadata))
    {
        printf("Metadata invalid or empty: trying Slot A, then Slot B\r\n");

        memset(&metadata, 0, sizeof(metadata));   /* sizes 0 -> no CRC check */
        try_boot_slot(BOOT_SLOT_A, &metadata);
        try_boot_slot(BOOT_SLOT_B, &metadata);
        return;
    }

    print_metadata();

    active = metadata.active_slot;

    if (Metadata_GetSlotState(&metadata, active) == SLOT_STATE_PENDING_TEST)
    {
        if (metadata.boot_attempts == 0U)
        {
            printf("%s is PENDING_TEST. Trial boot: setting boot_attempts = 1\r\n",
                   Metadata_SlotName(active));

            if (Metadata_SetBootAttempts(1) == HAL_OK)
            {
                try_boot_slot(active, &metadata);
                printf("Trial image could not be started.\r\n");
            }
            else
            {
                printf("Could not record the trial boot; not starting the image.\r\n");
            }
        }
        else
        {
            printf("%s did not confirm itself after its trial boot "
                   "(crash, hang or watchdog reset).\r\n", Metadata_SlotName(active));
        }

        printf("Rolling back...\r\n");

        if (Metadata_RollbackFromPending() == HAL_OK)
        {
            printf("Rollback metadata update OK\r\n");
        }
        else
        {
            printf("Rollback metadata update FAILED\r\n");
        }

        Metadata_Read(&metadata);
        print_metadata();

        if (!Metadata_IsValid(&metadata))
        {
            return;
        }

        active = metadata.active_slot;
    }

    if (Metadata_GetSlotState(&metadata, active) == SLOT_STATE_VALID)
    {
        try_boot_slot(active, &metadata);
    }

    other = Metadata_OtherSlot(active);

    if (Metadata_GetSlotState(&metadata, other) == SLOT_STATE_VALID)
    {
        printf("Trying fallback %s\r\n", Metadata_SlotName(other));
        try_boot_slot(other, &metadata);
    }
}

static void bootloader_uart_command_loop(void)
{
    uint8_t rx;
    char cmd[32];
    uint32_t index = 0;

    printf("BOOTLOADER MODE ACTIVE\r\n");
    printf("Commands: ping, info, metainfo, metainit, recvtest, recvfile, update, updateb, jump\r\n");
    printf("> ");

    memset(cmd, 0, sizeof(cmd));

    while (1)
    {
        if (HAL_UART_Receive(&huart2, &rx, 1, HAL_MAX_DELAY) != HAL_OK)
        {
            __HAL_UART_CLEAR_OREFLAG(&huart2);
            continue;
        }

        HAL_UART_Transmit(&huart2, &rx, 1, HAL_MAX_DELAY);

        if (rx == '\r' || rx == '\n')
        {
            cmd[index] = '\0';
            printf("\r\n");

            if (strcmp(cmd, "ping") == 0)
            {
                printf("pong\r\n");
            }
            else if (strcmp(cmd, "info") == 0)
            {
                printf("Bootloader: STM32F401RE A/B bootloader\r\n");
                printf("Bootloader:        0x08000000  64 KB (sectors 0-3)\r\n");
                printf("Metadata bank 0:   0x08010000  64 KB (sector 4)\r\n");
                printf("App Slot A:        0x08020000 128 KB (sector 5)\r\n");
                printf("App Slot B:        0x08040000 128 KB (sector 6)\r\n");
                printf("Metadata bank 1:   0x08060000 128 KB (sector 7)\r\n");
                printf("Image check: CRC32 on update and before every boot\r\n");
                printf("Watchdog: IWDG armed before every jump, ~8 s\r\n");
            }
            else if (strcmp(cmd, "metainfo") == 0)
            {
                boot_metadata_t metadata;

                print_metadata();
                Metadata_Read(&metadata);

                if (Metadata_IsValid(&metadata))
                {
                    printf("Next update target: %s\r\n",
                           Metadata_SlotName(choose_update_target(&metadata)));
                }
            }
            else if (strcmp(cmd, "metainit") == 0)
            {
                printf("Initializing default metadata...\r\n");

                if (Metadata_InitDefault() == HAL_OK)
                {
                    printf("Metadata init OK\r\n");
                    print_metadata();
                }
                else
                {
                    printf("Metadata init FAILED\r\n");
                }
            }
            else if (strcmp(cmd, "recvtest") == 0)
            {
                uint8_t buffer[16];

                printf("Send 16 bytes now...\r\n");

                if (HAL_UART_Receive(&huart2, buffer, 16, UART_HEADER_TIMEOUT_MS) == HAL_OK)
                {
                    printf("\r\nReceived 16 bytes\r\nData:\r\n");

                    for (int i = 0; i < 16; i++)
                    {
                        printf("%02X ", buffer[i]);
                    }

                    printf("\r\nReceive test PASSED\r\n");
                }
                else
                {
                    printf("\r\nReceive test FAILED\r\n");
                }
            }
            else if (strcmp(cmd, "recvfile") == 0)
            {
                handle_recvfile_command();
            }
            else if (strcmp(cmd, "update") == 0)
            {
                handle_update_command(0, 0);
            }
            else if (strcmp(cmd, "updateb") == 0)
            {
                /* Legacy: always writes Slot B (still refuses to erase the only VALID image). */
                handle_update_command(1, BOOT_SLOT_B);
            }
            else if (strcmp(cmd, "jump") == 0)
            {
                printf("Running normal boot selection...\r\n");
                boot_selected_slot();
                printf("No bootable slot\r\n");
            }
            else if (index > 0U)
            {
                printf("Unknown command: %s\r\n", cmd);
            }

            index = 0;
            memset(cmd, 0, sizeof(cmd));
            printf("> ");
        }
        else if (rx == '\b' || rx == 127)
        {
            if (index > 0U)
            {
                index--;
                cmd[index] = '\0';
                printf(" \b");
            }
        }
        else
        {
            if (index < sizeof(cmd) - 1U)
            {
                cmd[index++] = (char)rx;
            }
            else
            {
                index = 0;
                memset(cmd, 0, sizeof(cmd));
                printf("\r\nCommand too long\r\n> ");
            }
        }
    }
}

/* USER CODE END 0 */

int main(void)
{
  HAL_Init();

  SystemClock_Config();

  MX_GPIO_Init();
  MX_USART2_UART_Init();

  /* USER CODE BEGIN 2 */

  HAL_Delay(500);

  printf("\r\nBOOTLOADER START\r\n");

  print_reset_cause();

  if (is_user_button_pressed())
  {
      printf("User button pressed during reset\r\n");
      printf("Entering UART bootloader mode\r\n");
      bootloader_uart_command_loop();
  }
  else
  {
      printf("No button press detected\r\n");
      printf("Booting selected slot from metadata\r\n");

      HAL_Delay(500);

      boot_selected_slot();

      printf("BOOT SELECT FAILED\r\n");
  }

  /* USER CODE END 2 */

  while (1)
  {
      HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
      printf("NO VALID APP FOUND\r\n");
      HAL_Delay(1000);
  }
}

/**
  * @brief System Clock Configuration
  * @retval None
  */
void SystemClock_Config(void)
{
  RCC_OscInitTypeDef RCC_OscInitStruct = {0};
  RCC_ClkInitTypeDef RCC_ClkInitStruct = {0};

  __HAL_RCC_PWR_CLK_ENABLE();
  __HAL_PWR_VOLTAGESCALING_CONFIG(PWR_REGULATOR_VOLTAGE_SCALE2);

  RCC_OscInitStruct.OscillatorType = RCC_OSCILLATORTYPE_HSI;
  RCC_OscInitStruct.HSIState = RCC_HSI_ON;
  RCC_OscInitStruct.HSICalibrationValue = RCC_HSICALIBRATION_DEFAULT;
  RCC_OscInitStruct.PLL.PLLState = RCC_PLL_ON;
  RCC_OscInitStruct.PLL.PLLSource = RCC_PLLSOURCE_HSI;
  RCC_OscInitStruct.PLL.PLLM = 16;
  RCC_OscInitStruct.PLL.PLLN = 336;
  RCC_OscInitStruct.PLL.PLLP = RCC_PLLP_DIV4;
  RCC_OscInitStruct.PLL.PLLQ = 7;

  if (HAL_RCC_OscConfig(&RCC_OscInitStruct) != HAL_OK)
  {
    Error_Handler();
  }

  RCC_ClkInitStruct.ClockType = RCC_CLOCKTYPE_HCLK |
                                RCC_CLOCKTYPE_SYSCLK |
                                RCC_CLOCKTYPE_PCLK1 |
                                RCC_CLOCKTYPE_PCLK2;

  RCC_ClkInitStruct.SYSCLKSource = RCC_SYSCLKSOURCE_PLLCLK;
  RCC_ClkInitStruct.AHBCLKDivider = RCC_SYSCLK_DIV1;
  RCC_ClkInitStruct.APB1CLKDivider = RCC_HCLK_DIV2;
  RCC_ClkInitStruct.APB2CLKDivider = RCC_HCLK_DIV1;

  if (HAL_RCC_ClockConfig(&RCC_ClkInitStruct, FLASH_LATENCY_2) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_USART2_UART_Init(void)
{
  huart2.Instance = USART2;
  huart2.Init.BaudRate = 115200;
  huart2.Init.WordLength = UART_WORDLENGTH_8B;
  huart2.Init.StopBits = UART_STOPBITS_1;
  huart2.Init.Parity = UART_PARITY_NONE;
  huart2.Init.Mode = UART_MODE_TX_RX;
  huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
  huart2.Init.OverSampling = UART_OVERSAMPLING_16;

  if (HAL_UART_Init(&huart2) != HAL_OK)
  {
    Error_Handler();
  }
}

static void MX_GPIO_Init(void)
{
  GPIO_InitTypeDef GPIO_InitStruct = {0};

  __HAL_RCC_GPIOC_CLK_ENABLE();
  __HAL_RCC_GPIOH_CLK_ENABLE();
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();

  HAL_GPIO_WritePin(LD2_GPIO_Port, LD2_Pin, GPIO_PIN_RESET);

  GPIO_InitStruct.Pin = GPIO_PIN_13;
  GPIO_InitStruct.Mode = GPIO_MODE_INPUT;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  HAL_GPIO_Init(GPIOC, &GPIO_InitStruct);

  GPIO_InitStruct.Pin = LD2_Pin;
  GPIO_InitStruct.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStruct.Pull = GPIO_NOPULL;
  GPIO_InitStruct.Speed = GPIO_SPEED_FREQ_LOW;
  HAL_GPIO_Init(LD2_GPIO_Port, &GPIO_InitStruct);
}

void Error_Handler(void)
{
  __disable_irq();

  while (1)
  {
      HAL_GPIO_TogglePin(GPIOA, GPIO_PIN_5);
      HAL_Delay(100);
  }
}

#ifdef USE_FULL_ASSERT
void assert_failed(uint8_t *file, uint32_t line)
{
}
#endif
