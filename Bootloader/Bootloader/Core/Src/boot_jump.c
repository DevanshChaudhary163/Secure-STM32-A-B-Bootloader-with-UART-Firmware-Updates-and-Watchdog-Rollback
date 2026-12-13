#include "boot_jump.h"

#define SRAM_START_ADDR  0x20000000U
#define SRAM_END_ADDR    0x20018000U   // STM32F401RE has 96 KB SRAM

typedef void (*app_entry_t)(void);

static int valid_stack_pointer(uint32_t sp)
{
    return (sp >= SRAM_START_ADDR) && (sp <= SRAM_END_ADDR) && ((sp & 0x3U) == 0U);
}

static uint32_t slot_size_for(uint32_t app_address)
{
    if (app_address == SLOT_A_ADDRESS)
    {
        return SLOT_A_SIZE;
    }

    if (app_address == SLOT_B_ADDRESS)
    {
        return SLOT_B_SIZE;
    }

    return 0U;
}

static int valid_reset_handler(uint32_t reset_handler, uint32_t app_address)
{
    uint32_t slot_size = slot_size_for(app_address);

    /* Must point inside the slot being booted and be a Thumb address (bit 0 set). */
    return (slot_size != 0U) &&
           ((reset_handler & 1U) != 0U) &&
           (reset_handler >= app_address) &&
           (reset_handler < (app_address + slot_size));
}

static void watchdog_start(void)
{
    uint32_t timeout = 1000000U;

    /* Keep the watchdog paused while the core is halted by a debugger. */
    DBGMCU->APB1FZ |= DBGMCU_APB1_FZ_DBG_IWDG_STOP;

    IWDG->KR = 0xCCCCU;                 /* start the watchdog (also starts LSI) */
    IWDG->KR = 0x5555U;                 /* unlock PR and RLR */
    IWDG->PR = BOOT_IWDG_PRESCALER_DIV64;
    IWDG->RLR = BOOT_IWDG_RELOAD;

    while ((IWDG->SR != 0U) && (timeout > 0U))
    {
        timeout--;                      /* wait until PR/RLR are taken over */
    }

    IWDG->KR = 0xAAAAU;                 /* reload the counter */
}

void jump_to_address(uint32_t app_address)
{
    uint32_t app_stack = *(volatile uint32_t *)app_address;
    uint32_t app_reset = *(volatile uint32_t *)(app_address + 4U);

    if (!valid_stack_pointer(app_stack))
    {
        return;
    }

    if (!valid_reset_handler(app_reset, app_address))
    {
        return;
    }

    /* From here on the application has to prove it is alive by reloading
     * the IWDG; if it hangs or crashes the MCU resets into the bootloader. */
    watchdog_start();

    HAL_DeInit();

    __disable_irq();

    SysTick->CTRL = 0;
    SysTick->LOAD = 0;
    SysTick->VAL  = 0;

    for (uint32_t i = 0; i < 8; i++)
    {
        NVIC->ICER[i] = 0xFFFFFFFF;
        NVIC->ICPR[i] = 0xFFFFFFFF;
    }

    SCB->VTOR = app_address;

    __set_MSP(app_stack);

    __enable_irq();

    app_entry_t app_entry = (app_entry_t)app_reset;
    app_entry();

    while (1)
    {
    }
}

void jump_to_app(void)
{
    jump_to_address(SLOT_A_ADDRESS);
}
