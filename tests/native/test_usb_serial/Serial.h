#pragma once

// The part of the Serial class of codal-core that the USB ports use. Each character goes to
// dataReceived(), which stores it and wakes the fiber that waits for it.

#include <string>

#include "STM32Pin.h"

namespace codal {

constexpr int DEVICE_OK = 0;

enum SerialMode { ASYNC, SYNC_SPINWAIT, SYNC_SLEEP };
enum SerialInterruptType { RxInterrupt, TxInterrupt };

class Serial {
  public:
    Serial(Pin&, Pin&) {}
    virtual ~Serial()        = default;

    virtual int init()       = 0;
    virtual int putc(char c) = 0;
    virtual int getc()       = 0;

    void dataReceived(char c) { received += c; }
    int getChar(SerialMode) { return -1; }

    std::string received;

  protected:
    virtual int enableInterrupt(SerialInterruptType t)  = 0;
    virtual int disableInterrupt(SerialInterruptType t) = 0;
    virtual int setBaudrate(uint32_t baudrate)          = 0;
    virtual int configurePins(Pin& tx, Pin& rx)         = 0;

    int txBufferedSize() { return 0; }
    void dataTransmitted() {}

    // No buffer before the first read.
    uint8_t* rxBuff              = nullptr;
    uint8_t rxBuffSize           = 21;
    volatile uint16_t rxBuffHead = 0;
    volatile uint16_t rxBuffTail = 0;
};

}  // namespace codal
