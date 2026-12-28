// The FIFO of the SPI must not run empty during transfer(): this file is optimised even when the
// target is built with -O0.
#pragma GCC optimize("O2")

#include "STM32SPI.h"

#include <cstring>

#include "CodalConfig.h"
#include "CodalDmesg.h"
#include "ErrorNo.h"
#include "stm32yyxx_ll_spi.h"

using namespace codal;
using namespace std;

STM32SPI::STM32SPI(STM32Pin& miso, STM32Pin& mosi, STM32Pin& sclk, uint32_t freq, int mode, bool msbFirst)
    : SPI(),
      frequency(freq),
      mode(modeToSpiMode(mode)),
      isMsbFirst(msbFirst),
      isOnTransaction(false),
      isMISODisabled(false)
{
    pin_miso = (miso.name == PinNumber::NC) ? PinName::NC : (PinName)miso.name;
    pin_mosi = (mosi.name == PinNumber::NC) ? PinName::NC : (PinName)mosi.name;
    pin_sclk = (sclk.name == PinNumber::NC) ? PinName::NC : (PinName)sclk.name;
}

STM32SPI::~STM32SPI() {}

void STM32SPI::beginTransaction()
{
    if (isOnTransaction) return;

    hspi.Instance               = (SPI_TypeDef*)pinmap_peripheral(pin_sclk, PinMap_SPI_SCLK);
    hspi.Init.Mode              = SPI_MODE_MASTER;
    hspi.Init.Direction         = SPI_DIRECTION_2LINES;
    hspi.Init.DataSize          = SPI_DATASIZE_8BIT;
    hspi.Init.CLKPolarity       = getClockPolarity();
    hspi.Init.CLKPhase          = getClockPhase();
    hspi.Init.NSS               = SPI_NSS_SOFT;
    hspi.Init.BaudRatePrescaler = getPrescaler();
    hspi.Init.FirstBit          = isMsbFirst ? SPI_FIRSTBIT_MSB : SPI_FIRSTBIT_LSB;
    hspi.Init.TIMode            = SPI_TIMODE_DISABLE;
    hspi.Init.CRCCalculation    = SPI_CRCCALCULATION_DISABLE;
    hspi.Init.CRCPolynomial     = 7;
    hspi.Init.CRCLength         = SPI_CRC_LENGTH_DATASIZE;
    hspi.Init.NSSPMode          = SPI_NSS_PULSE_DISABLE;

    enableSPIClock();

    if (HAL_SPI_Init(&hspi) != HAL_OK) {
        Error_Handler();
    }

    GPIO_InitTypeDef GPIO_InitStruct;
    GPIO_TypeDef* port;

    // The low speed of a pin stops at a few MHz: the edges as fast as those of pin_function().
    if (pin_sclk != NC) {
        port                      = set_GPIO_Port_Clock(STM_PORT(pin_sclk));
        GPIO_InitStruct.Pin       = STM_LL_GPIO_PIN(pin_sclk);
        GPIO_InitStruct.Mode      = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull      = GPIO_PULLUP;
        GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
        GPIO_InitStruct.Alternate = STM_PIN_AFNUM(pinmap_function(pin_sclk, PinMap_SPI_SCLK));
        HAL_GPIO_Init(port, &GPIO_InitStruct);
    }

    if (pin_mosi != NC) {
        port                      = set_GPIO_Port_Clock(STM_PORT(pin_mosi));
        GPIO_InitStruct.Pin       = STM_LL_GPIO_PIN(pin_mosi);
        GPIO_InitStruct.Mode      = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull      = GPIO_PULLUP;
        GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
        GPIO_InitStruct.Alternate = STM_PIN_AFNUM(pinmap_function(pin_mosi, PinMap_SPI_MOSI));
        HAL_GPIO_Init(port, &GPIO_InitStruct);
    }

    if (pin_miso != NC && !isMISODisabled) {
        port                      = set_GPIO_Port_Clock(STM_PORT(pin_miso));
        GPIO_InitStruct.Pin       = STM_LL_GPIO_PIN(pin_miso);
        GPIO_InitStruct.Mode      = GPIO_MODE_AF_PP;
        GPIO_InitStruct.Pull      = GPIO_PULLUP;
        GPIO_InitStruct.Speed     = GPIO_SPEED_FREQ_VERY_HIGH;
        GPIO_InitStruct.Alternate = STM_PIN_AFNUM(pinmap_function(pin_miso, PinMap_SPI_MISO));
        HAL_GPIO_Init(port, &GPIO_InitStruct);
    }

    buffer.clear();
    isOnTransaction = true;
}

vector<uint8_t> STM32SPI::endTransaction(uint32_t timeout, bool skipReceive)
{
    if (!isOnTransaction) return vector<uint8_t>();

    auto result = vector<uint8_t>();
    result.reserve(buffer.size());

    // spi_init(&spi, frequency, mode, isMsbFirst);

    // spi_transfer(&spi, buffer.data(), result.data(), buffer.size(), timeout, skipReceive);

    // spi_deinit(&spi);

    __HAL_SPI_ENABLE(&hspi);

    for (size_t i = 0; i < buffer.size(); ++i) {
        hspi.Instance->CR2 |= (1) << 12;

        while ((hspi.Instance->SR & (1 << 1)) == 0);

        *((uint8_t*)(&hspi.Instance->DR)) = buffer[i];

        while (hspi.Instance->SR & (1 << 7));  // Wait for not busy

        while ((hspi.Instance->SR & (1 << 0)) == 0);  // Wait for the receiving area to be empty

        result.push_back(*((uint8_t*)(&hspi.Instance->DR)));
    }

    __HAL_SPI_DISABLE(&hspi);
    disableSPIClock();
    isOnTransaction = false;

    return result;
}

void STM32SPI::writeTransaction(uint8_t data)
{
    if (!isOnTransaction) return;
    buffer.push_back(data);
}

int STM32SPI::transfer(const uint8_t* data, uint32_t length)
{
    if (!isOnTransaction) return DEVICE_INVALID_STATE;
    if (length == 0) return DEVICE_OK;
    if (data == nullptr) return DEVICE_INVALID_PARAMETER;

    SPI_TypeDef* spi = hspi.Instance;
    __HAL_SPI_ENABLE(&hspi);

#ifdef SPI_SR_FTLVL
    // A write of 16 bits puts two bytes in the FIFO, the low one first: the order of the memory.
    for (; length >= 2; length -= 2, data += 2) {
        uint16_t pair;
        memcpy(&pair, data, sizeof(pair));
        while (!LL_SPI_IsActiveFlag_TXE(spi));
        LL_SPI_TransmitData16(spi, pair);
    }
#endif

    for (; length > 0; --length, ++data) {
        while (!LL_SPI_IsActiveFlag_TXE(spi));
        LL_SPI_TransmitData8(spi, *data);
    }

#ifdef SPI_SR_FTLVL
    while (LL_SPI_GetTxFIFOLevel(spi) != LL_SPI_TX_FIFO_EMPTY);
#else
    while (!LL_SPI_IsActiveFlag_TXE(spi));
#endif
    while (LL_SPI_IsActiveFlag_BSY(spi));

    // Nobody read the answers: endTransaction() must not take them for its own.
    while (LL_SPI_IsActiveFlag_RXNE(spi)) (void)LL_SPI_ReceiveData8(spi);
    LL_SPI_ClearFlag_OVR(spi);

    return DEVICE_OK;
}

uint8_t* STM32SPI::write(uint8_t* tx_buffer, uint8_t* rx_buffer, uint16_t len)
{
    // spi_init(&spi, frequency, mode, isMsbFirst);
    // spi_transfer(&spi, tx_buffer, rx_buffer, 1, 1000, false);
    // spi_deinit(&spi);
    // return rx_buffer;

    return 0;
}

int STM32SPI::write16(uint16_t data)
{
    // uint16_t tmp;
    // uint16_t result = 0;

    // if (isMsbFirst) {
    //     tmp  = ((data & 0xff00) >> 8) | ((data & 0xff) << 8);
    //     data = tmp;
    // }

    // spi_init(&spi, frequency, mode, isMsbFirst);
    // spi_transfer(&spi, (uint8_t*)&data, (uint8_t*)&result, sizeof(uint16_t), 1000, false);
    // spi_deinit(&spi);

    // if (isMsbFirst) {
    //     tmp    = ((result & 0xff00) >> 8) | ((result & 0xff) << 8);
    //     result = tmp;
    // }

    // return (int)result;
    return 0;
}

int STM32SPI::write(int data)
{
    // uint8_t sendData = data;
    // uint8_t result   = 0;

    // // miso_value = miso_pin->getDigitalValue();
    // spi_init(&spi, frequency, mode, isMsbFirst);
    // // miso_pin->setDigitalValue(miso_value, true);
    // spi_transfer(&spi, &sendData, &result, 1, 1000, true);
    // spi_deinit(&spi);

    // return (int)result;

    beginTransaction();
    writeTransaction(data);
    return (int)endTransaction()[0];
}

spi_mode_e STM32SPI::modeToSpiMode(int mode)
{
    switch (mode) {
        case 0:
            return SPI_MODE0_C;

        case 1:
            return SPI_MODE1_C;

        case 2:
            return SPI_MODE2_C;

        case 3:
            return SPI_MODE3_C;

        default:
            return SPI_MODE0_C;
    }
}