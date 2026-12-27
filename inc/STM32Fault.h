#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CODAL_STM32_FAULT_MAGIC 0xFA017ED1U
#define CODAL_STM32_PANIC_MAGIC 0x0FA41C00U

/**
 * What the processor was doing when it faulted, or the code of the panic.
 *
 * The last one is kept in `codal_stm32_fault`, whose address is in the map of the program: a debug
 * probe reads it when no serial port was listening.
 */
typedef struct {
    uint32_t magic;       // CODAL_STM32_FAULT_MAGIC or CODAL_STM32_PANIC_MAGIC, 0 while nothing happened
    uint32_t exception;   // 3 hard fault, 4 memory management, 5 bus, 6 usage; the code for a panic
    uint32_t cfsr;        // which fault: usage (bits 31-16), bus (15-8), memory management (7-0)
    uint32_t hfsr;        // bit 30: a fault escalated to a hard fault
    uint32_t mmfar;       // address of the access, valid when bit 7 of cfsr is set
    uint32_t bfar;        // address of the access, valid when bit 15 of cfsr is set
    uint32_t exc_return;  // bit 2: process stack; bit 4 clear: floating point registers stacked
    uint32_t sp;          // stack pointer just before the fault
    uint32_t r0, r1, r2, r3, r12;
    uint32_t lr;    // where the faulting function returns to
    uint32_t pc;    // the instruction that faulted (or the one after, for an imprecise fault)
    uint32_t xpsr;
} codal_stm32_fault_t;

extern volatile codal_stm32_fault_t codal_stm32_fault;

/** Writes the report of a panic on the serial port, again and again. Never returns. */
void codal_stm32_panic_report(int statusCode, uint32_t caller) __attribute__((noreturn));

/**
 * Forbids the lowest bytes of the stack (DEVICE_STACK_GUARD_SIZE, 128 by default, 0 for none) with
 * the memory protection unit. A stack that overflows then faults there, with a report, instead of
 * silently writing over the heap and the variables below it.
 */
void codal_stm32_stack_guard_enable(void);

/**
 * Writes on the serial port of the board without interrupts nor timers.
 * @return 0 when no serial port is ready
 */
int codal_stm32_fault_write(const char* text, uint32_t length);

#ifdef __cplusplus
}
#endif
