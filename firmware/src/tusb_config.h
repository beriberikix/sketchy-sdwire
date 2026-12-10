#pragma once

#define CFG_TUSB_RHPORT0_MODE (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)
#ifndef CFG_TUSB_OS
#define CFG_TUSB_OS OPT_OS_PICO
#endif
#define CFG_TUSB_MEM_ALIGN __attribute__((aligned(4)))
#define CFG_TUD_ENDPOINT0_SIZE 64

#define CFG_TUD_CDC 2   // 0: control, 1: DUT console bridge
#define CFG_TUD_MSC 1
#define CFG_TUD_HID 0
#define CFG_TUD_MIDI 0
#define CFG_TUD_VENDOR 0

#define CFG_TUD_CDC_RX_BUFSIZE 256
#define CFG_TUD_CDC_TX_BUFSIZE 512
#define CFG_TUD_CDC_EP_BUFSIZE 64

// MSC transfer buffer: one read10/write10 callback moves up to this many bytes.
// 32 KiB = 64 sectors per SDIO multi-block transfer. Tunable for the RAM experiment.
#ifndef MSC_BUF_BYTES
#define MSC_BUF_BYTES (32 * 1024)
#endif
#define CFG_TUD_MSC_EP_BUFSIZE MSC_BUF_BYTES
