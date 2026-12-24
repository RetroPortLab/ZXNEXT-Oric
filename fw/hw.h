// NEXTOric control processor: hardware registers (see next/host_soc.v)
#ifndef HW_H
#define HW_H

#include <stdint.h>

#define REG(n) (*(volatile uint32_t *)(0x10000000u + ((n) << 2)))

#define HOST_CTRL   REG(0x00)   // bit2 OSD
#define HOST_UIO  1
#define HOST_FPGA 2
#define HOST_OSD  4
#define HOST_DATA   REG(0x01)   // write: an OSD byte/word
#define SPI_DATA    REG(0x02)   // write: send byte; read: [8] busy, [7:0] rx
#define SPI_CTRL    REG(0x03)   // [0] SD CS (1 = deselect), [1] card, [2] flash (CS, clock and MISO), [15:8] divider
#define PS2_KBD     REG(0x04)   // read: [8] valid, [7:0] byte (pops)
#define PS2_MOUSE   REG(0x05)
#define KEYB_LO     REG(0x06)   // Next membrane matrix bits 0..31
#define KEYB_HI     REG(0x07)   // bits 32..55
#define PS2_LINES   REG(0x0A)   // write [3:2] data low, [1:0] clk low; read [3:2] data, [1:0] clk
#define UART        REG(0x0B)   // write byte / read [0] busy
#define MISC        REG(0x0C)   // [1] 15 kHz RGB on VGA, [2] DVI (no HDMI audio), [7] reboot to the Next
#define INPUTS      REG(0x0D)   // [5:0] joy L, [13:8] joy R, [18:16] buttons
#define MS_TIMER    REG(0x0E)   // milliseconds since power-on
#define DL_ADDR     REG(0x0F)   // the SRAM: word address
#define DL_DATA     REG(0x10)   // the SRAM: a word there (the address steps)
#define DL_BUSY     REG(0x11)   // [0] a word written or read is still on its way
#define POST        REG(0x12)   // status code
#define SPI_BURST   REG(0x18)   // write: receive N bytes (0xFF out); read: next 32-bit word, first byte in [7:0]
#define JOY_RAW     REG(0x1A)   // [5:0] joy L, [10:6] L: Z Y X A Start, [16:11] joy R, [21:17] R: Z Y X A Start, [22] L Mode, [23] R Mode
#define VIDEO       REG(0x1B)   // [1:0] scanlines, [3] 4:3, [14] 720p
#define CORE_CFG    REG(0x1C)
#define CORE_STAT   REG(0x1D)   // [7:0] save state message, [8] toggles with it, [9] tape loaded, [10] disk light, [11] cassette motor, [12] save states allowed
#define CORE_STAT2  REG(0x1E)   // [8:0] the picture's lines a frame
#define SPI_CRC     REG(0x1F)   // read: [0] the last burst (data + its 2 CRC bytes) failed CRC16
#define KEY         REG(0x20)   // [9] pressed, [8] E0, [7:0] PS/2 set 2 code
#define BLK_REQ     REG(0x22)   // [11:8] write, [3:0] read: a bit per drive
#define BLK_SEL     REG(0x23)   // [1:0] drive, [8] ack
#define BLK_LBA     REG(0x24)   // a 512-byte block, or with BLK_SECTOR: [16] side, [15:8] track, [7:0] sector (rtl/wd1793.sv)
#define BLK_SECTOR  (1u << 31)
#define BLK_NTH     (1u << 18)  // the n-th ID on the track, n in [7:0]
#define BLK_2ND     (1u << 17)  // the second 512 bytes of a 1024-byte sector
#define BLK_RES     REG(0x29)   // a sector request's result: BLK_FOUND, [25:24] size code, its ID's [23:16] track, [15:8] side, [7:0] sector
#define BLK_FOUND   (1u << 31)
#define BLK_DATA    REG(0x25)   // a byte in / out of the drive's buffer
#define IMG_MOUNT   REG(0x26)   // [1:0] drive, [8] read only (size first)
#define IMG_SIZE    REG(0x27)
#define SRAM_RD     REG(0x2B)   // write: read the word at DL_ADDR; read: the word (the address steps)
#define DL_LAST     REG(0x2C)   // a download's last byte
#define CORE_STAT3  REG(0x28)   // [17:0] bytes the Oric has saved to tape, counting round SRAM_SAVE
#define CORE_CFG2   REG(0x2D)   // [7:0] the pad buttons that are Fire, [11:8] the directions that give keys (right left down up)

#define BTN_DRIVE  (1u << 16)   // "Drive" / DivMMC button
#define BTN_NMI    (1u << 17)   // NMI / Multiface button
#define BTN_RESET  (1u << 18)

// core_cfg (next/oricnext_core.v)
#define CC_RUN        (1u << 0)
#define CC_MODEL(m)   ((uint32_t)(m) << 1)
#define CC_TAPE(m)    ((uint32_t)(m) << 3)
#define CC_NOAUTORUN  (1u << 5)
#define CC_NONAMEREW  (1u << 6)
#define CC_JOYIF(m)   ((uint32_t)(m) << 7)
#define CC_FDC(m)     ((uint32_t)(m) << 9)
#define CC_STEREO(m)  ((uint32_t)(m) << 11)
#define CC_TAPEVOL(m) ((uint32_t)(m) << 13)
#define CC_DL         (1u << 15)
#define CC_DL_SNA     (1u << 16)
#define CC_MDPAD      (1u << 17)
#define CC_JOYSWAP    (1u << 18)
#define CC_LOWPASS(m) ((uint32_t)(m) << 19)
#define CC_DISKWP     (1u << 21)
#define CC_REWIND     (1u << 22)
#define CC_JOYOFF     (1u << 23)
#define CC_GROW       (1u << 24)  // with CC_DL: the tape has got longer

// SRAM (word addresses: next/oricnext_core.v)
#define SRAM_FC     0x000000u   // the file cache (192 KB)
#define SRAM_ROM(n) (0x020000u + (uint32_t)(n) * 0x2000u)
#define SRAM_SS(n)  (0x040000u + (uint32_t)(n) * 0x10000u)
#define SRAM_SAVE   0x080000u   // the bytes saved to tape
#define SAVE_BYTES  0x40000u    // ... 256 KB of them, round and round

static inline uint32_t millis(void) { return MS_TIMER; }
void delay_ms(uint32_t ms);

#endif
