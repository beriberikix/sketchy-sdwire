#pragma once
#include <stdbool.h>
#include <stdint.h>

// Present/remove the medium to the USB host. Removing reports "medium not present";
// re-presenting reports UNIT ATTENTION "medium may have changed" once, so the host
// drops its cache and re-reads the partition table.
void msc_disk_set_present(bool present);
bool msc_disk_present(void);

typedef struct {
    uint64_t rd_bytes, wr_bytes;
    uint64_t rd_us, wr_us;      // time spent inside read10/write10 callbacks
    uint32_t io_errors;
} msc_stats_t;
const msc_stats_t *msc_stats(void);
void msc_reset_stats(void);
