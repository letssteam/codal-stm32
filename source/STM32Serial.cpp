#include "STM32Serial.h"

#include "STM32Fault.h"
#include "stm32yyxx_ll_usart.h"

// required for gcc-6 (but not 7!)
#undef putc
#undef getc

using namespace codal;
using namespace std;

constexpr uint8_t STM32SERIAL_RX_BUFFER_SIZE = 128;

STM32Serial* codal::default_serial_debug     = nullptr;

// We need to be sure that this object should be constructed before any static STM32Serial object. I'm so sorry for
// that. Please don't judge me :)
std::map<serial_t*, STM32Serial*> STM32Serial::mapSerialInstance __attribute__((init_priority(102)));

STM32Serial::STM32Serial(STM32Pin& txPin, STM32Pin& rxPin)
    : Serial(txPin, rxPin, STM32SERIAL_RX_BUFFER_SIZE),
      rxPin(&rxPin),
      txPin(&txPin),
      databits(),
      parity(),
      stopBit(),
      serial(),
      baudrate()
{
    mapSerialInstance.insert(pair<serial_t*, STM32Serial*>(&serial, this));
}

STM32Serial::~STM32Serial()
{
    mapSerialInstance.erase(&serial);
}

void STM32Serial::init(uint32_t baudrate, LengthSerial databits, ParitySerial parity, StopBitSerial stopBit)
{
    this->baudrate   = baudrate;
    Serial::baudrate = baudrate;  // the one that redirect() sets again
    this->databits   = databits;
    this->parity     = parity;
    this->stopBit    = stopBit;

    serial.pin_tx    = (PinName)txPin->name;
    serial.pin_cts   = NC;
    serial.pin_rts   = NC;

    if (rxPin->name == PinNumber::NC) {
        serial.pin_rx = PinName::NC;
    }
    else {
        serial.pin_rx = (PinName)rxPin->name;
    }

    uart_init(&serial, baudrate, (uint32_t)databits, (uint32_t)parity, (uint32_t)stopBit, false, false, false);
    uart_attach_rx_callback(&serial, RxIRQ);
}

int STM32Serial::enableInterrupt(SerialInterruptType t)
{
    if (t == RxInterrupt) {
        uart_attach_rx_callback(&serial, RxIRQ);
        HAL_NVIC_EnableIRQ(serial.irq);  // the line above leaves it off when a reception already runs
    }
    else if (t == TxInterrupt) {
        while (txBufferedSize() > 0) {
            dataTransmitted();
        }
    }

    return DEVICE_OK;
}

int STM32Serial::disableInterrupt(SerialInterruptType t)
{
    // The transmission polls: only the reception has an interrupt.
    if (t == RxInterrupt) HAL_NVIC_DisableIRQ(serial.irq);

    return DEVICE_OK;
}

int STM32Serial::setBaudrate(uint32_t baudrate)
{
    this->baudrate = baudrate;

    uart_deinit(&serial);
    uart_init(&serial, baudrate, (uint32_t)databits, (uint32_t)parity, (uint32_t)stopBit, false, false, false);
    uart_attach_rx_callback(&serial, RxIRQ);  // uart_deinit() stopped the reception

    return DEVICE_OK;
}

int STM32Serial::configurePins(Pin& tx, Pin& rx)
{
    txPin         = (STM32Pin*)&tx;
    rxPin         = (STM32Pin*)&rx;

    serial.pin_rx = (PinName)rx.name;
    serial.pin_tx = (PinName)tx.name;

    uart_deinit(&serial);
    uart_init(&serial, baudrate, (uint32_t)databits, (uint32_t)parity, (uint32_t)stopBit, false, false, false);

    return DEVICE_OK;
}

int STM32Serial::putc(char c)
{
    return uart_write(&serial, c, 1);
}

int STM32Serial::getc()
{
    return this->getChar(ASYNC);
}

void STM32Serial::RxIRQ(serial_t* obj)
{
    unsigned char c;

    // Serial stores the character and wakes the fiber that waits for it.
    if (uart_getc(obj, &c) == 0) mapSerialInstance[obj]->dataReceived(static_cast<char>(c));
}

void STM32Serial::enableHalfDuplexTransmitter()
{
    uart_enable_tx(&serial);
}

void STM32Serial::enableHalfDuplexReceiver()
{
    uart_enable_rx(&serial);
}

bool STM32Serial::writeNow(const char* data, uint32_t length)
{
    USART_TypeDef* uart = serial.uart;
    if (uart == nullptr || !LL_USART_IsEnabled(uart)) return false;

    // The transmitter may be off (half duplex) and its interrupts must stay quiet.
    LL_USART_DisableIT_TXE(uart);
    LL_USART_DisableIT_TC(uart);
    LL_USART_EnableDirectionTx(uart);

    // A character lasts 87 µs at 115200 baud: the bound only avoids a dead port.
    const uint32_t patience = 200'000;

    for (uint32_t i = 0; i < length; i++) {
        volatile uint32_t turns = patience;
        while (turns != 0 && !LL_USART_IsActiveFlag_TXE(uart)) {
            turns = turns - 1;
        }
        LL_USART_TransmitData8(uart, (uint8_t)data[i]);
    }
    volatile uint32_t turns = patience;
    while (turns != 0 && !LL_USART_IsActiveFlag_TC(uart)) {
        turns = turns - 1;
    }
    return true;
}

extern "C" int codal_stm32_fault_write(const char* text, uint32_t length)
{
    if (default_serial_debug == nullptr) return 0;
    return default_serial_debug->writeNow(text, length) ? 1 : 0;
}

#ifdef __GNUC__
/* With GCC/RAISONANCE, small msg_info (option LD Linker->Libraries->Small msg_info
   set to 'Yes') calls __io_putchar() */

    #if !defined(PUTCHAR_PROTOTYPE)
        #define PUTCHAR_PROTOTYPE int __io_putchar(int ch)
/**
 * @brief Retargets the C library msg_info function to the USART.
 * @param None
 * @retval None
 */
extern "C" PUTCHAR_PROTOTYPE
{
    /* Place your implementation of fputc here */
    /* e.g. write a character to the serial port and Loop until the end of transmission */
    if (default_serial_debug != nullptr && default_serial_debug->isWriteable()) {
        return default_serial_debug->sendChar(ch);
    }
    return 0;
}
    #endif

    #if !defined(GETCHAR_PROTOTYPE)
        #define GETCHAR_PROTOTYPE int __io_getchar(void)
/**
 * @brief Retargets the C library scanf function to the USART.
 * @param None
 * @retval None
 */
extern "C" GETCHAR_PROTOTYPE
{
    /* Place your implementation of fgetc here */
    /* e.g. readwrite a character to the USART2 and Loop until the end of transmission */
    uint8_t ch = 0;
    if (default_serial_debug != nullptr && default_serial_debug->isReadable()) {
        ch = default_serial_debug->read();
    }
    return ch;
}
    #endif
#endif /* __GNUC__ */
