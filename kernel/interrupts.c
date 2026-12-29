#include "interrupts.h"
#include "console.h"
#include "io.h"
#include "tasks.h"

#define IDT_ENTRIES 256
#define PIC_MASTER 0x20
#define PIC_SLAVE 0xa0
#define PIC_MASTER_MASK 0x21
#define PIC_SLAVE_MASK 0xa1
#define IRQ_BASE 32
#define PIC_EOI 0x20

#define PS2_DATA 0x60
#define PS2_STATUS 0x64
#define PS2_COMMAND 0x64

struct idt_gate {
    u16 offset_low;
    u16 selector;
    u8 ist;
    u8 attributes;
    u16 offset_middle;
    u32 offset_high;
    u32 reserved;
} __attribute__((packed));

struct idt_pointer {
    u16 limit;
    u64 base;
} __attribute__((packed));

_Static_assert(sizeof(struct idt_gate) == 16, "Invalid x86-64 IDT gate");
_Static_assert(sizeof(struct idt_pointer) == 10, "Invalid x86-64 IDTR");
_Static_assert(__builtin_offsetof(struct interrupt_frame, vector) == 15 * 8,
               "Interrupt frame does not match assembly");

extern const u64 interrupt_stub_table[IDT_ENTRIES];

static struct idt_gate idt[IDT_ENTRIES] __attribute__((aligned(16)));
static volatile u64 timer_ticks;
static volatile u64 keyboard_interrupts;
static volatile u16 keyboard_buffer[256];
static volatile u8 keyboard_head, keyboard_tail;
static int keyboard_active;

static void idt_init(void) {
    for (unsigned i = 0; i < IDT_ENTRIES; i++) {
        u64 address = interrupt_stub_table[i];
        idt[i].offset_low = (u16)address;
        idt[i].selector = 0x08;
        idt[i].ist = 0;
        idt[i].attributes = i == USER_CALL_VECTOR ? 0xee : 0x8e;
        idt[i].offset_middle = (u16)(address >> 16);
        idt[i].offset_high = (u32)(address >> 32);
        idt[i].reserved = 0;
    }
    const struct idt_pointer pointer = {
        .limit = sizeof(idt) - 1,
        .base = (u64)idt,
    };
    __asm__ volatile ("lidt %0" : : "m"(pointer) : "memory");
}

static void io_wait(void) {
    outb(0x80, 0);
}

static void pic_write(u16 port, u8 value) {
    outb(port, value);
    io_wait();
}

static void pic_init(void) {
    /* Mask all IRQs while routing IRQ 0-15 to vectors 32-47. */
    pic_write(PIC_MASTER_MASK, 0xff);
    pic_write(PIC_SLAVE_MASK, 0xff);
    pic_write(PIC_MASTER, 0x11);
    pic_write(PIC_SLAVE, 0x11);
    pic_write(PIC_MASTER_MASK, IRQ_BASE);
    pic_write(PIC_SLAVE_MASK, IRQ_BASE + 8);
    pic_write(PIC_MASTER_MASK, 4);
    pic_write(PIC_SLAVE_MASK, 2);
    pic_write(PIC_MASTER_MASK, 1);
    pic_write(PIC_SLAVE_MASK, 1);
    pic_write(PIC_MASTER_MASK, 0xff);
    pic_write(PIC_SLAVE_MASK, 0xff);
}

static int pic_in_service(u16 port, u8 bit) {
    outb(port, 0x0b);
    return (inb(port) & bit) != 0;
}

static void pic_eoi(unsigned irq) {
    /* Spurious IRQ7 has no EOI. Spurious IRQ15 still acknowledges cascade. */
    if (irq == 7 && !pic_in_service(PIC_MASTER, 0x80))
        return;
    if (irq >= 8 && (irq != 15 || pic_in_service(PIC_SLAVE, 0x80)))
        outb(PIC_SLAVE, PIC_EOI);
    outb(PIC_MASTER, PIC_EOI);
}

static void pit_init(void) {
    const u16 divisor = (1193182u + TIMER_HZ / 2) / TIMER_HZ;
    outb(0x43, 0x34); /* channel 0, low/high byte, rate generator */
    outb(0x40, (u8)divisor);
    outb(0x40, (u8)(divisor >> 8));
}

static int ps2_wait(u8 mask, u8 expected) {
    for (unsigned attempt = 0; attempt < 100000; attempt++) {
        if ((inb(PS2_STATUS) & mask) == expected)
            return 1;
    }
    return 0;
}

static int ps2_command(u8 command) {
    if (!ps2_wait(2, 0))
        return 0;
    outb(PS2_COMMAND, command);
    return 1;
}

static int ps2_init(void) {
    /* The BIOS initialized the keyboard. Configure its controller for IRQ1
       and translated set-1 scan codes, with the first port enabled. */
    if (!ps2_command(0xad))
        return 0;
    for (unsigned i = 0; i < 256 && (inb(PS2_STATUS) & 1); i++)
        inb(PS2_DATA);
    if (!ps2_command(0x20) || !ps2_wait(1, 1)) {
        ps2_command(0xae);
        return 0;
    }
    u8 config = inb(PS2_DATA);
    config = (u8)((config | 0x41) & ~0x12);
    if (!ps2_command(0x60) || !ps2_wait(2, 0)) {
        ps2_command(0xae);
        return 0;
    }
    outb(PS2_DATA, config);
    return ps2_command(0xae);
}

static void keyboard_poll(void) {
    for (unsigned i = 0; i < 256; i++) {
        u8 status = inb(PS2_STATUS);
        if (!(status & 1))
            break;
        u8 code = inb(PS2_DATA);
        if (status & 0x20)
            continue;
        int key = console_decode_scancode(code);
        if (!key || (key == 3 && task_console_interrupt()))
            continue;
        u8 next = (u8)(keyboard_head + 1);
        if (next != keyboard_tail) {
            keyboard_buffer[keyboard_head] = (u16)key;
            keyboard_head = next;
        }
    }
}

int interrupts_keyboard_read(void) {
    if (keyboard_head == keyboard_tail)
        return 0;
    int key = keyboard_buffer[keyboard_tail];
    keyboard_tail++;
    return key;
}

int interrupts_keyboard_active(void) {
    return keyboard_active;
}

u64 interrupts_ticks(void) {
    return timer_ticks;
}

u64 interrupts_keyboard_count(void) {
    return keyboard_interrupts;
}

static const char *const exception_names[32] = {
    "Divide Error", "Debug", "Non-Maskable Interrupt", "Breakpoint",
    "Overflow", "Bound Range Exceeded", "Invalid Opcode", "Device Not Available",
    "Double Fault", "Coprocessor Segment Overrun", "Invalid TSS",
    "Segment Not Present", "Stack-Segment Fault", "General Protection Fault",
    "Page Fault", "Reserved", "x87 Floating-Point Exception", "Alignment Check",
    "Machine Check", "SIMD Floating-Point Exception", "Virtualization Exception",
    "Control Protection Exception", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved", "Reserved", "Hypervisor Injection Exception",
    "VMM Communication Exception", "Security Exception", "Reserved"
};

static void report_exception(const struct interrupt_frame *frame) {
    print("\nException #");
    print_number(frame->vector);
    print(": ");
    print(exception_names[frame->vector]);
    print("\nRIP=");
    print_hex(frame->rip);
    print("  error=");
    print_hex(frame->error);
    print("\n");
    if (frame->vector == 14) {
        u64 address;
        __asm__ volatile ("mov %%cr2, %0" : "=r"(address));
        print("CR2=");
        print_hex(address);
        print("\n");
    }
}

static __attribute__((noreturn)) void halt_on_fault(void) {
    print("System halted. Reset the machine to restart.\n");
    for (;;)
        __asm__ volatile ("cli; hlt");
}

struct interrupt_frame *interrupt_dispatch(struct interrupt_frame *frame) {
    unsigned vector = (unsigned)frame->vector;
    if ((frame->cs & 3) == 3 && (vector == USER_CALL_VECTOR ||
        (vector < 32 && vector != 2 && vector != 8 && vector != 18)))
        return task_user_interrupt(frame);
    if (vector < 32) {
        report_exception(frame);
        if (vector == 3) {
            print("Returning from breakpoint.\n");
            return frame;
        }
        halt_on_fault();
    }
    if (vector < IRQ_BASE + 16) {
        unsigned irq = vector - IRQ_BASE;
        if (irq == 0) {
            timer_ticks++;
            console_poll_input();
            if (!keyboard_active)
                keyboard_poll();
        } else if (irq == 1) {
            keyboard_interrupts++;
            keyboard_poll();
        }
        pic_eoi(irq);
        return irq == 0 ? task_on_tick(frame, timer_ticks) : frame;
    }
    if (vector == TASK_YIELD_VECTOR)
        return task_on_yield(frame);
    print("\nUnexpected interrupt vector ");
    print_number(vector);
    print("\n");
    halt_on_fault();
}

void interrupts_init(void) {
    __asm__ volatile ("cli" : : : "memory");
    idt_init();
    pic_init();
    pit_init();
    keyboard_active = ps2_init();
    outb(PIC_MASTER_MASK, keyboard_active ? 0xfc : 0xfe);
    __asm__ volatile ("sti" : : : "memory");
}
