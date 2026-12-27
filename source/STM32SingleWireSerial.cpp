// The Jacdac timings are in microseconds, and the target may be built with -O0.
#pragma GCC optimize("O2")

#include "STM32SingleWireSerial.h"

#include "ErrorNo.h"
#include "PeripheralPins.h"
#include "STM32DMA.h"
#include "codal_target_hal.h"
#include "pinmap.h"
#include "stm32yyxx_ll_gpio.h"

// required for gcc-6 (but not 7!)
#undef putc
#undef getc

using namespace std;
using namespace codal;

#if defined(STM32WBxx)

namespace {

constexpr uint8_t STATE_IDLE     = 0;
constexpr uint8_t STATE_TX       = 1;  // the pin belongs to the USART, transmitter on
constexpr uint8_t STATE_RX       = 2;  // the pin belongs to the USART, receiver on
constexpr uint8_t STATE_DMA      = 4;  // a DMA transfer runs

constexpr uint32_t ERROR_FLAGS   = USART_ISR_FE | USART_ISR_NE | USART_ISR_ORE;
constexpr uint32_t ERROR_CLEAR   = USART_ICR_FECF | USART_ICR_NECF | USART_ICR_ORECF;

constexpr uint32_t POLL_LIMIT_US = 3'000;  // receive(): longest wait for one byte

// One USART and two DMA channels: one instance at most.
STM32SingleWireSerial* instance = nullptr;

DMA_Channel_TypeDef* const rxChannel = DMA1_Channel2;
DMA_Channel_TypeDef* const txChannel = DMA1_Channel3;

void usartInterrupt()
{
    if (instance != nullptr) instance->handleInterrupt();
}

void sendDmaInterrupt()
{
    if (instance != nullptr) instance->handleSendDmaInterrupt();
}

inline void clearDma()
{
    DMA1->IFCR = DMA_IFCR_CGIF2 | DMA_IFCR_CGIF3;
}

}  // namespace

STM32SingleWireSerial::STM32SingleWireSerial(STM32Pin& pin, uint16_t bufferSize, uint16_t id)
    : DMASingleWireSerial(pin),
      pin(pin),
      port(get_GPIO_Port(STM_PORT(pin.name))),
      pinMask(STM_LL_GPIO_PIN(pin.name)),
      alternate(STM_PIN_AFNUM(pinmap_function((PinName)pin.name, PinMap_UART_TX))),
      baud(115'200),
      breakUs(0),
      breakAfterDma(false),
      breakSent(false),
      dmaLength(0),
      state(STATE_IDLE)
{
    (void)bufferSize;
    this->id = id;

    // Only USART1 has its DMA requests and its interrupt wired here.
    if (pinmap_peripheral((PinName)pin.name, PinMap_UART_TX) != USART1 || instance != nullptr) {
        target_panic(DEVICE_HARDWARE_CONFIGURATION_ERROR);
    }
    instance = this;

    set_GPIO_Port_Clock(STM_PORT(pin.name));
    __HAL_RCC_USART1_CLK_ENABLE();
    __HAL_RCC_DMAMUX1_CLK_ENABLE();
    __HAL_RCC_DMA1_CLK_ENABLE();

    rxChannel->CCR        = 0;
    txChannel->CCR        = 0;
    DMAMUX1_Channel1->CCR = DMA_REQUEST_USART1_RX;  // DMAMUX channel 1 is DMA1 channel 2
    DMAMUX1_Channel2->CCR = DMA_REQUEST_USART1_TX;  // DMAMUX channel 2 is DMA1 channel 3
    clearDma();

    setBaud(baud);

    usart1_irq_override = usartInterrupt;
    NVIC_SetPriority(USART1_IRQn, 2);
    NVIC_ClearPendingIRQ(USART1_IRQn);
    NVIC_EnableIRQ(USART1_IRQn);

    // Top priority: only the break that ends a frame leaves from there, no callback.
    dma1_channel3_irq_override = sendDmaInterrupt;
    NVIC_SetPriority(DMA1_Channel3_IRQn, 0);
    NVIC_ClearPendingIRQ(DMA1_Channel3_IRQn);
    NVIC_EnableIRQ(DMA1_Channel3_IRQn);
}

void STM32SingleWireSerial::init(uint32_t baudrate, LengthSerial databits, ParitySerial parity, StopBitSerial stopBit)
{
    (void)databits;
    (void)parity;
    (void)stopBit;
    setBaud(baudrate);
}

int STM32SingleWireSerial::setBaud(uint32_t baud)
{
    if (baud == 0) return DEVICE_INVALID_PARAMETER;

    // The USART is stopped below: the pin goes back to an input and the next transfer sets its
    // direction again.
    stopTransfers();
    setMode(SingleWireDisconnected);
    this->baud = baud;
    breakUs    = (10 * 1'000'000 + baud / 2) / baud;

    // 8N1, 16x oversampling, half duplex: the receiver listens on the TX pin, which the USART
    // releases whenever it does not send.
    const uint32_t clock = HAL_RCCEx_GetPeriphCLKFreq(RCC_PERIPHCLK_USART1);
    USART1->CR1          = 0;
    USART1->CR2          = 0;
    // One sample a bit: a bit with noise does not flag, and so does not lose, its byte.
    USART1->CR3          = USART_CR3_HDSEL | USART_CR3_ONEBIT;
    USART1->BRR          = (clock + baud / 2) / baud;
    USART1->CR1          = USART_CR1_UE;
    USART1->ICR          = ERROR_CLEAR | USART_ICR_TCCF;

    return DEVICE_OK;
}

uint32_t STM32SingleWireSerial::getBaud()
{
    return baud;
}

// The pin to the USART. The pull-up holds the line while nobody drives it. To listen, the pin is
// open drain: it cannot fight the device that sends. To send, it is push-pull, for clean edges.
void STM32SingleWireSerial::pinToUsart(bool sending)
{
    // The pin object must configure the pin again the next time it is used as a GPIO.
    pin.disconnect();

    LL_GPIO_SetPinPull(port, pinMask, LL_GPIO_PULL_UP);
    LL_GPIO_SetPinSpeed(port, pinMask, LL_GPIO_SPEED_FREQ_HIGH);
    LL_GPIO_SetPinOutputType(port, pinMask, sending ? LL_GPIO_OUTPUT_PUSHPULL : LL_GPIO_OUTPUT_OPENDRAIN);
    if (pinMask < 0x100) {
        LL_GPIO_SetAFPin_0_7(port, pinMask, alternate);
    }
    else {
        LL_GPIO_SetAFPin_8_15(port, pinMask, alternate);
    }
    LL_GPIO_SetPinMode(port, pinMask, LL_GPIO_MODE_ALTERNATE);
}

// The pin back to an input with its pull-up.
void STM32SingleWireSerial::pinToInput()
{
    pin.disconnect();
    LL_GPIO_SetPinPull(port, pinMask, LL_GPIO_PULL_UP);
    LL_GPIO_SetPinMode(port, pinMask, LL_GPIO_MODE_INPUT);
}

void STM32SingleWireSerial::stopTransfers()
{
    USART1->CR1 &= ~(USART_CR1_TE | USART_CR1_RE | USART_CR1_TCIE);
    USART1->CR3 &= ~(USART_CR3_DMAR | USART_CR3_DMAT | USART_CR3_EIE);
    rxChannel->CCR = 0;
    txChannel->CCR = 0;
    clearDma();
    USART1->ICR = ERROR_CLEAR;
    state       = state & ~STATE_DMA;
}

int STM32SingleWireSerial::configureTx(int enable)
{
    if (enable && !(state & STATE_TX)) {
        stopTransfers();
        pinToUsart(true);
        USART1->CR1 |= USART_CR1_TE;
        state = STATE_TX;
    }
    else if (!enable && (state & STATE_TX)) {
        stopTransfers();
        pinToInput();
        state = STATE_IDLE;
    }

    return DEVICE_OK;
}

int STM32SingleWireSerial::configureRx(int enable)
{
    if (enable && !(state & STATE_RX)) {
        stopTransfers();
        pinToUsart(false);
        USART1->RQR = USART_RQR_RXFRQ;
        USART1->CR1 |= USART_CR1_RE;
        state = STATE_RX;
    }
    else if (!enable && (state & STATE_RX)) {
        stopTransfers();
        pinToInput();
        state = STATE_IDLE;
    }

    return DEVICE_OK;
}

void STM32SingleWireSerial::configureRxInterrupt(int enable)
{
    // Reception goes through receiveDMA(): no interrupt per byte.
    (void)enable;
}

int STM32SingleWireSerial::setMode(SingleWireMode sw)
{
    if (sw == SingleWireRx) {
        configureTx(0);
        configureRx(1);
    }
    else if (sw == SingleWireTx) {
        configureRx(0);
        configureTx(1);
    }
    else {
        configureTx(0);
        configureRx(0);
    }

    return DEVICE_OK;
}

int STM32SingleWireSerial::putc(char c)
{
    return send((uint8_t*)&c, 1);
}

int STM32SingleWireSerial::getc()
{
    if (!(state & STATE_RX)) setMode(SingleWireRx);

    const uint32_t flags = USART1->ISR;
    if (flags & ERROR_FLAGS) USART1->ICR = ERROR_CLEAR;
    if (!(flags & USART_ISR_RXNE)) return DEVICE_NO_DATA;

    return (int)(USART1->RDR & 0xFF);
}

int STM32SingleWireSerial::send(uint8_t* buf, int len)
{
    if (buf == nullptr || len < 0) return DEVICE_INVALID_PARAMETER;
    if (state & STATE_DMA) return DEVICE_BUSY;
    if (!(state & STATE_TX)) setMode(SingleWireTx);

    for (int i = 0; i < len; i++) {
        while (!(USART1->ISR & USART_ISR_TXE)) {
        }
        USART1->TDR = buf[i];
    }
    while (!(USART1->ISR & USART_ISR_TC)) {
    }

    return len;
}

int STM32SingleWireSerial::receive(uint8_t* buf, int len)
{
    if (buf == nullptr || len < 0) return DEVICE_INVALID_PARAMETER;
    if (state & STATE_DMA) return DEVICE_BUSY;
    if (!(state & STATE_RX)) setMode(SingleWireRx);

    for (int i = 0; i < len; i++) {
        uint32_t waited = 0;
        while (!(USART1->ISR & USART_ISR_RXNE)) {
            if (waited >= POLL_LIMIT_US) return DEVICE_CANCELLED;
            target_wait_us(10);
            waited += 10;
        }
        buf[i] = (uint8_t)(USART1->RDR & 0xFF);
    }

    return DEVICE_OK;
}

int STM32SingleWireSerial::sendDMA(uint8_t* data, int len)
{
    if (data == nullptr || len <= 0 || len > 0xFFFF) return DEVICE_INVALID_PARAMETER;

    target_disable_irq();
    stopTransfers();
    pinToUsart(true);

    dmaLength        = (uint16_t)len;
    txChannel->CPAR  = (uint32_t)&USART1->TDR;
    txChannel->CMAR  = (uint32_t)data;
    txChannel->CNDTR = (uint32_t)len;

    breakSent        = false;
    state            = STATE_TX | STATE_DMA;
    USART1->CR3 |= USART_CR3_DMAT;
    USART1->CR1 |= USART_CR1_TE;
    // The first byte is in the transmit register before the idle character that TE sends is
    // over, so "transmission complete" only shows after the last stop bit.
    txChannel->CCR = DMA_CCR_DIR | DMA_CCR_MINC | DMA_CCR_PL_1 | (breakAfterDma ? DMA_CCR_TCIE : 0) | DMA_CCR_EN;
    USART1->ICR    = USART_ICR_TCCF;
    USART1->CR1 |= USART_CR1_TCIE;
    target_enable_irq();

    return DEVICE_OK;
}

int STM32SingleWireSerial::receiveDMA(uint8_t* data, int len)
{
    if (data == nullptr || len <= 0 || len > 0xFFFF) return DEVICE_INVALID_PARAMETER;

    target_disable_irq();
    stopTransfers();
    pinToUsart(false);

    dmaLength        = (uint16_t)len;
    rxChannel->CPAR  = (uint32_t)&USART1->RDR;
    rxChannel->CMAR  = (uint32_t)data;
    rxChannel->CNDTR = (uint32_t)len;
    rxChannel->CCR   = DMA_CCR_MINC | DMA_CCR_PL_1 | DMA_CCR_EN;

    state            = STATE_RX | STATE_DMA;
    USART1->RQR      = USART_RQR_RXFRQ;
    USART1->ICR      = ERROR_CLEAR;
    // With DMAR, EIE raises the interrupt on a framing error: the break that ends a frame.
    USART1->CR3 |= USART_CR3_DMAR | USART_CR3_EIE;
    USART1->CR1 |= USART_CR1_RE;
    target_enable_irq();

    return DEVICE_OK;
}

int STM32SingleWireSerial::abortDMA()
{
    target_disable_irq();
    stopTransfers();
    target_enable_irq();

    return DEVICE_OK;
}

int STM32SingleWireSerial::getBytesReceived()
{
    return (int)dmaLength - (int)rxChannel->CNDTR;
}

int STM32SingleWireSerial::getBytesTransmitted()
{
    return (int)dmaLength - (int)txChannel->CNDTR;
}

// The pin low for breakUs, then released. Interrupts must be off, or this one at the top priority.
// The registers, and the cycle counter read here: a call to the pin object, or even to
// target_wait_us(), adds microseconds that depend on the clock and on the build flags.
void STM32SingleWireSerial::pulseLow()
{
    const bool counting   = (DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk) != 0;
    const uint32_t cycles = breakUs * (SystemCoreClock / 1'000'000);
    const uint32_t shift  = 2 * __CLZ(__RBIT(pinMask));
    const uint32_t input  = port->MODER & ~(3UL << shift);
    const uint32_t output = input | (1UL << shift);

    port->BRR             = pinMask;
    port->MODER           = output;
    const uint32_t start  = DWT->CYCCNT;
    if (counting) {
        while (DWT->CYCCNT - start < cycles) {
        }
    }
    else {
        target_wait_us(breakUs);
    }
    // Released, not driven high: another device may already pull the line low.
    port->MODER = input;
}

int STM32SingleWireSerial::sendBreak()
{
    if (state & STATE_DMA) return DEVICE_BUSY;

    target_disable_irq();
    if (!breakSent) {
        // After a transmission the pin already left its object: see pinToUsart().
        if (state == STATE_IDLE) pin.disconnect();
        LL_GPIO_SetPinPull(port, pinMask, LL_GPIO_PULL_UP);
        LL_GPIO_SetPinOutputType(port, pinMask, LL_GPIO_OUTPUT_PUSHPULL);
        pulseLow();
    }
    breakSent = false;
    stopTransfers();
    state = STATE_IDLE;
    target_enable_irq();

    return DEVICE_OK;
}

// The DMA has handed the last byte to the USART, which still sends the one before: the end of the
// frame is at most two bytes away. Waiting for it here makes the break follow the last stop bit,
// even when this interrupt comes late or when another one is running at a lower priority.
void STM32SingleWireSerial::handleSendDmaInterrupt()
{
    const bool complete = (DMA1->ISR & DMA_ISR_TCIF3) != 0;
    DMA1->IFCR          = DMA_IFCR_CGIF3;
    if (!complete || !breakAfterDma || state != (STATE_TX | STATE_DMA)) return;

    // Twice the time of two bytes: past it, the callback sends the break.
    const uint32_t limit = 40 * (SystemCoreClock / baud);
    const uint32_t start = DWT->CYCCNT;
    while (!(USART1->ISR & USART_ISR_TC)) {
        if (DWT->CYCCNT - start > limit || !(DWT->CTRL & DWT_CTRL_CYCCNTENA_Msk)) return;
    }
    pulseLow();
    breakSent = true;
    // USART_ISR_TC stays set: the interrupt of the USART comes next and calls the callback.
}

void STM32SingleWireSerial::handleInterrupt()
{
    const uint32_t flags = USART1->ISR;
    const uint8_t now    = state;

    if ((now & STATE_DMA) && (now & STATE_TX)) {
        if ((flags & USART_ISR_TC) && txChannel->CNDTR == 0) {
            // The last stop bit is on the line: the USART releases it.
            USART1->CR1 &= ~(USART_CR1_TCIE | USART_CR1_TE);
            USART1->CR3 &= ~USART_CR3_DMAT;
            txChannel->CCR = 0;
            state          = STATE_TX;
            if (cb != nullptr) cb(SWS_EVT_DATA_SENT);
        }
        else if (flags & USART_ISR_TC) {
            // the end of the idle frame that opens the transfer
            USART1->ICR = USART_ICR_TCCF;
        }
        return;
    }

    if ((now & STATE_DMA) && (now & STATE_RX)) {
        if (!(flags & (USART_ISR_FE | USART_ISR_ORE))) {
            // Noise on one bit: the frame goes on, its checksum will tell.
            USART1->ICR = USART_ICR_NECF;
            return;
        }
        {
            // A break: the frame is over. The channel keeps its count for getBytesReceived().
            USART1->CR3 &= ~(USART_CR3_DMAR | USART_CR3_EIE);
            USART1->CR1 &= ~USART_CR1_RE;
            USART1->ICR    = ERROR_CLEAR;
            rxChannel->CCR = rxChannel->CCR & ~DMA_CCR_EN;
            state          = STATE_RX;
            if (cb != nullptr) cb(SWS_EVT_DATA_RECEIVED);
        }
        return;
    }

    // Nothing runs: drop whatever asked for the interrupt.
    USART1->CR1 &= ~USART_CR1_TCIE;
    USART1->CR3 &= ~USART_CR3_EIE;
    USART1->ICR = ERROR_CLEAR | USART_ICR_TCCF;
}

#else  // not STM32WB: the serial port in half duplex, without DMA

STM32SingleWireSerial::STM32SingleWireSerial(STM32Pin& pin, uint16_t bufferSize, uint16_t id)
    : SingleWireSerial{pin, id},
      pin{pin},
      nc_pin{0, PinName::NC, PinCapability::PIN_CAPABILITY_ALL},
      serial{new STM32Serial(pin, nc_pin)}
{
}

void STM32SingleWireSerial::init(uint32_t baudrate, LengthSerial databits, ParitySerial parity, StopBitSerial stopBit)
{
    serial->init(baudrate, databits, parity, stopBit);
}

int STM32SingleWireSerial::putc(char c)
{
    return serial->putc(c);
}

int STM32SingleWireSerial::getc()
{
    return serial->getc();
}

int STM32SingleWireSerial::send(uint8_t* buf, int len)
{
    return serial->send(buf, len);
}

int STM32SingleWireSerial::receive(uint8_t* buf, int len)
{
    return serial->read(buf, len);
}

int STM32SingleWireSerial::setBaud(uint32_t baud)
{
    return serial->setBaud(baud);
}

uint32_t STM32SingleWireSerial::getBaud()
{
    return serial->getBaud();
}

int STM32SingleWireSerial::getBytesReceived()
{
    return serial->rxBufferedSize();
}

int STM32SingleWireSerial::getBytesTransmitted()
{
    return serial->txBufferedSize();
}

int STM32SingleWireSerial::sendBreak()
{
    return 0;
}

void STM32SingleWireSerial::configureRxInterrupt(int enable)
{
    return;
}

int STM32SingleWireSerial::configureTx(int enable)
{
    if (enable) {
        serial->enableHalfDuplexTransmitter();
        return 1;
    }

    return 0;
}

int STM32SingleWireSerial::configureRx(int enable)
{
    if (enable) {
        serial->enableHalfDuplexReceiver();
        return 1;
    }

    return 0;
}

#endif
