#pragma once

// The SPI of the STM32WB for STM32SPI.cpp: the names of the HAL and of the LL library that it uses, over a
// peripheral with its two FIFO of 4 bytes. It stands for inc/STM32Pin.h, whose guard it takes.
#define CODAL_STM32_PIN_H

#include <cstddef>
#include <cstdint>
#include <deque>
#include <vector>

#include "ErrorNo.h"

// ---------------------------------------------------------------- Peripheral

struct SPI_TypeDef {
    uint32_t CR1, CR2, SR, DR;
};

struct FakeSpi {
    std::vector<uint8_t> sent;     // on the wire
    std::deque<uint8_t> tx, rx;    // the FIFO
    bool overrun         = false;  // an answer was lost
    size_t deepest       = 0;      // most bytes waiting in the FIFO
    unsigned pairs       = 0;      // writes of 16 bits
    bool sentWhileClosed = false;

    void push(SPI_TypeDef* spi, uint8_t value);
    void shift();  // one byte leaves, and its answer comes
};

inline FakeSpi fakeSpi;
inline SPI_TypeDef fakeSpi1;

#define SPI1_BASE 1
#define SPI1 (&fakeSpi1)
#define SPI_SR_FTLVL 0x1800
#define SPI_CR1_SPE 0x40

inline void FakeSpi::push(SPI_TypeDef* spi, uint8_t value)
{
    sentWhileClosed = sentWhileClosed || !(spi->CR1 & SPI_CR1_SPE);
    tx.push_back(value);
    deepest = tx.size() > deepest ? tx.size() : deepest;
}

inline void FakeSpi::shift()
{
    if (tx.empty()) return;
    sent.push_back(tx.front());
    if (rx.size() < 4)
        rx.push_back(static_cast<uint8_t>(~tx.front()));
    else
        overrun = true;
    tx.pop_front();
}

// ---------------------------------------------------------------- LL. Each question lets one byte go.

#define LL_SPI_TX_FIFO_EMPTY 0u

inline uint32_t LL_SPI_IsActiveFlag_TXE(SPI_TypeDef*)
{
    fakeSpi.shift();
    return fakeSpi.tx.size() <= 2;
}
inline uint32_t LL_SPI_GetTxFIFOLevel(SPI_TypeDef*)
{
    fakeSpi.shift();
    return static_cast<uint32_t>(fakeSpi.tx.size());
}
inline uint32_t LL_SPI_IsActiveFlag_BSY(SPI_TypeDef*)
{
    return !fakeSpi.tx.empty();
}
inline uint32_t LL_SPI_IsActiveFlag_RXNE(SPI_TypeDef*)
{
    return !fakeSpi.rx.empty();
}
inline void LL_SPI_TransmitData8(SPI_TypeDef* spi, uint8_t value)
{
    fakeSpi.push(spi, value);
}
inline void LL_SPI_TransmitData16(SPI_TypeDef* spi, uint16_t value)
{
    fakeSpi.pairs++;
    fakeSpi.push(spi, value & 0xFF);
    fakeSpi.push(spi, value >> 8);
}
inline uint8_t LL_SPI_ReceiveData8(SPI_TypeDef*)
{
    const uint8_t value = fakeSpi.rx.front();
    fakeSpi.rx.pop_front();
    return value;
}
inline void LL_SPI_ClearFlag_OVR(SPI_TypeDef*)
{
    fakeSpi.overrun = false;
}

// ---------------------------------------------------------------- HAL

enum HAL_StatusTypeDef { HAL_OK };
enum {
    SPI_MODE_MASTER,
    SPI_DIRECTION_2LINES,
    SPI_DATASIZE_8BIT,
    SPI_NSS_SOFT,
    SPI_TIMODE_DISABLE,
    SPI_CRCCALCULATION_DISABLE,
    SPI_CRC_LENGTH_DATASIZE,
    SPI_NSS_PULSE_DISABLE,
    SPI_FIRSTBIT_MSB,
    SPI_FIRSTBIT_LSB,
    SPI_PHASE_1EDGE,
    SPI_PHASE_2EDGE,
    SPI_POLARITY_LOW,
    SPI_POLARITY_HIGH
};
enum {
    SPI_BAUDRATEPRESCALER_2,
    SPI_BAUDRATEPRESCALER_4,
    SPI_BAUDRATEPRESCALER_8,
    SPI_BAUDRATEPRESCALER_16,
    SPI_BAUDRATEPRESCALER_32,
    SPI_BAUDRATEPRESCALER_64,
    SPI_BAUDRATEPRESCALER_128,
    SPI_BAUDRATEPRESCALER_256
};

struct SPI_InitTypeDef {
    uint32_t Mode, Direction, DataSize, CLKPolarity, CLKPhase, NSS, BaudRatePrescaler, FirstBit, TIMode, CRCCalculation,
        CRCPolynomial, CRCLength, NSSPMode;
};
struct SPI_HandleTypeDef {
    SPI_TypeDef* Instance;
    SPI_InitTypeDef Init;
};

inline SPI_InitTypeDef fakeInit;

inline HAL_StatusTypeDef HAL_SPI_Init(SPI_HandleTypeDef* handle)
{
    fakeInit = handle->Init;
    return HAL_OK;
}
inline void Error_Handler() {}

#define __HAL_SPI_ENABLE(handle) ((handle)->Instance->CR1 |= SPI_CR1_SPE)
#define __HAL_SPI_DISABLE(handle) ((handle)->Instance->CR1 &= ~SPI_CR1_SPE)
#define __HAL_RCC_SPI1_CLK_ENABLE()
#define __HAL_RCC_SPI1_CLK_DISABLE()

struct GPIO_TypeDef {};
struct GPIO_InitTypeDef {
    uint32_t Pin, Mode, Pull, Speed, Alternate;
};
enum { GPIO_MODE_AF_PP, GPIO_PULLUP };
enum { GPIO_SPEED_FREQ_LOW, GPIO_SPEED_FREQ_MEDIUM, GPIO_SPEED_FREQ_HIGH, GPIO_SPEED_FREQ_VERY_HIGH };

inline std::vector<GPIO_InitTypeDef> fakePins;  // given to the SPI

inline void HAL_GPIO_Init(GPIO_TypeDef*, GPIO_InitTypeDef* init)
{
    fakePins.push_back(*init);
}

// ---------------------------------------------------------------- Pins and clock of the board

enum class PinNumber { NC = -1 };
enum PinName : int { NC = -1 };

enum { PinMap_SPI_MISO, PinMap_SPI_MOSI, PinMap_SPI_SCLK };
#define STM_PORT(pin) 0
#define STM_LL_GPIO_PIN(pin) static_cast<uint32_t>(pin)
#define STM_PIN_AFNUM(function) 0

inline GPIO_TypeDef* set_GPIO_Port_Clock(uint32_t)
{
    return nullptr;
}
inline void* pinmap_peripheral(PinName, int)
{
    return SPI1;
}
inline int pinmap_function(PinName, int)
{
    return 0;
}

enum spi_mode_e { SPI_MODE0_C, SPI_MODE1_C, SPI_MODE2_C, SPI_MODE3_C };
#define SPI_SPEED_CLOCK_DIV2_MHZ 2u
#define SPI_SPEED_CLOCK_DIV4_MHZ 4u
#define SPI_SPEED_CLOCK_DIV8_MHZ 8u
#define SPI_SPEED_CLOCK_DIV16_MHZ 16u
#define SPI_SPEED_CLOCK_DIV32_MHZ 32u
#define SPI_SPEED_CLOCK_DIV64_MHZ 64u
#define SPI_SPEED_CLOCK_DIV128_MHZ 128u

inline uint32_t spi_getClkFreqInst(SPI_TypeDef*)
{
    return 64'000'000;
}

namespace codal {
class STM32Pin {
  public:
    explicit STM32Pin(int number) : name(static_cast<PinNumber>(number)) {}
    PinNumber name;
};

// The model of codal-core.
class SPI {
  public:
    virtual ~SPI() {}
    virtual int setFrequency(uint32_t frequency)    = 0;
    virtual int setMode(int mode, int bits = 8)     = 0;
    virtual int write(int data)                     = 0;
    virtual int transfer(const uint8_t*, uint32_t, uint8_t*, uint32_t) { return 1234; }
};
}  // namespace codal
