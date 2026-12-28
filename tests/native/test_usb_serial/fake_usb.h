#pragma once

// A fake USB: the test receives a packet when it wants. The two ports have the same functions, under other names.

#include <stdint.h>

#include <deque>
#include <string>

using CDC_ReceiveQueue_TypeDef = std::deque<uint8_t>;
struct CDC_TransmitQueue_TypeDef {};

struct FakeUsb {
    CDC_ReceiveQueue_TypeDef queue;
    void (*callback)() = nullptr;
};

inline FakeUsb fakeCdc, fakeWebUsb;
inline bool fakeUsbHeld = false;

inline void USBD_HoldInterrupts()
{
    fakeUsbHeld = true;
}
inline void USBD_ReleaseInterrupts()
{
    fakeUsbHeld = false;
}

inline int CDC_ReceiveQueue_ReadSize(CDC_ReceiveQueue_TypeDef* queue)
{
    return static_cast<int>(queue->size());
}
inline int CDC_ReceiveQueue_Dequeue(CDC_ReceiveQueue_TypeDef* queue)
{
    if (queue->empty()) return -1;
    const int byte = queue->front();
    queue->pop_front();
    return byte;
}
inline void CDC_TransmitQueue_Enqueue(CDC_TransmitQueue_TypeDef*, const uint8_t*, uint32_t) {}

// A packet arrives. False when the interrupts are held: it would wait in the USB.
inline bool fakeReceive(FakeUsb& usb, const std::string& packet)
{
    if (usb.callback == nullptr || fakeUsbHeld) return false;
    usb.queue.insert(usb.queue.end(), packet.begin(), packet.end());
    usb.callback();
    return true;
}
