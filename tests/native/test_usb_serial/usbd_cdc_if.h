#pragma once

#include "fake_usb.h"

inline CDC_TransmitQueue_TypeDef TransmitQueue;
inline CDC_ReceiveQueue_TypeDef& ReceiveQueue = fakeCdc.queue;

inline void CDC_init() {}
inline void CDC_OnDataReceived(void (*callback)())
{
    fakeCdc.callback = callback;
}
inline bool CDC_connected()
{
    return true;
}
inline void CDC_continue_transmit() {}
inline bool CDC_resume_receive()
{
    return true;
}
