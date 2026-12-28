#pragma once

// The part of the Serial class of codal-core that STM32Serial uses. Each character goes to
// dataReceived(), which stores it and wakes the fiber that waits for it.

#include <string>

#include "STM32Pin.h"

namespace codal {

constexpr int DEVICE_OK = 0;

enum SerialMode { ASYNC, SYNC_SPINWAIT, SYNC_SLEEP };
enum SerialInterruptType { RxInterrupt, TxInterrupt };

class Serial {
  public:
    Serial(Pin&, Pin&, uint8_t rxBufferSize) : rxBuffSize(rxBufferSize) {}
    virtual ~Serial()        = default;

    virtual int putc(char c) = 0;
    virtual int getc()       = 0;

    void dataReceived(char c) { received += c; }
    int getChar(SerialMode) { return -1; }
    int sendChar(char) { return 0; }
    int read() { return -1; }
    int isReadable() { return 0; }
    int isWriteable() { return 0; }

    std::string received;

  protected:
    virtual int enableInterrupt(SerialInterruptType t)  = 0;
    virtual int disableInterrupt(SerialInterruptType t) = 0;
    virtual int setBaudrate(uint32_t baudrate)          = 0;
    virtual int configurePins(Pin& tx, Pin& rx)         = 0;

    int txBufferedSize() { return 0; }
    void dataTransmitted() {}

    // Serial::redirect() changes the pins, then sets this speed again.
    uint32_t baudrate = 0;

    // No buffer before the first read.
    uint8_t* rxBuff = nullptr;
    uint8_t rxBuffSize;
    volatile uint16_t rxBuffHead = 0;
    volatile uint16_t rxBuffTail = 0;
};

}  // namespace codal
