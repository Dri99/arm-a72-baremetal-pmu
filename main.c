#include <stdint.h>
#include <stddef.h>
#include "arch_io.h"

#define NS16550_UART_REGS		0xFF1A0000UL
#define NS16550_UART_REGSIZE	4
#define NS16550_UART_CLOCK		24000000	/* 24 MHz clock */
#define UART2_BASE 0xFF1A0000UL
#define BAUDRATE 1500000

#define UART_THR   0x00  // Transmit holding
#define UART_LSR   0x14  // Line status
#define LSR_THRE   (1 << 5)

typedef unsigned int err_t;

#define EOK				0
#define EBUSY			1
#define ENOSYS			2
#define EINVAL			3
#define ESTATE			4

static inline void mmio_write(uintptr_t addr, uint32_t val)
{
    *(volatile uint32_t *)addr = val;
}

static inline uint32_t mmio_read(uintptr_t addr)
{
    return *(volatile uint32_t *)addr;
}

/* register accessors */
static inline uint32_t rd(unsigned long reg)
{
#if NS16550_UART_REGSIZE == 4
	return read32(io_ptr(NS16550_UART_REGS, reg * NS16550_UART_REGSIZE));
#else /* NS16550_UART_REGSIZE == 1 */
	return read8(io_ptr(NS16550_UART_REGS, reg * NS16550_UART_REGSIZE));
#endif
}

static inline void wr(unsigned long reg, uint32_t val)
{
#if NS16550_UART_REGSIZE == 4
	write32(io_ptr(NS16550_UART_REGS, reg * NS16550_UART_REGSIZE), val);
#else /* NS16550_UART_REGSIZE == 1 */
	write8(io_ptr(NS16550_UART_REGS, reg * NS16550_UART_REGSIZE), val);
#endif
}

static void uart_putc(char c)
{
    while (!(mmio_read(UART2_BASE + UART_LSR) & LSR_THRE))
        ;
    mmio_write(UART2_BASE + UART_THR, c);
}

err_t bsp_putc(int c)
{
	/* poll until transmitter is empty */
	while ((rd(5) & 0x20) == 0) {
		return EBUSY;
	}

	wr(0, c & 0xffu);
	return EOK;
}

err_t bsp_getc(int *c)
{
	/* poll until receiver is not empty */
	if ((rd(5) & 0x01) == 0) {
		return EBUSY;
	}

	*c = rd(0) & 0xffu;
	return EOK;
}

static void uart_puts(const char *s)
{
    while (*s) {
        if (*s == '\n')
            while (bsp_putc('\r') != EOK){}

        while (bsp_putc(*s) != EOK){}
		s++;
    }
}


static inline uint64_t read_pmccntr(void)
{
    uint64_t v;
    asm volatile ("mrs %0, PMCCNTR_EL0" : "=r"(v));
    return v;
}



void serial_init(unsigned int baudrate)
{
#ifndef NS16550_UART_KEEPBAUD
	unsigned int div;

	/* standard sequence for NS16550 UART */

	/* disable all interrupts */
	wr(1, 0);

	/* enable DLAB, set baudrate */
	div = (NS16550_UART_CLOCK + (baudrate * 16) / 2) / (baudrate * 16);
	wr(3, 0x80);
	wr(0, div & 0xff);
	wr(1, div >> 8);

	/* 8n1 mode */
	wr(3, 0x03);
	/* enable FIFO, 14 byte threshold */
	wr(2, 0xc7);

	/* clear pending status bits */
	rd(5);
#endif

	(void)baudrate;
}

int main(void)
{
    serial_init(BAUDRATE);
    uart_puts("Bare-metal RK3399\n");
	
    uint64_t c = read_pmccntr();

    uart_puts("PMCCNTR=");
    // crude hex print
    for (int i = 60; i >= 0; i -= 4) {
        int d = (c >> i) & 0xf;
        uart_putc(d < 10 ? '0' + d : 'a' + d - 10);
    }
    uart_putc('\n');

        
    // asm volatile(
    //     "ldr x0, =0x84000009   // PSCI_SYSTEM_RESET\n"
    //     "hvc #0"
    //     :
    //     :
    //     :"x0");
    while (1)
        asm volatile("wfe");
}