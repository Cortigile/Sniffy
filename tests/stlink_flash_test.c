#include <common_flash.h>

// Use Sniffy's headers with the actual release library, substituting only the hardware read.
static int32_t read_status(stlink_t *sl, uint32_t address, uint32_t *value)
{
    (void)address;
    *value = *(uint32_t *)sl->backend_data;
    return 0;
}

int main(void)
{
    const struct {
        enum stm32_flash_type type;
        unsigned busy_bit;
    } targets[] = {
        {STM32_FLASH_TYPE_F0_F1_F3, FLASH_SR_BSY},
        {STM32_FLASH_TYPE_F2_F4, STM32_FLASH_F4_SR_BSY},
        {STM32_FLASH_TYPE_G4, STM32_FLASH_Gx_SR_BSY},
        {STM32_FLASH_TYPE_L4, STM32_FLASH_L4_SR_BSY},
        {STM32_FLASH_TYPE_L5_U5, STM32_FLASH_L5_NSSR_BSY},
        {STM32_FLASH_TYPE_C5, STM32_FLASH_C5_SR_BSY},
    };
    stlink_backend_t backend = {.read_debug32 = read_status};
    uint32_t status;
    stlink_t sl = {.backend = &backend, .backend_data = &status};
    for (size_t i = 0; i < sizeof(targets) / sizeof(targets[0]); ++i) {
        sl.flash_type = targets[i].type;
        status = 1u << targets[i].busy_bit;
        const uint32_t busy = is_flash_busy(&sl);
        status = 0;
        const uint32_t idle = is_flash_busy(&sl);
        if (busy != 1u << targets[i].busy_bit || idle != 0) {
            fprintf(stderr, "ST-Link flash type %d: busy=%#x, idle=%#x\n", sl.flash_type, busy, idle);
            return 1;
        }
    }
    return 0;
}
