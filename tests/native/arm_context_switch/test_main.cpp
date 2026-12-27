// The real CortexContextSwitch.S, on an emulated ARM processor: what a fiber finds when it runs again.
#include <unity.h>

#include <cstring>

#include "ProcessorTcb.h"

extern "C" {
void swap_context(PROCESSOR_TCB* from, uint32_t fromStack, PROCESSOR_TCB* to, uint32_t toStack);
void save_context(PROCESSOR_TCB* tcb, uint32_t stack);
void save_register_context(PROCESSOR_TCB* tcb);
void restore_register_context(PROCESSOR_TCB* tcb);

// Calls function(r0, r1, r2, r3) with registers in R5 to R11 and S16 to S31, then writes there what they became.
// It keeps the registers of its caller, as any function.
void callWith(struct Registers* registers, void* function, const uint32_t* arguments);
}

struct Registers {
    uint32_t general[7];
    float floating[16];
};

asm(R"(
    .syntax unified
    .thumb
    .text
    .align 2
    .global callWith
    .type callWith, %function
callWith:
    push    {r0, r4-r11, lr}
    vpush   {s16-s31}
    mov     r12, r1
    mov     lr, r2
    adds    r3, r0, #28
    vldm    r3, {s16-s31}
    ldm     r0, {r5-r11}
    ldm     lr, {r0-r3}
    blx     r12
    ldr     r0, [sp, #64]
    stm     r0!, {r5-r11}
    vstm    r0, {s16-s31}
    vpop    {s16-s31}
    pop     {r0, r4-r11, pc}
)");

static PROCESSOR_TCB mainTcb, fiberTcb;
alignas(8) static uint32_t fiberStack[4096];
static uint32_t savedStack[4096];
static Registers inFiber;
static bool fiberDone;

static uint32_t address(const void* pointer)
{
    return reinterpret_cast<uint32_t>(pointer);
}

static Registers numbered(uint32_t first)
{
    Registers registers;
    for (uint32_t i = 0; i < 7; i++) registers.general[i] = first + i;
    for (uint32_t i = 0; i < 16; i++) registers.floating[i] = first + 100 + i;
    return registers;
}

static void assertNumbered(uint32_t first, const Registers& registers)
{
    const Registers expected = numbered(first);
    TEST_ASSERT_EQUAL_HEX32_ARRAY(expected.general, registers.general, 7);
    TEST_ASSERT_EQUAL_FLOAT_ARRAY(expected.floating, registers.floating, 16);
}

static void swap(Registers& registers, PROCESSOR_TCB& from, uint32_t fromStack, PROCESSOR_TCB& to, uint32_t toStack)
{
    const uint32_t arguments[] = {address(&from), fromStack, address(&to), toStack};
    callWith(&registers, reinterpret_cast<void*>(swap_context), arguments);
}

static void prepareFiber(void (*entry)())
{
    memset(&fiberTcb, 0, sizeof(fiberTcb));
    fiberTcb.stack_base = address(fiberStack + 4096);
    fiberTcb.SP         = fiberTcb.stack_base - 8;
    fiberTcb.LR         = reinterpret_cast<uint32_t>(entry);
    fiberDone           = false;
}

// A fiber that gives way once, then ends. The registers it uses are not those of the main fiber.
static void giveWayOnce()
{
    inFiber = numbered(2000);
    swap(inFiber, fiberTcb, 0, mainTcb, 0);
    fiberDone = true;
    swap(inFiber, fiberTcb, 0, mainTcb, 0);
}

void test_a_fiber_finds_its_registers_again()
{
    prepareFiber(giveWayOnce);

    Registers inMain = numbered(1000);
    swap(inMain, mainTcb, 0, fiberTcb, 0);
    assertNumbered(1000, inMain);
    TEST_ASSERT_FALSE(fiberDone);

    inMain = numbered(3000);
    swap(inMain, mainTcb, 0, fiberTcb, 0);
    assertNumbered(3000, inMain);
    TEST_ASSERT_TRUE(fiberDone);
}

// inFiber now holds what the fiber found after its first swap.
void test_the_other_fiber_too()
{
    prepareFiber([] {
        inFiber = numbered(2000);
        swap(inFiber, fiberTcb, 0, mainTcb, 0);
        Registers ignored = numbered(4000);
        swap(ignored, fiberTcb, 0, mainTcb, 0);
    });

    Registers inMain = numbered(1000);
    swap(inMain, mainTcb, 0, fiberTcb, 0);
    inMain = numbered(3000);
    swap(inMain, mainTcb, 0, fiberTcb, 0);
    assertNumbered(2000, inFiber);
}

// All the fibers run on the same stack: its content goes to the heap and back.
void test_a_fiber_finds_its_stack_again()
{
    static bool stackKept;
    prepareFiber([] {
        volatile uint32_t local[8];
        for (uint32_t i = 0; i < 8; i++) local[i] = 0xCAFE0000 + i;
        Registers registers = numbered(2000);
        swap(registers, fiberTcb, address(savedStack + 4096), mainTcb, 0);
        stackKept = true;
        for (uint32_t i = 0; i < 8; i++) stackKept = stackKept && local[i] == 0xCAFE0000 + i;
        swap(registers, fiberTcb, 0, mainTcb, 0);
    });
    stackKept = false;

    Registers inMain = numbered(1000);
    swap(inMain, mainTcb, 0, fiberTcb, 0);
    memset(fiberStack, 0xA5, sizeof(fiberStack));
    swap(inMain, mainTcb, 0, fiberTcb, address(savedStack + 4096));
    TEST_ASSERT_TRUE(stackKept);
}

// Fork on block: the scheduler returns twice from save_register_context, the second time from a deeper function
// that used the registers.
void test_restore_register_context_gives_the_registers_back()
{
    static int returns;
    returns = 0;

    const uint32_t arguments[] = {address(&mainTcb), 0, 0, 0};
    Registers registers        = numbered(1000);
    callWith(&registers, reinterpret_cast<void*>(+[](PROCESSOR_TCB* tcb) {
                 save_register_context(tcb);
                 returns = returns + 1;
                 if (returns == 1) {
                     Registers deeper = numbered(5000);
                     const uint32_t restored[] = {address(tcb), 0, 0, 0};
                     callWith(&deeper, reinterpret_cast<void*>(restore_register_context), restored);
                 }
             }),
             arguments);
    TEST_ASSERT_EQUAL(2, returns);
    assertNumbered(1000, registers);
}

// The new fiber of a fork on block starts from save_context, and runs later.
void test_save_context_keeps_the_registers()
{
    const uint32_t arguments[] = {address(&fiberTcb), address(savedStack + 4096), 0, 0};
    memset(&fiberTcb, 0, sizeof(fiberTcb));

    // Only the part of the stack that callWith uses.
    register uint32_t sp asm("sp");
    fiberTcb.stack_base = (sp + 7) & ~7u;

    Registers registers = numbered(1000);
    callWith(&registers, reinterpret_cast<void*>(save_context), arguments);
    assertNumbered(1000, registers);
    TEST_ASSERT_EQUAL_HEX32(1000, fiberTcb.R5);
    TEST_ASSERT_EQUAL_HEX32(1006, fiberTcb.R11);
    TEST_ASSERT_EQUAL_FLOAT_ARRAY(numbered(1000).floating, fiberTcb.S, 16);
}

void setUp() {}
void tearDown() {}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(test_a_fiber_finds_its_registers_again);
    RUN_TEST(test_the_other_fiber_too);
    RUN_TEST(test_a_fiber_finds_its_stack_again);
    RUN_TEST(test_restore_register_context_gives_the_registers_back);
    RUN_TEST(test_save_context_keeps_the_registers);
    return UNITY_END();
}
