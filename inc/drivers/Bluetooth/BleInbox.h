#pragma once

#include <stdint.h>

#include "BleEventQueue.h"

/**
 * Sorts what the radio sends: the answers to the commands on one side, the
 * other events on the other side. Neither can take the place of the other: a
 * scan that fills the events never loses an answer, and an event is never taken
 * for an answer.
 *
 * It does not depend on the hardware: tests/native runs it on a computer.
 *
 * receive() may run in an interrupt while the program reads. The methods that
 * remove something, dropAnswer() and dropEvent(), must be called with the
 * interrupts disabled.
 */
class BleInbox {
  public:
    /** @return false when there is no room left: the event is lost, the others
     * are kept */
    bool receive(uint8_t code, const uint8_t* payload, uint8_t size)
    {
        const bool isAnswer = (code == COMMAND_COMPLETE && size >= 3) || (code == COMMAND_STATUS && size >= 4);
        return isAnswer ? answers.push(code, payload, size) : events.push(code, payload, size);
    }

    bool hasAnswer() const { return !answers.empty(); }

    /** The command of the first answer. Only when hasAnswer(). */
    uint16_t answerOpcode() const
    {
        const uint8_t* opcode = answers.payload() + (answers.code() == COMMAND_COMPLETE ? 1 : 2);
        return (uint16_t)(opcode[0] | (opcode[1] << 8));
    }

    /** What the command returns, its status first. Only when hasAnswer(). */
    const uint8_t* answer() const { return answers.payload() + (answers.code() == COMMAND_COMPLETE ? 3 : 0); }
    uint8_t answerSize() const { return answers.code() == COMMAND_COMPLETE ? answers.size() - 3 : 1; }

    void dropAnswer() { answers.pop(); }

    /** Bytes left to read in the first event, written as on a serial link: type,
     * code, size, payload. */
    uint8_t available() const
    {
        const uint16_t left = events.empty() ? 0 : EVENT_HEADER_SIZE + events.size() - position;
        return left > UINT8_MAX ? UINT8_MAX : left;
    }

    /** Reads bytes of the first event, never more than available(). */
    void read(uint8_t* data, uint8_t size)
    {
        for (uint8_t left = available(); size > 0 && left > 0; size--, left--) *data++ = byteAt(position++);
    }

    /** The whole event has been read: call dropEvent() to go to the next one. */
    bool eventIsRead() const { return !events.empty() && position == EVENT_HEADER_SIZE + events.size(); }

    void dropEvent()
    {
        events.pop();
        position = 0;
    }

  private:
    static constexpr uint8_t EVENT_PACKET       = 0x04;
    static constexpr uint8_t COMMAND_COMPLETE   = 0x0E;
    static constexpr uint8_t COMMAND_STATUS     = 0x0F;
    static constexpr uint16_t EVENT_HEADER_SIZE = 3;

    BleEventQueue<1> answers;
    BleEventQueue<3> events;
    uint16_t position = 0;

    uint8_t byteAt(uint16_t index) const
    {
        if (index == 0) return EVENT_PACKET;
        if (index == 1) return events.code();
        if (index == 2) return events.size();
        return events.payload()[index - EVENT_HEADER_SIZE];
    }
};
