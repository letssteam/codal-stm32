#pragma once

// A fake serial port, instead of source/stm32/uart.h: the test receives a character when it wants.

#include <stddef.h>
#include <stdint.h>

#define UART_WORDLENGTH_8B 0U
#define UART_WORDLENGTH_9B 1U
#define UART_PARITY_NONE   0U
#define UART_PARITY_ODD    1U
#define UART_PARITY_EVEN   2U
#define UART_STOPBITS_1    0U
#define UART_STOPBITS_2    1U

enum PinName { NC = -1 };
enum class PinNumber { NC = -1 };
using IRQn_Type = int;
struct USART_TypeDef {};

struct serial_t {
    USART_TypeDef* uart            = nullptr;
    void (*rx_callback)(serial_t*) = nullptr;
    PinName pin_tx, pin_rx, pin_rts, pin_cts;
    IRQn_Type irq = 0;
    uint8_t recv  = 0;
};

constexpr IRQn_Type FAKE_IRQ = 36;

inline serial_t* fakePort    = nullptr;  // the port whose reception runs
inline bool fakeIrqEnabled   = false;

inline void uart_init(serial_t* obj, uint32_t, uint32_t, uint32_t, uint32_t, bool, bool, bool)
{
    obj->irq = FAKE_IRQ;
}
inline void uart_deinit(serial_t*)
{
    fakePort = nullptr;
}
inline size_t uart_write(serial_t*, uint8_t, uint16_t size)
{
    return size;
}
inline void uart_enable_tx(serial_t*) {}
inline void uart_enable_rx(serial_t*) {}

inline int uart_getc(serial_t* obj, unsigned char* c)
{
    *c = obj->recv;
    return 0;
}

// Like the real one: nothing to do, the interrupt included, when a reception already runs.
inline void uart_attach_rx_callback(serial_t* obj, void (*callback)(serial_t*))
{
    if (fakePort == obj) return;
    fakePort         = obj;
    obj->rx_callback = callback;
    fakeIrqEnabled   = true;
}

inline void HAL_NVIC_EnableIRQ(IRQn_Type irq)
{
    if (irq == FAKE_IRQ) fakeIrqEnabled = true;
}
inline void HAL_NVIC_DisableIRQ(IRQn_Type irq)
{
    if (irq == FAKE_IRQ) fakeIrqEnabled = false;
}

// A character arrives. False when the interrupt is off: it would wait in the port.
inline bool fakeReceive(char c)
{
    if (fakePort == nullptr || !fakeIrqEnabled) return false;
    fakePort->recv = static_cast<uint8_t>(c);
    fakePort->rx_callback(fakePort);
    return true;
}
