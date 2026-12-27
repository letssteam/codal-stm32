#pragma once

#include <stdint.h>
#include <string.h>

/**
 * Events received from the radio, first in first out, each with its whole payload.
 *
 * It does not depend on the hardware: tests/native runs it on a computer.
 *
 * push() may run in an interrupt while the program reads the first event: it only writes after the
 * events already stored. pop() moves them: call it with the interrupts disabled.
 */
template <uint8_t LONGEST_EVENTS>
class BleEventQueue {
  public:
    /** Room for LONGEST_EVENTS events of the longest size, or many short ones. */
    static constexpr uint16_t CAPACITY = LONGEST_EVENTS * (2 + 255);

    /** @return false when the event does not fit: it is dropped, the others are kept */
    bool push(uint8_t code, const uint8_t* payload, uint8_t size)
    {
        const uint16_t end = used;
        if (HEADER_SIZE + size > CAPACITY - end) return false;

        data[end]     = code;
        data[end + 1] = size;
        if (size > 0) memcpy(data + end + HEADER_SIZE, payload, size);
        used = end + HEADER_SIZE + size;
        return true;
    }

    bool empty() const { return used == 0; }

    /** The first event. Only when the queue is not empty; valid until pop(). */
    uint8_t code() const { return data[0]; }
    uint8_t size() const { return data[1]; }
    const uint8_t* payload() const { return data + HEADER_SIZE; }

    /** Removes the first event, if any. */
    void pop()
    {
        if (empty()) return;

        const uint16_t first = HEADER_SIZE + size();
        const uint16_t left  = used - first;
        memmove(data, data + first, left);
        used = left;
    }

  private:
    static constexpr uint16_t HEADER_SIZE = 2;

    uint8_t data[CAPACITY]                = {};
    volatile uint16_t used                = 0;
};
