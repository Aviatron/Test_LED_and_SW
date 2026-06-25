/*
 * rk3568_gpio_test.c
 *
 * LEDs  : GPIO0_C3 (bit19), C4 (bit20), C5 (bit21), C7 (bit23)
 * Switches: GPIO1_B2 (bit10), GPIO3_D0/D1/D2 (bit24/25/26), GPIO3_C6/C7 (bit22/23)
 *
 * Build:
 *   aarch64-unknown-nto-qnx7.1.0-gcc -o rk3568_gpio_test rk3568_gpio_test.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/neutrino.h>

/* ── Physical base addresses ──────────────────────────────────────────────── */
#define GPIO0_PHYS  0xFDD60000UL   /* GPIO0: LED pins (port C) */
#define GPIO1_PHYS  0xFE740000UL   /* GPIO1: switch 1B2       */
#define GPIO3_PHYS  0xFE760000UL   /* GPIO3: switches 3C/3D   */
#define GPIO_SIZE   0x1000

/* ── Register offsets (RK3568 GPIO controller) ────────────────────────────── */
#define GPIO_DR_L    0x0000  /* data   GPIO[15:0]  write-with-mask */
#define GPIO_DR_H    0x0004  /* data   GPIO[31:16] write-with-mask */
#define GPIO_DDR_L   0x0008  /* dir    GPIO[15:0]  1=output        */
#define GPIO_DDR_H   0x000C  /* dir    GPIO[31:16] 1=output        */
#define GPIO_EXT     0x0070  /* read   GPIO[31:0]  actual pin state */

/* ── Bit positions within the bank (port A=0-7, B=8-15, C=16-23, D=24-31) ── */
/* LEDs — GPIO0, port C, all in the "high" half [31:16] → DR_H bits [15:0] */
#define LED_C3   (1u << (19 - 16))   /* GPIO0_C3 */
#define LED_C4   (1u << (20 - 16))   /* GPIO0_C4 */
#define LED_C5   (1u << (21 - 16))   /* GPIO0_C5 */
#define LED_C7   (1u << (23 - 16))   /* GPIO0_C7 */
#define LED_ALL  (LED_C3 | LED_C4 | LED_C5 | LED_C7)

/* Switches — GPIO1 (low half, DDR_L) */
#define SW_1B2_BIT   10u   /* GPIO1_B2 */

/* Switches — GPIO3 (high half, DDR_H; EXT_PORT full 32-bit) */
#define SW_3C6_BIT   22u   /* GPIO3_C6 */
#define SW_3C7_BIT   23u   /* GPIO3_C7 */
#define SW_3D0_BIT   24u   /* GPIO3_D0 */
#define SW_3D1_BIT   25u   /* GPIO3_D1 */
#define SW_3D2_BIT   26u   /* GPIO3_D2 */

/* Masks for DDR_H of GPIO3 (within [15:0] of the write-with-mask register) */
#define SW3_DDR_H_MASK  ((1u << (SW_3C6_BIT - 16)) | \
                         (1u << (SW_3C7_BIT - 16)) | \
                         (1u << (SW_3D0_BIT - 16)) | \
                         (1u << (SW_3D1_BIT - 16)) | \
                         (1u << (SW_3D2_BIT - 16)))

/* ── Helpers ──────────────────────────────────────────────────────────────── */

static inline void writel(void *base, uint32_t off, uint32_t val)
{
    *(volatile uint32_t *)((uint8_t *)base + off) = val;
}

static inline uint32_t readl(void *base, uint32_t off)
{
    return *(volatile uint32_t *)((uint8_t *)base + off);
}

/*
 * Write-with-mask: bits [31:16] = write-enable mask, bits [15:0] = data.
 * A mask bit of 1 means "update this bit"; 0 means "leave unchanged".
 */
static inline void gpio_masked_write(void *base, uint32_t off,
                                     uint16_t mask, uint16_t data)
{
    writel(base, off, ((uint32_t)mask << 16) | (data & mask));
}

static void *map_gpio(uintptr_t phys)
{
    void *p = mmap_device_memory(NULL, GPIO_SIZE,
                                  PROT_READ | PROT_WRITE | PROT_NOCACHE,
                                  0, phys);
    if (p == MAP_FAILED) {
        fprintf(stderr, "mmap_device_memory(0x%08lx) failed\n", phys);
        exit(1);
    }
    return p;
}

/* ── Main ──────────────────────────────────────────────────────────────────── */

int main(void)
{
    if (ThreadCtl(_NTO_TCTL_IO, 0) == -1) {
        perror("ThreadCtl(_NTO_TCTL_IO)");
        return 1;
    }

    void *gpio0 = map_gpio(GPIO0_PHYS);
    void *gpio1 = map_gpio(GPIO1_PHYS);
    void *gpio3 = map_gpio(GPIO3_PHYS);

    /* ── Set LED pins as outputs (DDR_H bit=1) ─────────────────────────────── */
    gpio_masked_write(gpio0, GPIO_DDR_H, LED_ALL, LED_ALL);

    /* ── Set switch pins as inputs (DDR bit=0) ─────────────────────────────── */
    gpio_masked_write(gpio1, GPIO_DDR_L, (1u << SW_1B2_BIT), 0);
    gpio_masked_write(gpio3, GPIO_DDR_H, SW3_DDR_H_MASK, 0);

    printf("RK3568 GPIO test  —  Ctrl+C to quit\n\n");

    int step = 0;
    /* Blink patterns: cycle through each LED individually, then all together */
    static const uint16_t patterns[] = {
        LED_C3, LED_C4, LED_C5, LED_C7, LED_ALL, 0
    };
    const int n_patterns = (int)(sizeof(patterns) / sizeof(patterns[0]));

    for (;;) {
        /* ── Drive LEDs ─────────────────────────────────────────────────── */
        uint16_t leds = patterns[step % n_patterns];
        gpio_masked_write(gpio0, GPIO_DR_H, LED_ALL, leds);

        /* ── Read switches ──────────────────────────────────────────────── */
        uint32_t ext1 = readl(gpio1, GPIO_EXT);
        uint32_t ext3 = readl(gpio3, GPIO_EXT);

        int sw_1b2 = (ext1 >> SW_1B2_BIT) & 1;
        int sw_3d2 = (ext3 >> SW_3D2_BIT) & 1;
        int sw_3d1 = (ext3 >> SW_3D1_BIT) & 1;
        int sw_3d0 = (ext3 >> SW_3D0_BIT) & 1;
        int sw_3c7 = (ext3 >> SW_3C7_BIT) & 1;
        int sw_3c6 = (ext3 >> SW_3C6_BIT) & 1;

        printf("LEDs: C3=%d C4=%d C5=%d C7=%d | "
               "SW: 1B2=%d  3D2=%d 3D1=%d 3D0=%d  3C7=%d 3C6=%d\r",
               (leds >> (19-16)) & 1,
               (leds >> (20-16)) & 1,
               (leds >> (21-16)) & 1,
               (leds >> (23-16)) & 1,
               sw_1b2, sw_3d2, sw_3d1, sw_3d0, sw_3c7, sw_3c6);
        fflush(stdout);

        step++;
        usleep(500000);   /* 500 ms per step */
    }

    /* unreachable, but tidy */
    munmap(gpio0, GPIO_SIZE);
    munmap(gpio1, GPIO_SIZE);
    munmap(gpio3, GPIO_SIZE);
    return 0;
}
