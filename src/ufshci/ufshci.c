#include "hardware.h"
#if CPUSTYLE_ALLWINNER && defined UFSHCI
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>
#include "formats.h"
#include "clocks.h"
#include "ufshci.h"

#ifndef IDMA_RAM
#error "IDMA_RAM must be defined to place UFSHCI queues and UCD buffers in DDR"
#endif

/* UFSHCI list bases require 1024-byte alignment; UCD requires 128-byte alignment */
static IDMA_RAM ufshci_utrd_t g_ufs_utrl[UFSHCI_UTRL_SLOTS] __attribute__((aligned(1024)));
static IDMA_RAM ufshci_utmrd_t g_ufs_utmrl[UFSHCI_UTMRL_SLOTS] __attribute__((aligned(1024)));
static IDMA_RAM ufshci_ucd_t g_ufs_ucd[UFSHCI_UTRL_SLOTS] __attribute__((aligned(128)));

static void ufs_dcache_clean(const void * const addr, const size_t size)
{
    dcache_clean((uintptr_t)addr, size);
    __asm__ volatile ("dsb sy" : : : "memory");
}

static void ufs_dcache_invalidate(void * const addr, const size_t size)
{
    dcache_invalidate((uintptr_t)addr, size);
    __asm__ volatile ("dsb sy" : : : "memory");
}

/* Wait until ((*reg & mask) == val) within timeout_ms using platform timestamp */
static bool ufshci_wait_reg(volatile const uint32_t * const reg,
        const uint32_t mask, const uint32_t val, const uint32_t timeout_ms)
{
    const hwtimcountfast_t t0 = timestamp_get_delta(0);
    const hwtimcountfast_t dt = timestamp_get_ms(timeout_ms);
    do
    {
        if ((*reg & mask) == val)
        {
            return true;
        }
    } while (timestamp_get_delta(t0) < dt);
    return false;
}

/* Issue a UIC DME command and return generic error code in arg2[7:0] */
static bool ufshci_send_uic_cmd(const ufshci_t * const ufs, const uint32_t cmd,
        const uint32_t arg1, const uint32_t arg2, const uint32_t arg3,
        const uint32_t timeout_ms, uint32_t * const result_code)
{
    UFSHCI_TypeDef * const regs = ufs->instance;

    if (!ufshci_wait_reg(&regs->UFSHCI_REG_HCS, UFSHCI_HCS_UCRDY, UFSHCI_HCS_UCRDY, timeout_ms))
    {
        TP();
        return false;
    }

    regs->UFSHCI_REG_IS = UFSHCI_IS_UCCS;
    regs->UFSHCI_REG_UICCMDARG1 = arg1;
    regs->UFSHCI_REG_UICCMDARG2 = arg2;
    regs->UFSHCI_REG_UICCMDARG3 = arg3;
    regs->UFSHCI_REG_UICCMD = cmd;

    if (!ufshci_wait_reg(&regs->UFSHCI_REG_IS, UFSHCI_IS_UCCS, UFSHCI_IS_UCCS, timeout_ms))
    {
        TP();
        return false;
    }

    const uint32_t code = regs->UFSHCI_REG_UICCMDARG2 & 0xFFU;
    regs->UFSHCI_REG_IS = UFSHCI_IS_UCCS;

    if (result_code != NULL)
    {
        *result_code = code;
    }
    return code == 0;
}

/* Submit prepared slot 0 UTRD and wait for completion */
static bool ufshci_exec_slot0(const ufshci_t * const ufs, const uint32_t data_dir,
        const uint32_t prdt_count, const uint32_t timeout_ms)
{
    UFSHCI_TypeDef * const regs = ufs->instance;
    const uint32_t slot_mask = UINT32_C(1) << 0;
    const uintptr_t ucd_addr = (uintptr_t)&g_ufs_ucd[0];
    const uint32_t rsp_off_dw = (uint32_t)(offsetof(ufshci_ucd_t, rsp_upiu) / 4U);
    const uint32_t rsp_len_dw = (uint32_t)(sizeof(g_ufs_ucd[0].rsp_upiu) / 4U);
    const uint32_t prdt_off_dw = (uint32_t)(offsetof(ufshci_ucd_t, prdt) / 4U);

    memset(&g_ufs_utrl[0], 0, sizeof(g_ufs_utrl[0]));
    g_ufs_utrl[0].header_dword0 = UFSHCI_UTRD_CT_UFS_STORAGE | data_dir | UFSHCI_UTRD_INTERRUPT;
    g_ufs_utrl[0].header_dword2 = UFSHCI_OCS_INVALID_VALUE;
    g_ufs_utrl[0].cmd_desc_base_l = (uint32_t)(ucd_addr & 0xFFFFFFFFU);
    g_ufs_utrl[0].cmd_desc_base_h = (uint32_t)((uint64_t)ucd_addr >> 32);
    g_ufs_utrl[0].rsp_upiu_len_off = (rsp_off_dw << 16) | rsp_len_dw;
    g_ufs_utrl[0].prdt_len_off = (prdt_count > 0) ? ((prdt_off_dw << 16) | prdt_count) : 0U;

    ufs_dcache_clean(&g_ufs_ucd[0], sizeof(g_ufs_ucd[0]));
    ufs_dcache_clean(&g_ufs_utrl[0], sizeof(g_ufs_utrl[0]));

    regs->UFSHCI_REG_IS = UFSHCI_IS_UTRCS | UFSHCI_IS_FATAL_ERR_MASK;
    regs->UFSHCI_REG_UTRLDBR = slot_mask;

    const hwtimcountfast_t t0 = timestamp_get_delta(0);
    const hwtimcountfast_t dt = timestamp_get_ms(timeout_ms);
    bool completed = false;
    do
    {
        if ((regs->UFSHCI_REG_IS & UFSHCI_IS_FATAL_ERR_MASK) != 0)
        {
            break;
        }
        if ((regs->UFSHCI_REG_UTRLDBR & slot_mask) == 0)
        {
            completed = true;
            break;
        }
    } while (timestamp_get_delta(t0) < dt);

    regs->UFSHCI_REG_IS = UFSHCI_IS_UTRCS | UFSHCI_IS_FATAL_ERR_MASK;
    if (!completed)
    {
        regs->UFSHCI_REG_UTRLCLR = ~slot_mask;
        TP();
        return false;
    }

    ufs_dcache_invalidate(&g_ufs_utrl[0], sizeof(g_ufs_utrl[0]));
    ufs_dcache_invalidate(&g_ufs_ucd[0], sizeof(g_ufs_ucd[0]));

    const uint32_t ocs = g_ufs_utrl[0].header_dword2 & 0xFFU;
    if (ocs != UFSHCI_OCS_SUCCESS)
    {
        TP();
        return false;
    }

    return true;
}

/* Bring up UniPro link via DME_LINKSTARTUP (up to 2 attempts per JESD223) */
bool ufshci_dme_linkstartup(ufshci_t * const ufs)
{
    if ((ufs == NULL) || (ufs->instance == NULL))
    {
        TP();
        return false;
    }

    UFSHCI_TypeDef * const regs = ufs->instance;
    ufs->link_up = false;
    for (uint32_t attempt = 0; attempt < 2U; attempt++)
    {
        uint32_t code = 0xFFU;
        if (ufshci_send_uic_cmd(ufs, UFSHCI_UIC_DME_LINKSTARTUP, 0, 0, 0, 500U, &code))
        {
            if ((regs->UFSHCI_REG_HCS & UFSHCI_HCS_DP) != 0)
            {
                ufs->link_up = true;
                return true;
            }
        }
    }

    TP();
    return false;
}

/* Send NOP OUT UPIU and verify NOP IN response */
bool ufshci_nop_out(ufshci_t * const ufs, const uint32_t timeout_ms)
{
    if ((ufs == NULL) || (ufs->instance == NULL) || (!ufs->link_up))
    {
        TP();
        return false;
    }

    memset(&g_ufs_ucd[0], 0, sizeof(g_ufs_ucd[0]));
    g_ufs_ucd[0].cmd_upiu[0] = UFSHCI_UPIU_NOP_OUT;
    g_ufs_ucd[0].cmd_upiu[3] = ufs->next_task_tag++;

    if (!ufshci_exec_slot0(ufs, UFSHCI_UTRD_DD_NONE, 0, timeout_ms))
    {
        TP();
        return false;
    }

    if ((g_ufs_ucd[0].rsp_upiu[0] & 0x3FU) != UFSHCI_UPIU_NOP_IN)
    {
        TP();
        return false;
    }

    return true;
}

/* Issue Query Request UPIU on flag IDN (SET_FLAG or READ_FLAG) */
static bool ufshci_query_flag(ufshci_t * const ufs, const uint8_t query_func,
        const uint8_t opcode, const uint8_t idn, const uint32_t timeout_ms,
        bool * const flag_val)
{
    memset(&g_ufs_ucd[0], 0, sizeof(g_ufs_ucd[0]));
    uint8_t * const req = g_ufs_ucd[0].cmd_upiu;
    req[0] = UFSHCI_UPIU_QUERY_REQ;
    req[3] = ufs->next_task_tag++;
    req[5] = query_func;
    req[12] = opcode;
    req[13] = idn;

    if (!ufshci_exec_slot0(ufs, UFSHCI_UTRD_DD_NONE, 0, timeout_ms))
    {
        TP();
        return false;
    }

    const uint8_t * const rsp = g_ufs_ucd[0].rsp_upiu;
    if (((rsp[0] & 0x3FU) != UFSHCI_UPIU_QUERY_RSP) || (rsp[6] != 0))
    {
        TP();
        return false;
    }

    if (flag_val != NULL)
    {
        *flag_val = (rsp[23] & 0x01U) != 0;
    }
    return true;
}

/* Trigger fDeviceInit flag and poll until UFS device clears it to 0 */
bool ufshci_device_init(ufshci_t * const ufs, const uint32_t timeout_ms)
{
    if ((ufs == NULL) || (ufs->instance == NULL) || (!ufs->link_up))
    {
        TP();
        return false;
    }

    ufs->device_ready = false;
    if (!ufshci_query_flag(ufs, UFSHCI_QUERY_FUNC_STD_WRITE,
                           UFSHCI_QUERY_OPCODE_SET_FLAG,
                           UFSHCI_FLAG_IDN_FDEVICEINIT, timeout_ms, NULL))
    {
        TP();
        return false;
    }

    const hwtimcountfast_t t0 = timestamp_get_delta(0);
    const hwtimcountfast_t dt = timestamp_get_ms(timeout_ms);
    do
    {
        bool busy = true;
        if (!ufshci_query_flag(ufs, UFSHCI_QUERY_FUNC_STD_READ,
                               UFSHCI_QUERY_OPCODE_READ_FLAG,
                               UFSHCI_FLAG_IDN_FDEVICEINIT, 250U, &busy))
        {
            TP();
            return false;
        }
        if (!busy)
        {
            ufs->device_ready = true;
            return true;
        }
    } while (timestamp_get_delta(t0) < dt);

    TP();
    return false;
}

/* Reset UFSHCI, start link, send NOP OUT, and execute fDeviceInit */
bool ufshci_init(ufshci_t * const ufs, UFSHCI_TypeDef * const instance)
{
    if (ufs == NULL)
    {
        TP();
        return false;
    }

    UFSHCI_TypeDef * const regs = (instance != NULL) ? instance : UFSHCI;
    memset(ufs, 0, sizeof(*ufs));
    ufs->instance = regs;
    ufs->next_task_tag = 1U;

    /* Reset host controller (HCE = 0), then re-enable (HCE = 1) */
    regs->UFSHCI_REG_HCE = 0;
    if (!ufshci_wait_reg(&regs->UFSHCI_REG_HCE, UFSHCI_HCE_ENABLE, 0, 500U))
    {
        TP();
        return false;
    }

    regs->UFSHCI_REG_HCE = UFSHCI_HCE_ENABLE;
    if (!ufshci_wait_reg(&regs->UFSHCI_REG_HCE, UFSHCI_HCE_ENABLE, UFSHCI_HCE_ENABLE, 500U))
    {
        TP();
        return false;
    }

    ufs->capabilities = regs->UFSHCI_REG_CAP;
    ufs->hci_version = regs->UFSHCI_REG_VER;

    /* Keep interrupts masked for polled bring-up and clear pending status bits */
    regs->UFSHCI_REG_IE = 0;
    regs->UFSHCI_REG_IS = 0xFFFFFFFFU;

    if (!ufshci_dme_linkstartup(ufs))
    {
        TP();
        return false;
    }

    if (!ufshci_wait_reg(&regs->UFSHCI_REG_HCS,
                         UFSHCI_HCS_UTRLRDY | UFSHCI_HCS_UTMRLRDY,
                         UFSHCI_HCS_UTRLRDY | UFSHCI_HCS_UTMRLRDY, 500U))
    {
        TP();
        return false;
    }

    /* Program 1024-byte aligned UTRL and UTMRL base addresses in DDR and start lists */
    memset(g_ufs_utrl, 0, sizeof(g_ufs_utrl));
    memset(g_ufs_utmrl, 0, sizeof(g_ufs_utmrl));
    ufs_dcache_clean(g_ufs_utrl, sizeof(g_ufs_utrl));
    ufs_dcache_clean(g_ufs_utmrl, sizeof(g_ufs_utmrl));

    const uint64_t utrl_addr = (uint64_t)(uintptr_t)g_ufs_utrl;
    const uint64_t utmrl_addr = (uint64_t)(uintptr_t)g_ufs_utmrl;

    regs->UFSHCI_REG_UTRLBA = (uint32_t)(utrl_addr & 0xFFFFFFFFU);
    regs->UFSHCI_REG_UTRLBAU = (uint32_t)(utrl_addr >> 32);
    regs->UFSHCI_REG_UTMRLBA = (uint32_t)(utmrl_addr & 0xFFFFFFFFU);
    regs->UFSHCI_REG_UTMRLBAU = (uint32_t)(utmrl_addr >> 32);

    regs->UFSHCI_REG_UTRLRSR = UFSHCI_LIST_RUN;
    regs->UFSHCI_REG_UTMRLRSR = UFSHCI_LIST_RUN;

    if (!ufshci_nop_out(ufs, 500U))
    {
        TP();
        return false;
    }

    if (!ufshci_device_init(ufs, 2000U))
    {
        TP();
        return false;
    }

    return true;
}
#endif
