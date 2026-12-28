#pragma once

#include "fake_usb.h"

inline CDC_TransmitQueue_TypeDef WebUSB_TransmitQueue;
inline CDC_ReceiveQueue_TypeDef& WebUSB_ReceiveQueue = fakeWebUsb.queue;

inline void webUSB_init() {}
inline void webUSB_OnDataReceived(void (*callback)())
{
    fakeWebUsb.callback = callback;
}
inline bool webUSB_connected()
{
    return true;
}
inline void webUSB_continue_transmit() {}
inline bool webUSB_resume_receive()
{
    return true;
}
