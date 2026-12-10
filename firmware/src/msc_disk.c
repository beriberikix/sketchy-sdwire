// TinyUSB MSC <-> sd_card glue. Single LUN.
#include <string.h>

#include "msc_disk.h"
#include "pico/stdlib.h"
#include "sd_card.h"
#include "tusb.h"

static bool s_present;
static bool s_changed;  // report UNIT ATTENTION once after re-insert
static msc_stats_t s_st;

void msc_disk_set_present(bool p) {
    if (p && !s_present) s_changed = true;
    s_present = p;
}
bool msc_disk_present(void) { return s_present; }
const msc_stats_t *msc_stats(void) { return &s_st; }
void msc_reset_stats(void) { memset(&s_st, 0, sizeof(s_st)); }

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8], uint8_t product_id[16], uint8_t product_rev[4]) {
    (void)lun;
    memcpy(vendor_id, "sketchy ", 8);
    memcpy(product_id, "SD mux          ", 16);
    memcpy(product_rev, "0.1 ", 4);
}

bool tud_msc_test_unit_ready_cb(uint8_t lun) {
    if (!s_present || !sd_ready()) {
        tud_msc_set_sense(lun, SCSI_SENSE_NOT_READY, 0x3A, 0x00);  // MEDIUM NOT PRESENT
        return false;
    }
    if (s_changed) {
        s_changed = false;
        tud_msc_set_sense(lun, SCSI_SENSE_UNIT_ATTENTION, 0x28, 0x00);  // MEDIUM MAY HAVE CHANGED
        return false;
    }
    return true;
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t *block_count, uint16_t *block_size) {
    (void)lun;
    uint64_t n = (s_present && sd_ready()) ? sd_info()->blocks : 0;
    *block_count = n > 0xFFFFFFFFu ? 0xFFFFFFFFu : (uint32_t)n;
    *block_size = SD_BLOCK_SIZE;
}

bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power_condition, bool start, bool load_eject) {
    (void)lun; (void)power_condition; (void)start; (void)load_eject;
    return true;  // eject from the host is accepted but the mux only moves on CDC command
}

bool tud_msc_is_writable_cb(uint8_t lun) { (void)lun; return true; }

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset, void *buffer, uint32_t bufsize) {
    if (!s_present || offset || bufsize % SD_BLOCK_SIZE) {
        tud_msc_set_sense(lun, SCSI_SENSE_NOT_READY, 0x3A, 0x00);
        return -1;
    }
    uint64_t t0 = time_us_64();
    int rc = sd_read_blocks(buffer, lba, bufsize / SD_BLOCK_SIZE);
    s_st.rd_us += time_us_64() - t0;
    if (rc) {
        s_st.io_errors++;
        tud_msc_set_sense(lun, SCSI_SENSE_MEDIUM_ERROR, 0x11, 0x00);  // UNRECOVERED READ ERROR
        return -1;
    }
    s_st.rd_bytes += bufsize;
    return (int32_t)bufsize;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset, uint8_t *buffer, uint32_t bufsize) {
    if (!s_present || offset || bufsize % SD_BLOCK_SIZE) {
        tud_msc_set_sense(lun, SCSI_SENSE_NOT_READY, 0x3A, 0x00);
        return -1;
    }
    uint64_t t0 = time_us_64();
    int rc = sd_write_blocks(buffer, lba, bufsize / SD_BLOCK_SIZE);
    s_st.wr_us += time_us_64() - t0;
    if (rc) {
        s_st.io_errors++;
        tud_msc_set_sense(lun, SCSI_SENSE_MEDIUM_ERROR, 0x0C, 0x00);  // WRITE ERROR
        return -1;
    }
    s_st.wr_bytes += bufsize;
    return (int32_t)bufsize;
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const scsi_cmd[16], void *buffer, uint16_t bufsize) {
    (void)buffer; (void)bufsize;
    switch (scsi_cmd[0]) {
        case 0x35:  // SYNCHRONIZE CACHE(10): we have no write cache, just wait for the card
            return sd_sync() == 0 ? 0 : -1;
        default:
            tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);
            return -1;
    }
}
