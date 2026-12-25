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
void ufshci_link_diag(void)
{
    PRINTF("VER=0x%08X CAP=0x%08X HCS=0x%08X HCE=0x%08X IS=0x%08X\n",
           (unsigned)UFSHCI->UFSHCI_REG_VER,
           (unsigned)UFSHCI->UFSHCI_REG_CAP,
           (unsigned)UFSHCI->UFSHCI_REG_HCS,
           (unsigned)UFSHCI->UFSHCI_REG_HCE,
           (unsigned)UFSHCI->UFSHCI_REG_IS);
    PRINTF("UICCMD=0x%08X ARG1=0x%08X ARG2=0x%08X ARG3=0x%08X\n",
           (unsigned)UFSHCI->UFSHCI_REG_UICCMD,
           (unsigned)UFSHCI->UFSHCI_REG_UICCMDARG1,
           (unsigned)UFSHCI->UFSHCI_REG_UICCMDARG2,
           (unsigned)UFSHCI->UFSHCI_REG_UICCMDARG3);
    PRINTF("UECPA=0x%08X UECDL=0x%08X UECN=0x%08X UECT=0x%08X UECDME=0x%08X\n",
           (unsigned)UFSHCI->UFSHCI_REG_UECPA,
           (unsigned)UFSHCI->UFSHCI_REG_UECDL,
           (unsigned)UFSHCI->UFSHCI_REG_UECN,
           (unsigned)UFSHCI->UFSHCI_REG_UECT,
           (unsigned)UFSHCI->UFSHCI_REG_UECDME);
}
static bool ufshci_dme_get(const uint16_t attr, const uint16_t sel, uint32_t * const val)
{
    UFSHCI->UFSHCI_REG_IS = (UINT32_C(1) << 10);
    UFSHCI->UFSHCI_REG_UICCMDARG1 = ((uint32_t)attr << 16) | sel;
    UFSHCI->UFSHCI_REG_UICCMDARG2 = 0;
    UFSHCI->UFSHCI_REG_UICCMDARG3 = 0;
    UFSHCI->UFSHCI_REG_UICCMD = 0x01U; /* DME_GET */

    for (uint32_t i = 0; i < 100000U; i++)
    {
        if ((UFSHCI->UFSHCI_REG_IS & (UINT32_C(1) << 10)) != 0)
        {
            const uint32_t err = UFSHCI->UFSHCI_REG_UICCMDARG2 & 0xFFU;
            *val = UFSHCI->UFSHCI_REG_UICCMDARG3;
            UFSHCI->UFSHCI_REG_IS = (UINT32_C(1) << 10);
            return err == 0;
        }
    }
    return false;
}

void ufshci_dump_local_mphy(void)
{
    uint32_t v = 0;
    if (ufshci_dme_get(0x1561U, 0U, &v)) PRINTF("PA_AvailTxDataLanes = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0x1562U, 0U, &v)) PRINTF("PA_AvailRxDataLanes = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0xD041U, 0U, &v)) PRINTF("VS_MPHYCfgUpdt      = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0xD0C1U, 0U, &v)) PRINTF("VS_DebugSaveConfig  = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0x0041U, 0U, &v)) PRINTF("TX_FSM_State(L0)    = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0x00C1U, 4U, &v)) PRINTF("RX_FSM_State(L0)    = 0x%08X\n", (unsigned)v);
}
static bool ufshci_dme_set(const uint16_t attr, const uint16_t sel, const uint32_t val)
{
    UFSHCI->UFSHCI_REG_IS = (UINT32_C(1) << 10);
    UFSHCI->UFSHCI_REG_UICCMDARG1 = ((uint32_t)attr << 16) | sel;
    UFSHCI->UFSHCI_REG_UICCMDARG2 = 0;
    UFSHCI->UFSHCI_REG_UICCMDARG3 = val;
    UFSHCI->UFSHCI_REG_UICCMD = 0x02U; /* DME_SET */

    for (uint32_t i = 0; i < 100000U; i++)
    {
        if ((UFSHCI->UFSHCI_REG_IS & (UINT32_C(1) << 10)) != 0)
        {
            const uint32_t err = UFSHCI->UFSHCI_REG_UICCMDARG2 & 0xFFU;
            UFSHCI->UFSHCI_REG_IS = (UINT32_C(1) << 10);
            return err == 0;
        }
    }
    return false;
}

void ufshci_pre_link_mphy(void)
{
    uint32_t v = 0;
    if (ufshci_dme_get(0x1520U, 0U, &v)) PRINTF("PA_AvailTxDataLanes(1520) = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0x1540U, 0U, &v)) PRINTF("PA_AvailRxDataLanes(1540) = 0x%08X\n", (unsigned)v);

    /* Применяем локальную конфигурацию M-PHY (VS_MPHYCfgUpdt = 1) перед DME_LINKSTARTUP */
    PRINTF("DME_SET VS_MPHYCfgUpdt(D085)=1 -> %d\n", ufshci_dme_set(0xD085U, 0U, 1U) ? 1 : 0);
    local_delay_ms(2);

    if (ufshci_dme_get(0x0041U, 0U, &v)) PRINTF("TX_FSM_State(L0) after    = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0x00C1U, 4U, &v)) PRINTF("RX_FSM_State(L0) after    = 0x%08X\n", (unsigned)v);
}
void ufshci_post_link_diag(void)
{
    uint32_t v = 0;
    if (ufshci_dme_get(0x0041U, 0U, &v)) PRINTF("TX_FSM_State(L0)  = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0x0041U, 1U, &v)) PRINTF("TX_FSM_State(L1)  = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0x00C1U, 4U, &v)) PRINTF("RX_FSM_State(L0)  = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0x00C1U, 5U, &v)) PRINTF("RX_FSM_State(L1)  = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0x1560U, 0U, &v)) PRINTF("PA_ConnectedTxL   = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0x1580U, 0U, &v)) PRINTF("PA_ConnectedRxL   = 0x%08X\n", (unsigned)v);

    const volatile uint32_t * const ext = (const volatile uint32_t *)(UFSHCI_BASE + 0x120U);
    for (uint32_t i = 0; i < 16U; i += 4U)
    {
        PRINTF("%08X: %08X %08X %08X %08X\n",
               (unsigned)(UFSHCI_BASE + 0x120U + i * 4U),
               (unsigned)ext[i + 0U],
               (unsigned)ext[i + 1U],
               (unsigned)ext[i + 2U],
               (unsigned)ext[i + 3U]);
    }
}
void ufshci_dwc_pre_link(void)
{
    uint32_t v = 0;
    if (ufshci_dme_get(0x8114U, 0U, &v)) PRINTF("CBRATESEL(8114)       = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0xD0A0U, 0U, &v)) PRINTF("VS_SaveCfgTime(D0A0)  = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0x155EU, 0U, &v)) PRINTF("PA_LocalTX_LCC(155E)  = 0x%08X\n", (unsigned)v);
    if (ufshci_dme_get(0x15A8U, 0U, &v)) PRINTF("PA_TActivate(15A8)    = 0x%08X\n", (unsigned)v);

    /* Обязательный фикс Synopsys DWC UFSHC перед DME_LINKSTARTUP */
    (void)ufshci_dme_set(0x155EU, 0U, 0U); /* PA_Local_TX_LCC_Enable = 0 */
    (void)ufshci_dme_set(0xD085U, 0U, 1U); /* VS_MPHYCfgUpdt = 1 */
}
void ufshci_dwc_mphy_setup(const uint32_t rate_series)
{
    /* 1. Увеличиваем VS_DebugSaveConfigTime (0xD0A0) с дефолтных 0x03 до 0x10 */
    (void)ufshci_dme_set(0xD0A0U, 0U, 0x10U);

    /* 2. Задаём CBRATESEL (0x8114): 1 = Rate A, 2 = Rate B */
    (void)ufshci_dme_set(0x8114U, 0U, rate_series);

    /* 3. Применяем настройки M-PHY через VS_MPHYCfgUpdt (0xD085 = 1) */
    (void)ufshci_dme_set(0xD085U, 0U, 1U);
    local_delay_ms(2);
}
static bool ufshci_rmmi_read_fixed(const uint16_t addr, uint32_t * const val)
{
    if (!ufshci_dme_set(0x8116U, 0U, addr & 0xFFU)) return false;        /* CBCREGADDRLSB */
    if (!ufshci_dme_set(0x8117U, 0U, (addr >> 8) & 0xFFU)) return false; /* CBCREGADDRMSB */
    if (!ufshci_dme_set(0x8119U, 0U, 0U)) return false;                  /* CBCREGRDWR: 0 = read */
    if (!ufshci_dme_set(0xD085U, 0U, 1U)) return false;                  /* VS_MPHYCfgUpdt */
    return ufshci_dme_get(0x811AU, 0U, val);                             /* CBCREGRDDATA */
}
void ufshci_scan_wrapper_and_rmmi(void)
{
    /* 1. Все ненулевые слова в окне контроллера/обёртки UFS (0x045200A0 .. 0x04520FFF) */
    for (uint32_t off = 0x0A0U; off < 0x1000U; off += 4U)
    {
        const uint32_t v = *(volatile const uint32_t *)(UFSHCI_BASE + off);
        if (v != 0)
        {
            PRINTF("UFS+0x%03X = 0x%08X\n", (unsigned)off, (unsigned)v);
        }
    }

    /* 2. Поиск ненулевых регистров Common Block через RMMI (0x0000 .. 0x00FF) */
    for (uint16_t addr = 0; addr < 0x0100U; addr++)
    {
        uint32_t v = 0;
        if (ufshci_rmmi_read_fixed(addr, &v) && (v != 0))
        {
            PRINTF("RMMI[0x%04X] = 0x%08X\n", (unsigned)addr, (unsigned)v);
        }
    }
}
void ufshci_dump_phy_common(void)
{
    for (uint32_t off = 0x200U; off < 0x280U; off += 16U)
    {
        const volatile uint32_t * const p = (const volatile uint32_t *)(UFSHCI_BASE + off);
        PRINTF("%08X: %08X %08X %08X %08X\n",
               (unsigned)(UFSHCI_BASE + off),
               (unsigned)p[0], (unsigned)p[1], (unsigned)p[2], (unsigned)p[3]);
    }
}

void ufshci_rmmi_diag(void)
{
    const uint16_t addrs[] = { 0x0000U, 0x0001U, 0x0002U, 0x0003U, 0x0080U, 0x0081U, 0x0082U, 0x0083U };
    for (size_t i = 0; i < (sizeof(addrs) / sizeof(addrs[0])); i++)
    {
        uint32_t v = 0;
        const bool ok = ufshci_rmmi_read_fixed(addrs[i], &v);
        PRINTF("RMMI[0x%04X] ok=%d val=0x%08X\n", (unsigned)addrs[i], ok ? 1 : 0, (unsigned)v);
    }
}
void ufshci_sw_probe_rst_and_refclk(void)
{
    /* 1. Проверяем, есть ли отдельный блок обёртки/PHY по 0x04521000 */
    for (uint32_t off = 0x1000U; off < 0x1100U; off += 16U)
    {
        const volatile uint32_t * const p = (const volatile uint32_t *)(UFSHCI_BASE + off);
        if ((p[0] | p[1] | p[2] | p[3]) != 0)
        {
            PRINTF("%08X: %08X %08X %08X %08X\n",
                   (unsigned)(UFSHCI_BASE + off),
                   (unsigned)p[0], (unsigned)p[1], (unsigned)p[2], (unsigned)p[3]);
        }
    }

    /* 2. Пробуем импульс сброса через UFS+0x23C (0 -> 2 мс -> 1 -> 5 мс) */
    volatile uint32_t * const reg23c = (volatile uint32_t *)(UFSHCI_BASE + 0x23CU);
    const uint32_t orig23c = *reg23c;
    PRINTF("UFS+0x23C orig=0x%08X\n", (unsigned)orig23c);

    *reg23c = 0;
    __asm__ volatile ("dsb sy" : : : "memory");
    local_delay_ms(2);
    *reg23c = orig23c | 1U;
    __asm__ volatile ("dsb sy" : : : "memory");
    local_delay_ms(5);

    /* 3. Повторный DME_LINKSTARTUP и вывод HCS / ARG2 / UECPA */
    UFSHCI->UFSHCI_REG_IS = 0xFFFFFFFFU;
    UFSHCI->UFSHCI_REG_UICCMDARG1 = 0;
    UFSHCI->UFSHCI_REG_UICCMDARG2 = 0;
    UFSHCI->UFSHCI_REG_UICCMDARG3 = 0;
    UFSHCI->UFSHCI_REG_UICCMD = UFSHCI_UIC_DME_LINKSTARTUP;
    (void)ufshci_wait_reg(&UFSHCI->UFSHCI_REG_IS, UFSHCI_IS_UCCS, UFSHCI_IS_UCCS, 500U);

    PRINTF("AFTER 23C PULSE: HCS=0x%08X IS=0x%08X ARG2=0x%08X UECPA=0x%08X\n",
           (unsigned)UFSHCI->UFSHCI_REG_HCS,
           (unsigned)UFSHCI->UFSHCI_REG_IS,
           (unsigned)UFSHCI->UFSHCI_REG_UICCMDARG2,
           (unsigned)UFSHCI->UFSHCI_REG_UECPA);
}
/* Проверка после включения DLDO6 (2.5 В), DCDC8 (1.2/1.8 В), BLDO5 и CLDO5 на AXP318W */
bool ufshci_retry_link(ufshci_t * const ufs)
{
    CCU->UFS_REF_CLK_EN_REG = 0; /* 0 = internal reference clock */
    local_delay_ms(20);

    for (uint32_t i = 0; i < 5U; i++)
    {
        if (ufshci_dme_linkstartup(ufs))
        {
            PRINTF("LINK UP on try %u, HCS=0x%08X\n",
                   (unsigned)i, (unsigned)UFSHCI->UFSHCI_REG_HCS);
            return true;
        }
        PRINTF("try %u failed: UECPA=0x%08X ARG2=0x%08X\n",
               (unsigned)i,
               (unsigned)UFSHCI->UFSHCI_REG_UECPA,
               (unsigned)UFSHCI->UFSHCI_REG_UICCMDARG2);
        local_delay_ms(20);
    }
    return false;
}
void ufshci_matrix_test(ufshci_t * const ufs)
{
    PRINTF("CCU: AXI=0x%08X CFG=0x%08X BGR=0x%08X REF=0x%08X\n",
           (unsigned)CCU->UFS_AXI_CLK_REG,
           (unsigned)CCU->UFS_CFG_CLK_REG,
           (unsigned)CCU->UFS_BGR_REG,
           (unsigned)CCU->UFS_REF_CLK_EN_REG);

    for (uint32_t ref_en = 0; ref_en <= 1U; ref_en++)
    {
        CCU->UFS_REF_CLK_EN_REG = ref_en;
        __asm__ volatile ("dsb sy" : : : "memory");
        local_delay_ms(5);

        for (uint32_t rate = 1U; rate <= 2U; rate++)
        {
            UFSHCI->UFSHCI_REG_HCE = 0;
            (void)ufshci_wait_reg(&UFSHCI->UFSHCI_REG_HCE, UFSHCI_HCE_ENABLE, 0, 200U);
            UFSHCI->UFSHCI_REG_HCE = UFSHCI_HCE_ENABLE;
            (void)ufshci_wait_reg(&UFSHCI->UFSHCI_REG_HCE, UFSHCI_HCE_ENABLE, UFSHCI_HCE_ENABLE, 200U);
            UFSHCI->UFSHCI_REG_IS = 0xFFFFFFFFU;

            ufshci_dwc_mphy_setup(rate);
            (void)ufshci_dme_linkstartup(ufs);

            uint32_t tx_fsm = 0;
            uint32_t rx_fsm = 0;
            (void)ufshci_dme_get(0x0041U, 0U, &tx_fsm);
            (void)ufshci_dme_get(0x00C1U, 4U, &rx_fsm);

            PRINTF("ref=%u rate=%u -> HCS=0x%08X ARG2=0x%08X UECPA=0x%08X TX=0x%X RX=0x%X\n",
                   (unsigned)ref_en, (unsigned)rate,
                   (unsigned)UFSHCI->UFSHCI_REG_HCS,
                   (unsigned)UFSHCI->UFSHCI_REG_UICCMDARG2,
                   (unsigned)UFSHCI->UFSHCI_REG_UECPA,
                   (unsigned)tx_fsm, (unsigned)rx_fsm);
        }
    }
}

/* Reset UFSHCI, start link, send NOP OUT, and execute fDeviceInit */
bool ufshci_init(ufshci_t * const ufs, UFSHCI_TypeDef * const instance)
{
    if (ufs == NULL)
    {
        TP();
        return false;
    }
    ufshci_sw_probe_rst_and_refclk();
    ufshci_matrix_test(ufs);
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

    ufshci_dump_local_mphy();

    ufshci_dme_set(0xD085U, 0U, 1U);
    ufshci_pre_link_mphy();

    ufshci_dwc_pre_link();
    ufshci_dwc_mphy_setup(2);
    ufshci_scan_wrapper_and_rmmi();
    ufshci_dump_phy_common();

    if (!ufshci_retry_link(ufs))
    {
        TP();
        ufshci_post_link_diag();
        ufshci_link_diag();
        return false;
    }
    if (!ufshci_dme_linkstartup(ufs))
    {
        TP();
        ufshci_post_link_diag();
        ufshci_link_diag();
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
