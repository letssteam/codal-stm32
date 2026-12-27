#pragma once

#include <cstddef>
#include <cstdint>

// What a fiber keeps of the processor while another one runs. asm/CortexContextSwitch.S reads and writes it with
// these offsets.
struct PROCESSOR_TCB {
    uint32_t R0;
    uint32_t R1;
    uint32_t R2;
    uint32_t R3;
    uint32_t R4;
    uint32_t R5;
    uint32_t R6;
    uint32_t R7;
    uint32_t R8;
    uint32_t R9;
    uint32_t R10;
    uint32_t R11;
    uint32_t R12;
    uint32_t SP;
    uint32_t LR;
    uint32_t stack_base;
#if defined(__ARM_FP)
    // S16 to S31: a function expects to find them unchanged after a call, and a switch of fiber is a call.
    float S[16];
#endif
};

static_assert(offsetof(PROCESSOR_TCB, SP) == 52, "CortexContextSwitch.S writes SP there");
static_assert(offsetof(PROCESSOR_TCB, LR) == 56, "CortexContextSwitch.S writes LR there");
static_assert(offsetof(PROCESSOR_TCB, stack_base) == 60, "CortexContextSwitch.S reads stack_base there");
#if defined(__ARM_FP)
static_assert(offsetof(PROCESSOR_TCB, S) == 64, "CortexContextSwitch.S writes S16 to S31 there");
#endif
