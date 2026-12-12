/**
 * @file btstack_hftrx_link_key_db.c
 * @brief Non-volatile Classic Bluetooth Link Key database (btstack_link_key_db_t)
 *        for ua1arn/hftrx (branch develop).
 *
 * Stores up to NVM_NUM_LINK_KEYS paired devices (BD_ADDR + 16-byte Link Key + Link Key Type)
 * in a compact CRC32-protected table backed by weak NVRAM/FRAM hooks:
 *   - hftrx_bt_nvm_read()
 *   - hftrx_bt_nvm_write()
 *
 * Bind those two functions to hftrx NVRAM/FRAM read/write routines (e.g., save_i2c /
 * fram_read / fram_write) to persist Bluetooth pairings across power cycles.
 */

#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include "btstack.h"
#include "btstack_hftrx_audio_spp.h"

#ifndef NVM_NUM_LINK_KEYS
#define NVM_NUM_LINK_KEYS 16
#endif

#define HFTRX_BT_LINK_KEY_MAGIC   0x48464254u /* "HFBT" */
#define HFTRX_BT_LINK_KEY_VERSION 1u

typedef struct {
    uint8_t         valid;
    bd_addr_t       bd_addr;
    link_key_t      link_key;
    link_key_type_t link_key_type;
    uint32_t        sequence; /* LRU counter for eviction when table is full */
} hftrx_bt_link_key_entry_t;

typedef struct {
    uint32_t                  magic;
    uint16_t                  version;
    uint16_t                  max_entries;
    uint32_t                  seq_counter;
    hftrx_bt_link_key_entry_t entries[NVM_NUM_LINK_KEYS];
    uint32_t                  crc32;
} hftrx_bt_link_key_store_t;

static hftrx_bt_link_key_store_t link_key_store;
static uint8_t                   link_key_db_initialized = 0;

/* ============================================================================
 * WEAK DEFAULT NVM BACKEND HOOKS (OVERRIDE IN HFTRX NVRAM / FRAM MODULE)
 * ============================================================================ */

__attribute__((weak)) uint32_t hftrx_bt_nvm_read(void *dst, uint32_t max_len) {
    (void)dst;
    (void)max_len;
    return 0u; /* Default: no persisted image yet */
}

__attribute__((weak)) int hftrx_bt_nvm_write(const void *src, uint32_t len) {
    (void)src;
    (void)len;
    return 0;
}

/* ============================================================================
 * INTERNAL CRC32 & SERIALIZATION HELPERS
 * ============================================================================ */

static uint32_t hftrx_bt_crc32(const void *data, size_t len) {
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; ++i) {
        crc ^= p[i];
        for (uint8_t b = 0; b < 8u; ++b) {
            uint32_t mask = (uint32_t)(-(int32_t)(crc & 1u));
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static void hftrx_bt_store_reset(void) {
    memset(&link_key_store, 0, sizeof(link_key_store));
    link_key_store.magic       = HFTRX_BT_LINK_KEY_MAGIC;
    link_key_store.version     = HFTRX_BT_LINK_KEY_VERSION;
    link_key_store.max_entries = NVM_NUM_LINK_KEYS;
    link_key_store.seq_counter = 1u;
}

static void hftrx_bt_store_flush(void) {
    link_key_store.magic       = HFTRX_BT_LINK_KEY_MAGIC;
    link_key_store.version     = HFTRX_BT_LINK_KEY_VERSION;
    link_key_store.max_entries = NVM_NUM_LINK_KEYS;
    link_key_store.crc32       = hftrx_bt_crc32(&link_key_store, offsetof(hftrx_bt_link_key_store_t, crc32));
    (void)hftrx_bt_nvm_write(&link_key_store, (uint32_t)sizeof(link_key_store));
}

static void hftrx_bt_store_load(void) {
    hftrx_bt_store_reset();

    hftrx_bt_link_key_store_t tmp;
    uint32_t rd = hftrx_bt_nvm_read(&tmp, (uint32_t)sizeof(tmp));
    if (rd != (uint32_t)sizeof(tmp)) {
        return;
    }

    if ((tmp.magic != HFTRX_BT_LINK_KEY_MAGIC) ||
        (tmp.version != HFTRX_BT_LINK_KEY_VERSION) ||
        (tmp.max_entries != NVM_NUM_LINK_KEYS)) {
        return;
    }

    uint32_t expected_crc = hftrx_bt_crc32(&tmp, offsetof(hftrx_bt_link_key_store_t, crc32));
    if (tmp.crc32 != expected_crc) {
        return;
    }

    memcpy(&link_key_store, &tmp, sizeof(link_key_store));
}

/* ============================================================================
 * BTSTACK_LINK_KEY_DB_T IMPLEMENTATION
 * ============================================================================ */

static void db_open(void) {
    if (!link_key_db_initialized) {
        hftrx_bt_store_load();
        link_key_db_initialized = 1u;
    }
}

static void db_set_local_bd_addr(bd_addr_t bd_addr) {
    (void)bd_addr;
}

static void db_close(void) {
    /* Nothing to close */
}

static int db_get_link_key(bd_addr_t bd_addr, link_key_t link_key, link_key_type_t *link_key_type) {
    db_open();
    for (uint16_t i = 0; i < NVM_NUM_LINK_KEYS; ++i) {
        hftrx_bt_link_key_entry_t *e = &link_key_store.entries[i];
        if (e->valid && (memcmp(e->bd_addr, bd_addr, sizeof(bd_addr_t)) == 0)) {
            memcpy(link_key, e->link_key, sizeof(link_key_t));
            if (link_key_type != NULL) {
                *link_key_type = e->link_key_type;
            }
            return 1;
        }
    }
    return 0;
}

static void db_put_link_key(bd_addr_t bd_addr, link_key_t link_key, link_key_type_t link_key_type) {
    db_open();

    int free_idx   = -1;
    int oldest_idx = 0;
    uint32_t min_seq = 0xFFFFFFFFu;

    for (uint16_t i = 0; i < NVM_NUM_LINK_KEYS; ++i) {
        hftrx_bt_link_key_entry_t *e = &link_key_store.entries[i];
        if (e->valid) {
            if (memcmp(e->bd_addr, bd_addr, sizeof(bd_addr_t)) == 0) {
                memcpy(e->link_key, link_key, sizeof(link_key_t));
                e->link_key_type = link_key_type;
                e->sequence      = ++link_key_store.seq_counter;
                hftrx_bt_store_flush();
                return;
            }
            if (e->sequence < min_seq) {
                min_seq    = e->sequence;
                oldest_idx = (int)i;
            }
        } else if (free_idx < 0) {
            free_idx = (int)i;
        }
    }

    int target_idx = (free_idx >= 0) ? free_idx : oldest_idx;
    hftrx_bt_link_key_entry_t *slot = &link_key_store.entries[target_idx];
    slot->valid         = 1u;
    memcpy(slot->bd_addr, bd_addr, sizeof(bd_addr_t));
    memcpy(slot->link_key, link_key, sizeof(link_key_t));
    slot->link_key_type = link_key_type;
    slot->sequence      = ++link_key_store.seq_counter;

    hftrx_bt_store_flush();
}

static void db_delete_link_key(bd_addr_t bd_addr) {
    db_open();
    for (uint16_t i = 0; i < NVM_NUM_LINK_KEYS; ++i) {
        hftrx_bt_link_key_entry_t *e = &link_key_store.entries[i];
        if (e->valid && (memcmp(e->bd_addr, bd_addr, sizeof(bd_addr_t)) == 0)) {
            memset(e, 0, sizeof(*e));
            hftrx_bt_store_flush();
            return;
        }
    }
}

static int db_iterator_init(btstack_link_key_iterator_t *it) {
    db_open();
    it->context = (void *)(uintptr_t)0u;
    return 1;
}

static int db_iterator_get_next(btstack_link_key_iterator_t *it, bd_addr_t bd_addr, link_key_t link_key, link_key_type_t *link_key_type) {
    uintptr_t idx = (uintptr_t)it->context;
    while (idx < NVM_NUM_LINK_KEYS) {
        const hftrx_bt_link_key_entry_t *e = &link_key_store.entries[idx++];
        if (e->valid) {
            it->context = (void *)idx;
            memcpy(bd_addr, e->bd_addr, sizeof(bd_addr_t));
            memcpy(link_key, e->link_key, sizeof(link_key_t));
            if (link_key_type != NULL) {
                *link_key_type = e->link_key_type;
            }
            return 1;
        }
    }
    it->context = (void *)idx;
    return 0;
}

static void db_iterator_done(btstack_link_key_iterator_t *it) {
    (void)it;
}

static const btstack_link_key_db_t hftrx_bt_link_key_db = {
    .open             = &db_open,
    .set_local_bd_addr= &db_set_local_bd_addr,
    .close            = &db_close,
    .get_link_key     = &db_get_link_key,
    .put_link_key     = &db_put_link_key,
    .delete_link_key  = &db_delete_link_key,
    .iterator_init    = &db_iterator_init,
    .iterator_get_next= &db_iterator_get_next,
    .iterator_done    = &db_iterator_done,
};

const btstack_link_key_db_t *hftrx_bt_link_key_db_instance(void) {
    return &hftrx_bt_link_key_db;
}

_Static_assert(sizeof(hftrx_bt_link_key_store_t) == HFTRX_BT_NVM_STORAGE_SIZE,
               "FRAM slot size mismatch with hftrx_bt_link_key_store_t");

