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

static inline uint64_t divide_by_10(uint64_t n, unsigned int *rem)
{
	/* divide by 10 algorithm from Hacker's delight */
	uint64_t q, r;
	uint32_t t;

	q = (n >> 1) + (n >> 2);
	q += q >> 4;
	q += q >> 8;
	q += q >> 16;
	q += q >> 32;
	q >>= 3;
	r = n - (q << 3) - (q << 1);	/* n - (q * 10) */
	t = (r + 6) >> 4;
	q += t;							/* q + (r > 9) */

	*rem = (uint32_t)r - (t << 3) - (t << 1);
	return q;
}

void putd(uint64_t num, int width)
{
	unsigned int rem;
	char tmp[21];		/* 2^64-1 = "18446744073709551615\0", 21 chars */
	int pos;

	pos = sizeof(tmp) - 1;
	if (width > pos)
		width = pos;

	tmp[pos] = '\0';
	do {
		num = divide_by_10(num, &rem);
		pos--;
		tmp[pos] = '0' + rem;
	} while (num > 0);

	while ((int)sizeof(tmp) - 1 - pos < width) {
		pos--;
		tmp[pos] = ' ';
	}

	uart_puts(&tmp[pos]);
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

// crude hex print
void print_hex(uint64_t number)
{
	for (int i = 60; i >= 0; i -= 4) {
        int d = (number >> i) & 0xf;
        uart_putc(d < 10 ? '0' + d : 'a' + d - 10);
    }
}

void set_counter(uint8_t counter_idx, uint16_t evt_idx)
{
	uint64_t internal_counter_idx = counter_idx;
	uint64_t internal_evt_idx = evt_idx;
	__asm__ volatile (
				"msr PMSELR_EL0, %0\n"
				"isb\n"
				"msr PMXEVTYPER_EL0, %1"
				: 
				:"r"(internal_counter_idx), "r"(internal_evt_idx)
				);
}

uint64_t read_PMXEVTYPER(uint8_t counter_idx)
{
	uint64_t ret;
	__asm__ volatile (
			"msr PMSELR_EL0, %1\n"
			"isb\n"
			"mrs %0, PMXEVTYPER_EL0"
			:"=r" (ret)
			:"r"(counter_idx)
			);
	return ret;
}

uint64_t read_selector(uint8_t counter_idx)
{
	uint64_t ret;
	__asm__ volatile (
			"msr PMSELR_EL0, %1\n"
			"isb\n"
			"mrs %0, PMSELR_EL0"
			:"=r" (ret)
			:"r"(counter_idx)
			);
	return ret;
}

//PMCNTENSET_EL0
uint64_t read_PMCNTENSET(void)
{
	uint64_t ret;
	__asm__ volatile (
			"mrs %0, PMCNTENSET_EL0"
			:"=r" (ret)
			);
	return ret;
}

void enable_counter_PMCNTENSET(uint8_t counter_idx)
{
	uint64_t scrath_reg_0, scrath_reg_1;
	__asm__ volatile (
			"mov %1, #1\n"
			"lsl %1, %1, %2\n"
			"mrs %0, PMCNTENSET_EL0\n"
			"orr %0, %0, %1\n"
			"msr PMCNTENSET_EL0, %0"
			:"=r" (scrath_reg_0),"=r" (scrath_reg_1)
			:"r"(counter_idx)
			);
	return;
}

uint64_t read_counter(uint8_t counter_idx)
{
	uint64_t ret;
	__asm__ volatile (
			"msr PMSELR_EL0, %1\n"
			"isb\n"
			"mrs %0, PMXEVCNTR_EL0"
			:"=r" (ret)
			:"r"(counter_idx)
			);
	return ret;
}

void write_counter(uint8_t counter_idx, uint64_t new_val)
{
	__asm__ volatile (
			"msr PMSELR_EL0, %0\n"
			"isb\n"
			"msr PMXEVCNTR_EL0, %1"
			:
			:"r"(counter_idx), "r"(new_val)
			);
	return;
}

/*
 * check_member() - Check the offset of a structure member
 *
 * @structure:	Name of structure (e.g. global_data)
 * @member:	Name of member (e.g. baudrate)
 * @offset:	Expected offset in bytes
 */
#define check_member(structure, member, offset) _Static_assert( \
	offsetof(struct structure, member) == (offset), \
	"`struct " #structure "` offset for `" #member "` is not " #offset)

int main(void)
{
    serial_init(BAUDRATE);
    uart_puts("Bare-metal RK3399\n");
	
    uint64_t c = read_pmccntr();
    uart_puts("PMCCNTR=");
	print_hex(c);
    
    uart_puts("\n");

	uart_puts("Checking we can modify PMSELR_EL0, set and read... ");
	uint64_t selected_pmc = read_selector(1);
	print_hex(selected_pmc);
    uart_puts("\n");


	uart_puts("Checking we can modify PMXEVCNTR_EL0, set and read... ");
	set_counter(1, 0x8); //Set counter 1 to count instructions
	uint64_t selected_evt = read_PMXEVTYPER(1);
	print_hex(selected_evt);
    uart_puts("\n");

	uart_puts("Checking we can enable with PMCNTENSET, set and read... ");
	uint64_t enabled_counters = read_PMCNTENSET();
	print_hex(enabled_counters);
    uart_puts("\n");

	uart_puts("Setting...");
	enable_counter_PMCNTENSET(1);

	uart_puts("Checking again PMCNTENSET... ");
	enabled_counters = read_PMCNTENSET();
	print_hex(enabled_counters);
    uart_puts("\n");


	c = read_counter(1);
	uint64_t sum=0;
    for(int i=0; i<1000; i++)
	{
		sum+=sum;
	}
	(void)sum;
	uint64_t end = read_counter(1);

	uart_puts("Instruction retired before=");
	putd(c,0);
	uart_puts("\n");

	uart_puts("Instruction retired after=");
	putd(end,21);
	uart_puts("\n");
	//TODO: Try using write32/write16 like done for uart writes
	uart_puts("Trying to reset...\n");
	volatile uint16_t* cru_glb_srst_snd_value_addr = (uint16_t*)(0xff770000 + 0x0504);
	*cru_glb_srst_snd_value_addr = 0xeca8;
	uart_puts("Done, waiting...\n");
	// asm volatile(
    //     "ldr x0, =0x84000009   // PSCI_SYSTEM_RESET\n"
    //     "hvc #0"
    //     :
    //     :
    //     :"x0");
    while (1)
        asm volatile("wfe");
}