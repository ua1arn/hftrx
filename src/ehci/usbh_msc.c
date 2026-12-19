/*
 * usbh_msc.c
 * USB Mass Storage Class (Bulk-Only Transport) Host Implementation
 * with STALL (CLEAR_FEATURE ENDPOINT_HALT) and Bulk-Only Reset recovery
 */

#include "hardware.h"
#if WITHUSBHW && defined (WITHUSBHW_EHCI) && defined (WITHUSBHW_OHCI)
#include "clocks.h"
#include "usbh_msc.h"
#include "formats.h"
#include <string.h>

#define USB_CLASS_MSC               0x08U
#define MSC_SUBCLASS_SCSI           0x06U
#define MSC_PROTO_BOT               0x50U

#define USB_REQ_CLEAR_FEATURE       0x01U
#define USB_FEAT_ENDPOINT_HALT      0x00U

#define MSC_REQ_GET_MAX_LUN         0xFEU
#define MSC_REQ_BOT_RESET           0xFFU

#define CBW_SIGNATURE               0x43425355UL
#define CSW_SIGNATURE               0x53425355UL

#define CSW_STATUS_PASSED           0x00U
#define CSW_STATUS_FAILED           0x01U
#define CSW_STATUS_PHASE_ERROR      0x02U

#define SCSI_OP_TEST_UNIT_READY     0x00U
#define SCSI_OP_REQUEST_SENSE       0x03U
#define SCSI_OP_INQUIRY             0x12U
#define SCSI_OP_READ_CAPACITY_10    0x25U
#define SCSI_OP_READ_10             0x28U
#define SCSI_OP_WRITE_10            0x2AU
#define SCSI_OP_READ_16             0x88U
#define SCSI_OP_WRITE_16            0x8AU
#define SCSI_OP_SERVICE_ACTION_IN16 0x9EU
#define SCSI_SA_READ_CAPACITY_16    0x10U

typedef enum
{
	BOT_PHASE_IDLE = 0,
	BOT_PHASE_CBW,
	BOT_PHASE_DATA,
	BOT_PHASE_CLEAR_DATA_HALT,
	BOT_PHASE_CSW,
	BOT_PHASE_CLEAR_CSW_HALT,
	BOT_PHASE_CSW_RETRY,
	BOT_PHASE_RESET,
	BOT_PHASE_RESET_CLEAR_IN,
	BOT_PHASE_RESET_CLEAR_OUT
} msc_bot_phase_t;

typedef enum
{
	MSC_INIT_GET_MAX_LUN = 0,
	MSC_INIT_INQUIRY,
	MSC_INIT_TEST_UNIT_READY,
	MSC_INIT_REQUEST_SENSE,
	MSC_INIT_READ_CAPACITY,
	MSC_INIT_READ_CAPACITY16,
	MSC_INIT_TEST_READ_LBA0,
	MSC_INIT_READY
} msc_init_step_t;

static usbh_msc_inst_t g_msc_pool[USBH_MSC_MAX_INSTANCES];

static void msc_bot_step_cb(usbh_dev_t *dev, uint8_t ep_addr,
		usbh_xfer_status_t status, uint32_t actual_len, void *ctx);
static void msc_bot_recovery_cb(usbh_dev_t *dev, uint8_t ep_addr,
		usbh_xfer_status_t status, uint32_t actual_len, void *ctx);
static void msc_init_fsm_next(usbh_msc_inst_t *msc, bool prev_ok);
static bool msc_submit_scsi(usbh_msc_inst_t *msc, const uint8_t *cdb,
		uint8_t cdb_len, bool dir_in, void *data, uint32_t data_len,
		usbh_msc_io_cb_t cb, void *ctx);

static uint32_t msc_get_be32(const uint8_t *p)
{
	return ((uint32_t) p[0] << 24)
			| ((uint32_t) p[1] << 16)
			| ((uint32_t) p[2] << 8)
			| (uint32_t) p[3];
}

static uint64_t msc_get_be64(const uint8_t *p)
{
	return ((uint64_t) msc_get_be32(p) << 32) | (uint64_t) msc_get_be32(p + 4U);
}

static void msc_put_be32(uint8_t *p, uint32_t v)
{
	p[0] = (uint8_t) (v >> 24);
	p[1] = (uint8_t) (v >> 16);
	p[2] = (uint8_t) (v >> 8);
	p[3] = (uint8_t) v;
}

static void msc_put_be64(uint8_t *p, uint64_t v)
{
	msc_put_be32(p, (uint32_t) (v >> 32));
	msc_put_be32(p + 4U, (uint32_t) v);
}

static uint8_t msc_fill_rw_cdb(const usbh_msc_inst_t *msc, bool is_write,
		usbh_lba_t lba, uint16_t count, uint8_t cdb[16])
{
	memset(cdb, 0, 16U);

	const bool need_cmd16 = msc->use_cmd16
			|| (lba > 0xFFFFFFFFULL)
			|| ((lba + (uint64_t) count - 1ULL) > 0xFFFFFFFFULL);

	if (need_cmd16)
	{
		cdb[0] = is_write ? SCSI_OP_WRITE_16 : SCSI_OP_READ_16;
		msc_put_be64(&cdb[2], lba);
		msc_put_be32(&cdb[10], (uint32_t) count);
		return 16U;
	}

	cdb[0] = is_write ? SCSI_OP_WRITE_10 : SCSI_OP_READ_10;
	msc_put_be32(&cdb[2], (uint32_t) lba);
	cdb[7] = (uint8_t) (count >> 8);
	cdb[8] = (uint8_t) count;
	return 10U;
}

static void msc_start_test_read_lba0(usbh_msc_inst_t *msc)
{
	uint8_t cdb[16];
	const uint8_t cdb_len = msc_fill_rw_cdb(msc, false, 0ULL, 1U, cdb);

	msc->init_step = MSC_INIT_TEST_READ_LBA0;
	msc_submit_scsi(msc, cdb, cdb_len, true, msc->scratch,
			(msc->block_size <= sizeof(msc->scratch)) ?
					msc->block_size : USBH_MSC_SECTOR_SIZE,
			NULL, NULL);
}

static bool msc_submit_clear_halt(usbh_msc_inst_t *msc, uint8_t ep_addr,
		msc_bot_phase_t next_phase)
{
	msc->bot_phase = (uint8_t) next_phase;
	msc->setup_pkt.bmRequestType = 0x02U; /* Host-to-Device, Standard, Endpoint */
	msc->setup_pkt.bRequest = USB_REQ_CLEAR_FEATURE;
	msc->setup_pkt.wValue = USB_FEAT_ENDPOINT_HALT;
	msc->setup_pkt.wIndex = (uint16_t) ep_addr;
	msc->setup_pkt.wLength = 0U;

	__DMB();
	return usbh_control_xfer(msc->dev, &msc->setup_pkt, NULL, 0U,
			msc_bot_recovery_cb, msc);
}

static bool msc_start_bot_reset(usbh_msc_inst_t *msc)
{
	PRINTF("USBH MSC: Starting Bulk-Only Mass Storage Reset\n");
	msc->bot_phase = BOT_PHASE_RESET;
	msc->setup_pkt.bmRequestType = 0x21U; /* Host-to-Device, Class, Interface */
	msc->setup_pkt.bRequest = MSC_REQ_BOT_RESET;
	msc->setup_pkt.wValue = 0x0000U;
	msc->setup_pkt.wIndex = (uint16_t) msc->iface_num;
	msc->setup_pkt.wLength = 0U;

	__DMB();
	return usbh_control_xfer(msc->dev, &msc->setup_pkt, NULL, 0U,
			msc_bot_recovery_cb, msc);
}

static bool msc_submit_csw(usbh_msc_inst_t *msc, msc_bot_phase_t phase)
{
	msc->bot_phase = (uint8_t) phase;
	__DMB();
	return usbh_bulk_xfer(msc->dev, msc->ep_in, &msc->csw, sizeof(msc->csw),
			msc_bot_step_cb, msc);
}

/* Helper to atomically acquire BOT state machine under critical section */
static bool msc_try_acquire_bot(usbh_msc_inst_t *msc)
{
	bool acquired = false;
	IRQL_t old_irql;
	RiseIrql(IRQL_SYSTEM, &old_irql); /* Use your project's IRQ lock macro/function */
	if (msc != NULL && msc->in_use && msc->dev != NULL && msc->dev->connected
			&& msc->bot_phase == BOT_PHASE_IDLE)
	{
		msc->bot_phase = BOT_PHASE_CBW;
		acquired = true;
	}
	LowerIrql(old_irql);
	return acquired;
}

static bool msc_submit_scsi(usbh_msc_inst_t *msc, const uint8_t *cdb,
		uint8_t cdb_len, bool dir_in, void *data, uint32_t data_len,
		usbh_msc_io_cb_t cb, void *ctx)
{
	if (!msc_try_acquire_bot(msc))
	{
		return false;
	}

	memset(&msc->cbw, 0, sizeof(msc->cbw));
	msc->cbw.dSignature = CBW_SIGNATURE;
	msc->cbw.dTag = ++msc->cbw_tag;
	msc->cbw.dDataTransferLength = data_len;
	msc->cbw.bmFlags = dir_in ? 0x80U : 0x00U;
	msc->cbw.bLUN = 0U;
	msc->cbw.bCBLength = cdb_len;
	memcpy(msc->cbw.CB, cdb, cdb_len);

	msc->active_data_buf = data;
	msc->active_data_len = data_len;
	msc->active_dir_in = dir_in;
	msc->user_cb = cb;
	msc->user_ctx = ctx;

	__DMB();

	if (!usbh_bulk_xfer(msc->dev, msc->ep_out, &msc->cbw, sizeof(msc->cbw),
			msc_bot_step_cb, msc))
	{
		/* Rollback state on immediate submission failure */
		msc->user_cb = NULL;
		msc->user_ctx = NULL;
		msc->bot_phase = BOT_PHASE_IDLE;
		return false;
	}

	return true;
}

static void msc_bot_finish(usbh_msc_inst_t *msc, bool ok)
{
	const usbh_msc_io_cb_t cb = msc->user_cb;
	void *const ctx = msc->user_ctx;
	usbh_dev_t *const dev = msc->dev;

	msc->user_cb = NULL;
	msc->user_ctx = NULL;
	__DMB();
	msc->bot_phase = BOT_PHASE_IDLE;

	if (!msc->ready)
	{
		if (msc->in_use && dev != NULL && dev->connected)
		{
			msc_init_fsm_next(msc, ok);
		}
		return;
	}

	if (cb != NULL)
	{
		cb(dev, ok, ctx);
	}
}

/* USB MSC BBB 5.3.4 Reset Recovery sequence:
 * 1. Bulk-Only Mass Storage Reset (class control OUT, bRequest = 0xFF)
 * 2. CLEAR_FEATURE(ENDPOINT_HALT) on Bulk IN
 * 3. CLEAR_FEATURE(ENDPOINT_HALT) on Bulk OUT
 */
static void msc_bot_recovery_cb(usbh_dev_t *dev, uint8_t ep_addr,
		usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
	(void) ep_addr;
	(void) actual_len;
	usbh_msc_inst_t *const msc = (usbh_msc_inst_t*) ctx;
	if (msc == NULL || !msc->in_use)
	{
		return;
	}

	if (dev == NULL || !dev->connected)
	{
		msc_bot_finish(msc, false);
		return;
	}

	const msc_bot_phase_t phase = (msc_bot_phase_t) msc->bot_phase;

	if (phase == BOT_PHASE_CLEAR_DATA_HALT)
	{
		if (status != USBH_XFER_OK)
		{
			PRINTF("USBH MSC: CLEAR_HALT(data) failed (status=%u)\n",
					(unsigned) status);
			if (!msc_start_bot_reset(msc))
			{
				msc_bot_finish(msc, false);
			}
			return;
		}
		/* Data pipe unstalled: read CSW to complete the BOT transaction */
		if (!msc_submit_csw(msc, BOT_PHASE_CSW))
		{
			msc_bot_finish(msc, false);
		}
		return;
	}

	if (phase == BOT_PHASE_CLEAR_CSW_HALT)
	{
		if (status != USBH_XFER_OK)
		{
			PRINTF("USBH MSC: CLEAR_HALT(CSW) failed (status=%u)\n",
					(unsigned) status);
			if (!msc_start_bot_reset(msc))
			{
				msc_bot_finish(msc, false);
			}
			return;
		}
		/* Retry CSW exactly once per USB MSC BBB 5.3.3.1 */
		if (!msc_submit_csw(msc, BOT_PHASE_CSW_RETRY))
		{
			msc_bot_finish(msc, false);
		}
		return;
	}

	if (phase == BOT_PHASE_RESET)
	{
		if (status != USBH_XFER_OK)
		{
			PRINTF("USBH MSC: BOT Reset control status=%u, clearing pipes\n",
					(unsigned) status);
		}
		if (!msc_submit_clear_halt(msc, msc->ep_in, BOT_PHASE_RESET_CLEAR_IN))
		{
			msc_bot_finish(msc, false);
		}
		return;
	}

	if (phase == BOT_PHASE_RESET_CLEAR_IN)
	{
		if (status != USBH_XFER_OK)
		{
			PRINTF("USBH MSC: Reset CLEAR_HALT(IN) status=%u\n",
					(unsigned) status);
		}
		if (!msc_submit_clear_halt(msc, msc->ep_out, BOT_PHASE_RESET_CLEAR_OUT))
		{
			msc_bot_finish(msc, false);
		}
		return;
	}

	if (phase == BOT_PHASE_RESET_CLEAR_OUT)
	{
		if (status != USBH_XFER_OK)
		{
			PRINTF("USBH MSC: Reset CLEAR_HALT(OUT) status=%u\n",
					(unsigned) status);
		}
		PRINTF("USBH MSC: BOT Reset recovery complete\n");
		msc_bot_finish(msc, false);
		return;
	}

	msc_bot_finish(msc, false);
}

static void msc_bot_step_cb(usbh_dev_t *dev, uint8_t ep_addr,
		usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
	(void) ep_addr;
	usbh_msc_inst_t *const msc = (usbh_msc_inst_t*) ctx;
	if (msc == NULL || !msc->in_use)
	{
		return;
	}

	if (dev == NULL || !dev->connected)
	{
		msc_bot_finish(msc, false);
		return;
	}

	const msc_bot_phase_t phase = (msc_bot_phase_t) msc->bot_phase;

	if (status != USBH_XFER_OK)
	{
		PRINTF("USBH MSC: BOT error at phase %u (status=%u)\n",
				(unsigned) phase, (unsigned) status);

		if (status == USBH_XFER_STALL && phase == BOT_PHASE_DATA)
		{
			const uint8_t data_ep = msc->active_dir_in ?
					msc->ep_in : msc->ep_out;
			if (!msc_submit_clear_halt(msc, data_ep,
					BOT_PHASE_CLEAR_DATA_HALT))
			{
				msc_bot_finish(msc, false);
			}
			return;
		}

		if (status == USBH_XFER_STALL && phase == BOT_PHASE_CSW)
		{
			if (!msc_submit_clear_halt(msc, msc->ep_in,
					BOT_PHASE_CLEAR_CSW_HALT))
			{
				msc_bot_finish(msc, false);
			}
			return;
		}

		/* STALL on CBW, second STALL on CSW retry, or timeout/bus error -> BOT Reset */
		if (!msc_start_bot_reset(msc))
		{
			msc_bot_finish(msc, false);
		}
		return;
	}

	bool xfer_ok = false;
	if (phase == BOT_PHASE_CBW)
	{
		if (msc->active_data_len > 0U && msc->active_data_buf != NULL)
		{
			msc->bot_phase = BOT_PHASE_DATA;
			const uint8_t ep = msc->active_dir_in ? msc->ep_in : msc->ep_out;
			xfer_ok = usbh_bulk_xfer(dev, ep, msc->active_data_buf,
					msc->active_data_len, msc_bot_step_cb, msc);
		}
		else
		{
			xfer_ok = msc_submit_csw(msc, BOT_PHASE_CSW);
		}
	}
	else if (phase == BOT_PHASE_DATA)
	{
		xfer_ok = msc_submit_csw(msc, BOT_PHASE_CSW);
	}
	else if (phase == BOT_PHASE_CSW || phase == BOT_PHASE_CSW_RETRY)
	{
		const bool csw_valid = (actual_len == sizeof(msc->csw))
				&& (msc->csw.dSignature == CSW_SIGNATURE)
				&& (msc->csw.dTag == msc->cbw.dTag)
				&& (msc->csw.bStatus <= CSW_STATUS_PHASE_ERROR);

		if (!csw_valid || msc->csw.bStatus == CSW_STATUS_PHASE_ERROR)
		{
			PRINTF(
					"USBH MSC: Invalid CSW or Phase Error (len=%lu sig=%08lX tag=%08lX status=%u)\n",
					(unsigned long) actual_len,
					(unsigned long) msc->csw.dSignature,
					(unsigned long) msc->csw.dTag,
					(unsigned) msc->csw.bStatus);
			if (!msc_start_bot_reset(msc))
			{
				msc_bot_finish(msc, false);
			}
			return;
		}

		const bool cmd_ok = (msc->csw.bStatus == CSW_STATUS_PASSED);
		if (!cmd_ok)
		{
			PRINTF("USBH MSC: Command failed (CSW status=%u, residue=%lu)\n",
					(unsigned) msc->csw.bStatus,
					(unsigned long) msc->csw.dDataResidue);
		}
		msc_bot_finish(msc, cmd_ok);
		return;
	}

	if (!xfer_ok)
	{
		msc_bot_finish(msc, false);
	}
}

static void msc_init_fsm_next(usbh_msc_inst_t *msc, bool prev_ok)
{
	uint8_t cdb[16];
	memset(cdb, 0, sizeof(cdb));

	switch (msc->init_step)
	{
	case MSC_INIT_GET_MAX_LUN:
		PRINTF("USBH MSC: Max LUN = %u, sending INQUIRY...\n",
				(unsigned) msc->max_lun);
		msc->init_step = MSC_INIT_INQUIRY;
		cdb[0] = SCSI_OP_INQUIRY;
		cdb[4] = 36U;
		msc_submit_scsi(msc, cdb, 6U, true, msc->scratch, 36U, NULL, NULL);
		break;

	case MSC_INIT_INQUIRY:
		if (!prev_ok)
		{
			PRINTF("USBH MSC: INQUIRY failed\n");
			return;
		}
		memcpy(msc->vendor, &msc->scratch[8], 8U);
		msc->vendor[8] = '\0';
		memcpy(msc->product, &msc->scratch[16], 16U);
		msc->product[16] = '\0';
		PRINTF("USBH MSC: Vendor='%.8s' Product='%.16s'\n", msc->vendor,
				msc->product);

		msc->retry_cnt = 0;
		msc->init_step = MSC_INIT_TEST_UNIT_READY;
		cdb[0] = SCSI_OP_TEST_UNIT_READY;
		msc_submit_scsi(msc, cdb, 6U, false, NULL, 0U, NULL, NULL);
		break;

	case MSC_INIT_TEST_UNIT_READY:
		if (!prev_ok)
		{
			/* Unit may need REQUEST SENSE to clear Unit Attention after power-on */
			msc->init_step = MSC_INIT_REQUEST_SENSE;
			cdb[0] = SCSI_OP_REQUEST_SENSE;
			cdb[4] = 18U;
			msc_submit_scsi(msc, cdb, 6U, true, msc->scratch, 18U, NULL, NULL);
			return;
		}
		msc->init_step = MSC_INIT_READ_CAPACITY;
		cdb[0] = SCSI_OP_READ_CAPACITY_10;
		msc_submit_scsi(msc, cdb, 10U, true, msc->scratch, 8U, NULL, NULL);
		break;

	case MSC_INIT_REQUEST_SENSE:
		if (prev_ok)
		{
			PRINTF("USBH MSC: Sense Key=0x%02X ASC=0x%02X ASCQ=0x%02X\n",
					(unsigned) (msc->scratch[2] & 0x0FU),
					(unsigned) msc->scratch[12], (unsigned) msc->scratch[13]);
		}
		if (++msc->retry_cnt < 10U)
		{
			msc->init_step = MSC_INIT_TEST_UNIT_READY;
			cdb[0] = SCSI_OP_TEST_UNIT_READY;
			msc_submit_scsi(msc, cdb, 6U, false, NULL, 0U, NULL, NULL);
		}
		else
		{
			PRINTF("USBH MSC: Unit not ready after 10 retries\n");
		}
		break;

	case MSC_INIT_READ_CAPACITY:
		if (!prev_ok)
		{
			PRINTF("USBH MSC: READ CAPACITY (10) failed\n");
			return;
		}
		{
			const uint32_t last_lba = msc_get_be32(&msc->scratch[0]);
			msc->block_size = msc_get_be32(&msc->scratch[4]);

			if (last_lba == 0xFFFFFFFFUL)
			{
				msc->init_step = MSC_INIT_READ_CAPACITY16;
				cdb[0] = SCSI_OP_SERVICE_ACTION_IN16;
				cdb[1] = SCSI_SA_READ_CAPACITY_16;
				msc_put_be32(&cdb[10], 32U);
				msc_submit_scsi(msc, cdb, 16U, true, msc->scratch, 32U, NULL,
						NULL);
				return;
			}

			msc->use_cmd16 = false;
			msc->block_count = (uint64_t) last_lba + 1ULL;

			const uint64_t size_mb = (msc->block_count * (uint64_t) msc->block_size)
					/ (1024ULL * 1024ULL);
			PRINTF("USBH MSC: Capacity = %llu blocks x %lu bytes (%llu MB)\n",
					(unsigned long long) msc->block_count,
					(unsigned long) msc->block_size,
					(unsigned long long) size_mb);
		}

		msc_start_test_read_lba0(msc);
		break;

	case MSC_INIT_READ_CAPACITY16:
		if (!prev_ok)
		{
			PRINTF("USBH MSC: READ CAPACITY (16) failed\n");
			return;
		}
		{
			const uint64_t last_lba = msc_get_be64(&msc->scratch[0]);
			msc->block_size = msc_get_be32(&msc->scratch[8]);
			msc->block_count = last_lba + 1ULL;
			msc->use_cmd16 = true;

			const uint64_t size_mb = (msc->block_count * (uint64_t) msc->block_size)
					/ (1024ULL * 1024ULL);
			PRINTF(
					"USBH MSC: Capacity(16) = %llu blocks x %lu bytes (%llu MB)\n",
					(unsigned long long) msc->block_count,
					(unsigned long) msc->block_size,
					(unsigned long long) size_mb);
		}

		msc_start_test_read_lba0(msc);
		break;

	case MSC_INIT_TEST_READ_LBA0:
		if (prev_ok)
		{
			const uint16_t sig = (uint16_t) msc->scratch[510]
					| ((uint16_t) msc->scratch[511] << 8);
			PRINTF(
					"USBH MSC: LBA 0 read OK! BootSig=0x%04X, Bytes[0..3]=%02X %02X %02X %02X\n",
					(unsigned) sig, (unsigned) msc->scratch[0],
					(unsigned) msc->scratch[1], (unsigned) msc->scratch[2],
					(unsigned) msc->scratch[3]);
		}
		else
		{
			PRINTF("USBH MSC: LBA 0 test read failed\n");
		}
		msc->init_step = MSC_INIT_READY;
		msc->ready = true;
		PRINTF("USBH MSC: Device READY\n");
		break;

	default:
		break;
	}
}

static void msc_get_max_lun_cb(usbh_dev_t *dev, uint8_t ep_addr,
		usbh_xfer_status_t status, uint32_t actual_len, void *ctx)
{
	(void) ep_addr;
	usbh_msc_inst_t *const msc = (usbh_msc_inst_t*) ctx;
	if (msc == NULL || !msc->in_use || dev == NULL || !dev->connected)
	{
		return;
	}

	/* Single-LUN flash drives may STALL GET_MAX_LUN -> default to 0 */
	if (status == USBH_XFER_OK && actual_len >= 1U)
	{
		msc->max_lun = msc->scratch[0];
	}
	else
	{
		msc->max_lun = 0U;
	}

	msc_init_fsm_next(msc, true);
}

bool usbh_msc_probe(usbh_dev_t *dev, const uint8_t *cfg_desc, uint16_t cfg_len)
{
	if (dev == NULL || cfg_desc == NULL)
	{
		return false;
	}

	bool in_msc_ifc = false;
	uint8_t iface_num = 0;
	uint8_t ep_in = 0;
	uint8_t ep_out = 0;

	uint16_t pos = 0;
	while (pos + 2U <= cfg_len)
	{
		const uint8_t bLength = cfg_desc[pos];
		const uint8_t bType = cfg_desc[pos + 1U];
		if (bLength < 2U || (pos + bLength) > cfg_len)
		{
			break;
		}

		if (bType == 0x04U && bLength >= 9U) /* Interface Descriptor */
		{
			const uint8_t bIfcNum = cfg_desc[pos + 2U];
			const uint8_t bAltSet = cfg_desc[pos + 3U];
			const uint8_t bIfcClass = cfg_desc[pos + 5U];
			const uint8_t bIfcSub = cfg_desc[pos + 6U];
			const uint8_t bIfcProto = cfg_desc[pos + 7U];

			in_msc_ifc = (bAltSet == 0 && bIfcClass == USB_CLASS_MSC
					&& bIfcSub == MSC_SUBCLASS_SCSI
					&& bIfcProto == MSC_PROTO_BOT);
			if (in_msc_ifc)
			{
				iface_num = bIfcNum;
				ep_in = 0;
				ep_out = 0;
			}
		}
		else if (in_msc_ifc && bType == 0x05U && bLength >= 7U) /* Endpoint Descriptor */
		{
			const uint8_t ep_addr = cfg_desc[pos + 2U];
			const uint8_t bm_attr = cfg_desc[pos + 3U] & 0x03U;

			if (bm_attr == 0x02U) /* Bulk */
			{
				if (ep_addr & 0x80U)
					ep_in = ep_addr;
				else
					ep_out = ep_addr;

				if (ep_in != 0 && ep_out != 0)
				{
					break;
				}
			}
		}

		pos = (uint16_t) (pos + bLength);
	}

	if (ep_in == 0 || ep_out == 0)
	{
		return false;
	}

	usbh_msc_inst_t *msc = NULL;
	for (uint32_t i = 0; i < USBH_MSC_MAX_INSTANCES; i++)
	{
		if (!g_msc_pool[i].in_use)
		{
			msc = &g_msc_pool[i];
			break;
		}
	}
	if (msc == NULL)
	{
		return false;
	}

	memset(msc, 0, sizeof(*msc));
	msc->in_use = true;
	msc->dev = dev;
	msc->iface_num = iface_num;
	msc->ep_in = ep_in;
	msc->ep_out = ep_out;
	msc->init_step = MSC_INIT_GET_MAX_LUN;
	dev->msc_ctx = msc;

	PRINTF("USBH MSC: Probed addr=%u ifc=%u ep_in=0x%02X ep_out=0x%02X\n",
			(unsigned) dev->dev_addr, (unsigned) iface_num, (unsigned) ep_in,
			(unsigned) ep_out);

	msc->setup_pkt.bmRequestType = 0xA1U; /* Device-to-Host, Class, Interface */
	msc->setup_pkt.bRequest = MSC_REQ_GET_MAX_LUN;
	msc->setup_pkt.wValue = 0x0000U;
	msc->setup_pkt.wIndex = iface_num;
	msc->setup_pkt.wLength = 1U;

	usbh_control_xfer(dev, &msc->setup_pkt, msc->scratch, 1U,
			msc_get_max_lun_cb, msc);
	return true;
}

void usbh_msc_disconnect(usbh_dev_t *dev)
{
	if (dev == NULL || dev->msc_ctx == NULL)
	{
		return;
	}

	usbh_msc_inst_t *const msc = (usbh_msc_inst_t*) dev->msc_ctx;
	PRINTF("USBH MSC: Disconnected addr=%u\n", (unsigned) dev->dev_addr);

	IRQL_t old_irql;
	RiseIrql(IRQL_SYSTEM, &old_irql);

	msc->ready = false;
	msc->in_use = false;
	msc->dev = NULL;
	dev->msc_ctx = NULL;

	const usbh_msc_io_cb_t cb = msc->user_cb;
	void *const ctx = msc->user_ctx;
	msc->user_cb = NULL;
	msc->user_ctx = NULL;
	msc->bot_phase = BOT_PHASE_IDLE;

	LowerIrql(old_irql);

	/* Wake up any blocked user-mode caller immediately */
	if (cb != NULL)
	{
		cb(dev, false, ctx);
	}
}

/* ============================================================================
 * Public Block I/O & Query API
 * ============================================================================ */

bool usbh_msc_is_ready(uint8_t lun_idx)
{
	return (lun_idx < USBH_MSC_MAX_INSTANCES) && g_msc_pool[lun_idx].in_use
			&& g_msc_pool[lun_idx].ready;
}

uint64_t usbh_msc_get_sector_count(uint8_t lun_idx)
{
	return usbh_msc_is_ready(lun_idx) ? g_msc_pool[lun_idx].block_count : 0ULL;
}

uint32_t usbh_msc_get_sector_size(uint8_t lun_idx)
{
	return usbh_msc_is_ready(lun_idx) ?
			g_msc_pool[lun_idx].block_size : USBH_MSC_SECTOR_SIZE;
}

bool usbh_msc_read_sectors(uint8_t lun_idx, usbh_lba_t lba, uint16_t count,
		void *buf, usbh_msc_io_cb_t cb, void *ctx)
{
	if (!usbh_msc_is_ready(lun_idx) || buf == NULL || count == 0U)
	{
		return false;
	}

	usbh_msc_inst_t *const msc = &g_msc_pool[lun_idx];
	if (lba >= msc->block_count || (uint64_t) count > (msc->block_count - lba))
	{
		return false;
	}

	uint8_t cdb[16];
	const uint8_t cdb_len = msc_fill_rw_cdb(msc, false, lba, count, cdb);

	return msc_submit_scsi(msc, cdb, cdb_len, true, buf,
			(uint32_t) count * msc->block_size, cb, ctx);
}

bool usbh_msc_write_sectors(uint8_t lun_idx, usbh_lba_t lba, uint16_t count,
		const void *buf, usbh_msc_io_cb_t cb, void *ctx)
{
	if (!usbh_msc_is_ready(lun_idx) || buf == NULL || count == 0U)
	{
		return false;
	}

	usbh_msc_inst_t *const msc = &g_msc_pool[lun_idx];
	if (lba >= msc->block_count || (uint64_t) count > (msc->block_count - lba))
	{
		return false;
	}

	uint8_t cdb[16];
	const uint8_t cdb_len = msc_fill_rw_cdb(msc, true, lba, count, cdb);

	return msc_submit_scsi(msc, cdb, cdb_len, false, (void*) buf,
			(uint32_t) count * msc->block_size, cb, ctx);
}
#endif
