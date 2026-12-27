// Faults and panics that say what happened.
//
// A fault used to loop silently. It now writes a report on the serial port of the board, keeps it in
// `codal_stm32_fault` for a debug probe, and repeats it every few seconds, so that a serial port opened
// after the fault still gets it. Nothing here needs interrupts, the heap, nor much stack.

#include "STM32Fault.h"

#include "stm32_def.h"

volatile codal_stm32_fault_t codal_stm32_fault;

// The registers the processor pushed when it took the exception.
typedef struct {
    uint32_t r0, r1, r2, r3, r12, lr, pc, xpsr;
} exception_frame_t;

#define EXC_RETURN_NO_FPU_FRAME (1U << 4)
#define XPSR_STACK_ALIGNED      (1U << 9)
#define BASIC_FRAME_SIZE        0x20U
#define FPU_FRAME_SIZE          0x48U

#define REPORT_PERIOD_MS 3000U

// Bytes forbidden at the bottom of the stack: a power of two, 32 at least, that divides the address
// of the limit of the stack. Larger than the frame of most functions, or a call could step over it.
#ifndef DEVICE_STACK_GUARD_SIZE
    #define DEVICE_STACK_GUARD_SIZE 128
#endif

// The registers were not pushed: the stack pointer was in forbidden or missing memory.
#define CFSR_STACKING_FAILED ((1U << 4) | (1U << 12))

void codal_stm32_stack_guard_enable(void)
{
#if defined(__MPU_PRESENT) && (__MPU_PRESENT == 1U) && defined(DEVICE_STACK_BASE) && defined(DEVICE_STACK_SIZE) && \
    (DEVICE_STACK_GUARD_SIZE >= 32)
    const uint32_t limit = (uint32_t)(DEVICE_STACK_BASE) - (uint32_t)(DEVICE_STACK_SIZE);
    const uint32_t size  = (uint32_t)(DEVICE_STACK_GUARD_SIZE);

    if ((size & (size - 1U)) != 0 || (limit & (size - 1U)) != 0) return;

    uint32_t exponent = 0;
    while ((1U << exponent) < size) exponent++;

    __DMB();
    MPU->CTRL = 0;
    MPU->RNR  = 7;  // the region with the highest priority
    MPU->RBAR = limit;
    // Read only, no execution, 2^(SIZE + 1) bytes. Reading stays allowed: the heap of codal-core
    // ends where the stack begins, and its allocator reads the word after its last block.
    MPU->RASR = MPU_RASR_XN_Msk | (6U << MPU_RASR_AP_Pos) | ((exponent - 1U) << MPU_RASR_SIZE_Pos) |
                MPU_RASR_ENABLE_Msk;
    // everything else keeps the default memory map; the unit is off inside the fault handlers
    MPU->CTRL = MPU_CTRL_PRIVDEFENA_Msk | MPU_CTRL_ENABLE_Msk;
    __DSB();
    __ISB();
#endif
}

static void put(const char* text)
{
    uint32_t n = 0;
    while (text[n] != 0) n++;
    codal_stm32_fault_write(text, n);
}

static void put_hex(uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";
    char text[10];
    text[0] = '0';
    text[1] = 'x';
    for (int i = 0; i < 8; i++) text[2 + i] = digits[(value >> (28 - 4 * i)) & 0xF];
    codal_stm32_fault_write(text, sizeof(text));
}

static void put_dec(uint32_t value)
{
    char text[10];
    int n = sizeof(text);
    do {
        text[--n] = '0' + value % 10;
        value /= 10;
    } while (value != 0);
    codal_stm32_fault_write(text + n, sizeof(text) - n);
}

static void put_field(const char* name, uint32_t value)
{
    put(name);
    put_hex(value);
}

// Interrupts are off and the tick may be stopped: a loop is the only clock left.
__attribute__((optimize("O0"))) static void wait_ms(uint32_t ms)
{
    // about 8 cycles a turn without optimisation
    volatile uint32_t turns = (SystemCoreClock / 8000U) * ms;
    while (turns != 0) turns--;
}

static void put_cause(uint32_t cfsr, uint32_t hfsr, uint32_t mmfar, uint32_t bfar)
{
    static const struct {
        uint32_t bit;
        const char* text;
    } causes[] = {
        {1U << 0, "instruction fetched from a forbidden address"},
        {1U << 1, "data access to a forbidden address"},
        {1U << 3, "memory fault while leaving an exception"},
        {1U << 4, "memory fault while stacking for an exception (stack pointer out of memory?)"},
        {1U << 5, "memory fault while saving the floating point registers"},
        {1U << 8, "bus error on an instruction fetch"},
        {1U << 9, "bus error on a data access, at the faulting instruction"},
        {1U << 10, "bus error on a data access, a few instructions before pc"},
        {1U << 11, "bus error while leaving an exception"},
        {1U << 12, "bus error while stacking for an exception (stack pointer out of memory?)"},
        {1U << 13, "bus error while saving the floating point registers"},
        {1U << 16, "undefined instruction"},
        {1U << 17, "jump to an address without the Thumb bit (null or corrupted function pointer?)"},
        {1U << 18, "invalid return from an exception or corrupted pc"},
        {1U << 19, "coprocessor not available (floating point unit disabled?)"},
        {1U << 24, "unaligned access"},
        {1U << 25, "division by zero"},
    };

    for (unsigned i = 0; i < sizeof(causes) / sizeof(causes[0]); i++) {
        if (cfsr & causes[i].bit) {
            put("  cause: ");
            put(causes[i].text);
            put("\r\n");
        }
    }
    if (cfsr & (1U << 7)) {
        put_field("  address accessed: ", mmfar);
        put("\r\n");
    }
    if (cfsr & (1U << 15)) {
        put_field("  address accessed: ", bfar);
        put("\r\n");
    }
    if ((hfsr & (1U << 1)) != 0) put("  cause: the vector table could not be read\r\n");
    if (cfsr == 0 && (hfsr & (1U << 30)) == 0) put("  cause: not recorded\r\n");
}

static void put_stack(uint32_t sp)
{
    put_field("  sp=", sp);
#if defined(DEVICE_STACK_BASE) && defined(DEVICE_STACK_SIZE)
    const uint32_t limit = (uint32_t)(DEVICE_STACK_BASE) - (uint32_t)(DEVICE_STACK_SIZE);
    put_field(" stack: ", limit);
    put_field(" to ", (uint32_t)(DEVICE_STACK_BASE));
    if (sp < limit) {
        put("\r\n  STACK OVERFLOW: ");
        put_dec(limit - sp);
        put(" bytes below the stack, in the heap");
    }
    else {
        put(", ");
        put_dec(sp - limit);
        put(" bytes left");
    }
#endif
    put("\r\n");
}

static void put_fault_report(void)
{
    static const char* const names[] = {"HardFault", "MemManage fault", "BusFault", "UsageFault"};
    const uint32_t exception         = codal_stm32_fault.exception;

    put("\r\n*** CODAL FAULT: ");
    put(exception >= 3 && exception <= 6 ? names[exception - 3] : "exception ");
    if (exception < 3 || exception > 6) put_dec(exception);
    put("\r\n");

    put_cause(codal_stm32_fault.cfsr, codal_stm32_fault.hfsr, codal_stm32_fault.mmfar, codal_stm32_fault.bfar);

    put_field("  pc=", codal_stm32_fault.pc);
    put_field(" lr=", codal_stm32_fault.lr);
    put_field(" xpsr=", codal_stm32_fault.xpsr);
    put("\r\n");
    put_field("  r0=", codal_stm32_fault.r0);
    put_field(" r1=", codal_stm32_fault.r1);
    put_field(" r2=", codal_stm32_fault.r2);
    put_field(" r3=", codal_stm32_fault.r3);
    put_field(" r12=", codal_stm32_fault.r12);
    put("\r\n");
    put_field("  cfsr=", codal_stm32_fault.cfsr);
    put_field(" hfsr=", codal_stm32_fault.hfsr);
    put_field(" mmfar=", codal_stm32_fault.mmfar);
    put_field(" bfar=", codal_stm32_fault.bfar);
    put_field(" exc_return=", codal_stm32_fault.exc_return);
    put("\r\n");
    put_stack(codal_stm32_fault.sp);
    if (codal_stm32_fault.cfsr & CFSR_STACKING_FAILED) {
        put("  The registers could not be saved on the stack: pc, lr and r0 to r12 above are not known.\r\n");
    }
    else {
        put("  Look pc and lr up in the map or with addr2line.\r\n");
    }
}

// A frame is read only where there is memory: a wild stack pointer is a likely cause of the fault.
static int frame_readable(uint32_t address)
{
#if defined(DEVICE_SRAM_BASE) && defined(DEVICE_SRAM_END)
    return address >= (uint32_t)(DEVICE_SRAM_BASE) && address + BASIC_FRAME_SIZE <= (uint32_t)(DEVICE_SRAM_END) &&
           (address & 3U) == 0;
#elif defined(DEVICE_STACK_BASE)
    return address >= 0x20000000U && address + BASIC_FRAME_SIZE <= (uint32_t)(DEVICE_STACK_BASE) &&
           (address & 3U) == 0;
#else
    return address >= 0x20000000U && (address & 3U) == 0;
#endif
}

// Called by the four fault handlers, with the stack pointer of the faulting code and EXC_RETURN.
__attribute__((used, noreturn)) void codal_stm32_fault_report(const uint32_t* stacked, uint32_t exc_return)
{
    __disable_irq();

    codal_stm32_fault.magic      = 0;
    codal_stm32_fault.exception  = SCB->ICSR & SCB_ICSR_VECTACTIVE_Msk;
    codal_stm32_fault.cfsr       = SCB->CFSR;
    codal_stm32_fault.hfsr       = SCB->HFSR;
    codal_stm32_fault.mmfar      = SCB->MMFAR;
    codal_stm32_fault.bfar       = SCB->BFAR;
    codal_stm32_fault.exc_return = exc_return;

    const uint32_t frame_address = (uint32_t)stacked;
    // When the stacking itself failed, the processor still moved the stack pointer: what is
    // there is not a frame.
    const int stacking_failed = (codal_stm32_fault.cfsr & CFSR_STACKING_FAILED) != 0;
    const int readable        = !stacking_failed && frame_readable(frame_address);
    if (readable) {
        const exception_frame_t* frame = (const exception_frame_t*)stacked;
        codal_stm32_fault.r0           = frame->r0;
        codal_stm32_fault.r1           = frame->r1;
        codal_stm32_fault.r2           = frame->r2;
        codal_stm32_fault.r3           = frame->r3;
        codal_stm32_fault.r12          = frame->r12;
        codal_stm32_fault.lr           = frame->lr;
        codal_stm32_fault.pc           = frame->pc;
        codal_stm32_fault.xpsr         = frame->xpsr;

        uint32_t sp                    = frame_address + BASIC_FRAME_SIZE;
        if ((exc_return & EXC_RETURN_NO_FPU_FRAME) == 0) sp += FPU_FRAME_SIZE;
        if (frame->xpsr & XPSR_STACK_ALIGNED) sp += 4;
        codal_stm32_fault.sp = sp;
    }
    else {
        codal_stm32_fault.r0 = codal_stm32_fault.r1 = codal_stm32_fault.r2 = codal_stm32_fault.r3 = 0;
        codal_stm32_fault.r12 = codal_stm32_fault.lr = codal_stm32_fault.pc = codal_stm32_fault.xpsr = 0;
        codal_stm32_fault.sp                                                                         = frame_address;
    }
    codal_stm32_fault.magic = CODAL_STM32_FAULT_MAGIC;

    // No breakpoint by default: the debug probe of the board leaves the debug mode on after it
    // programs the flash, and the processor would stop here, silent, on every board.
#ifdef CODAL_STM32_FAULT_BREAK
    if (CoreDebug->DHCSR & CoreDebug_DHCSR_C_DEBUGEN_Msk) __asm volatile("bkpt 1");
#endif

    while (1) {
        put_fault_report();
        if (!readable && !stacking_failed) {
            put("  The stack pointer is outside of the memory: the registers could not be read.\r\n");
        }
        wait_ms(REPORT_PERIOD_MS);
    }
}

void codal_stm32_panic_report(int statusCode, uint32_t caller)
{
    __disable_irq();

    codal_stm32_fault.exception = (uint32_t)statusCode;
    codal_stm32_fault.sp        = __get_MSP();
    codal_stm32_fault.lr        = caller;
    codal_stm32_fault.magic     = CODAL_STM32_PANIC_MAGIC;

    while (1) {
        put("\r\n*** CODAL PANIC ");
        put_dec((uint32_t)statusCode);
        put_field(", called from ", codal_stm32_fault.lr);
        put("\r\n");
        put_stack(codal_stm32_fault.sp);
        wait_ms(REPORT_PERIOD_MS);
    }
}

// The stack pointer of the faulting code is the main one or the process one: bit 2 of EXC_RETURN.
// When the main stack itself is out of memory, the report could not even be called: it gets a
// small stack of its own first.
static uint32_t fault_stack[192];

#define FAULT_HANDLER(name)                               \
    __attribute__((naked)) void name(void)                \
    {                                                     \
        __asm volatile("tst lr, #4 \n"                    \
                       "ite eq \n"                        \
                       "mrseq r0, msp \n"                 \
                       "mrsne r0, psp \n"                 \
                       "mov r1, lr \n"                    \
                       "ldr r2, =fault_stack_top \n"      \
                       "ldr r2, [r2] \n"                  \
                       "msr msp, r2 \n"                   \
                       "b codal_stm32_fault_report \n"    \
                       ".ltorg \n");                      \
    }

const uint32_t* const fault_stack_top __attribute__((used)) = fault_stack + sizeof(fault_stack) / sizeof(fault_stack[0]);

FAULT_HANDLER(HardFault_Handler)
FAULT_HANDLER(MemManage_Handler)
FAULT_HANDLER(BusFault_Handler)
FAULT_HANDLER(UsageFault_Handler)
