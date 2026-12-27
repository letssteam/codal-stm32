#pragma once

#include "DMASingleWireSerial.h"
#include "STM32Pin.h"
#include "STM32Serial.h"
#include "uart.h"

namespace codal {

#if defined(STM32WBxx)

/**
 * A serial port on one wire, for the single wire protocols (Jacdac).
 *
 * USART1 in half-duplex mode on its TX pin, with the bytes carried by DMA: reception on DMA1
 * channel 2, transmission on DMA1 channel 3 (channel 1 is left to the microphone, channel 4 to
 * the SAI). The port never drives the line outside of a transmission.
 *
 * The interface is the one of `ZSingleWireSerial` in the other CODAL targets, as the Jacdac
 * physical layer of MakeCode (pxt-jacdac) uses it:
 *
 * - `sendDMA()` returns at once and calls the function given to `setIRQ()` with
 *   `SWS_EVT_DATA_SENT` once the last stop bit is on the line;
 * - `receiveDMA()` returns at once and calls it with `SWS_EVT_DATA_RECEIVED` when the buffer is
 *   full or when the line shows a break (a framing error), which ends a Jacdac frame;
 * - `setMode(SingleWireDisconnected)` gives the pin back as an input, to wait for an edge with
 *   `p.eventOn(DEVICE_PIN_INTERRUPT_ON_EDGE)`.
 *
 * The callback runs in the interrupt of the USART.
 */
class STM32SingleWireSerial : public DMASingleWireSerial {
  public:
    /**
     * @param pin the TX pin of USART1 (PB6 or PA9); it carries both directions
     * @param bufferSize unused, kept for the callers of the previous version
     * @param id the id of the component
     */
    STM32SingleWireSerial(STM32Pin& pin, uint16_t bufferSize = 32, uint16_t id = DEVICE_ID_SINGLE_WIRE_SERIAL);

    /** Sets the baud rate. 8 data bits, no parity, 1 stop bit: the other settings are not supported. */
    void init(uint32_t baudrate = 115'200, LengthSerial databits = LengthSerial::SERIAL_8_BITS,
              ParitySerial parity   = ParitySerial::SERIAL_NONE_PARITY,
              StopBitSerial stopBit = StopBitSerial::SERIAL_STOP_1);

    /** Sends one byte and waits for it to be on the line. */
    int putc(char c) final override;
    /** @return the byte received, or DEVICE_NO_DATA: never waits. */
    int getc() final override;

    /** Sends `len` bytes and waits for them to be on the line. */
    int send(uint8_t* buf, int len) final override;
    /** Receives `len` bytes, waiting 3 ms at most for each. @return DEVICE_OK or DEVICE_CANCELLED. */
    int receive(uint8_t* buf, int len) final override;

    int sendDMA(uint8_t* data, int len) final override;
    int receiveDMA(uint8_t* data, int len) final override;
    int abortDMA() final override;

    int setBaud(uint32_t baud) final override;
    uint32_t getBaud() final override;

    /** @return the bytes received by the current or the last receiveDMA(). */
    int getBytesReceived() final override;
    /** @return the bytes sent by the current or the last sendDMA(). */
    int getBytesTransmitted() final override;

    int setMode(SingleWireMode sw) final override;

    /**
     * Drives the line low for 10 bits (a break), then releases it: the pin ends as an input with
     * its pull-up, and the slow rise of the line adds to the pulse (3 us on a STeaMi).
     *
     * Jacdac modules were seen to restart when the pulse that ends a frame came 27 us after the
     * last stop bit: see setBreakAfterDMA().
     */
    int sendBreak() final override;

    /**
     * With `true`, each `sendDMA()` ends with the break by itself, before `SWS_EVT_DATA_SENT`: a
     * `sendBreak()` in the function given to `setIRQ()` then has nothing left to do. The break leaves
     * from an interrupt of the top priority that already waits when the last byte ends, so the other
     * interrupts do not delay it. To set for Jacdac. `false`, the default: `sendDMA()` sends the bytes
     * only, as in the other CODAL targets.
     */
    void setBreakAfterDMA(bool enable) { breakAfterDma = enable; }

    /** Body of the USART interrupt. */
    void handleInterrupt();

    /** Body of the interrupt of the DMA channel that sends. */
    void handleSendDmaInterrupt();

  protected:
    void configureRxInterrupt(int enable) final override;
    int configureTx(int) final override;
    int configureRx(int) final override;

  private:
    void pinToUsart(bool sending);
    void pinToInput();
    void stopTransfers();
    void pulseLow();

    STM32Pin& pin;
    GPIO_TypeDef* port;
    uint32_t pinMask;
    uint32_t alternate;
    uint32_t baud;
    uint32_t breakUs;
    bool breakAfterDma;
    volatile bool breakSent;
    uint16_t dmaLength;
    volatile uint8_t state;
};

#else

/**
 * A serial port on one wire, over STM32Serial. It has no DMA transfer and sees no break: it
 * cannot carry Jacdac. See the STM32WB version above.
 */
class STM32SingleWireSerial : public SingleWireSerial {
  public:
    STM32SingleWireSerial(STM32Pin& pin, uint16_t bufferSize = 32, uint16_t id = DEVICE_ID_SINGLE_WIRE_SERIAL);

    void init(uint32_t baudrate = 115'200, LengthSerial databits = LengthSerial::SERIAL_8_BITS,
              ParitySerial parity   = ParitySerial::SERIAL_NONE_PARITY,
              StopBitSerial stopBit = StopBitSerial::SERIAL_STOP_1);

    int putc(char c) final override;
    int getc() final override;

    int send(uint8_t* buf, int len) final override;
    int receive(uint8_t* buf, int len) final override;

    int setBaud(uint32_t baud) final override;
    uint32_t getBaud() final override;

    int getBytesReceived() final override;
    int getBytesTransmitted() final override;

    int sendBreak() final override;

  protected:
    void configureRxInterrupt(int enable) final override;
    int configureTx(int) final override;
    int configureRx(int) final override;

  private:
    STM32Pin& pin;
    STM32Pin nc_pin;
    STM32Serial* serial;
};

#endif

}  // namespace codal
