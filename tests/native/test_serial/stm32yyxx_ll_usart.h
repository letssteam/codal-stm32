#pragma once

#include "uart.h"

inline bool LL_USART_IsEnabled(USART_TypeDef*)
{
    return false;
}
inline void LL_USART_DisableIT_TXE(USART_TypeDef*) {}
inline void LL_USART_DisableIT_TC(USART_TypeDef*) {}
inline void LL_USART_EnableDirectionTx(USART_TypeDef*) {}
inline bool LL_USART_IsActiveFlag_TXE(USART_TypeDef*)
{
    return true;
}
inline bool LL_USART_IsActiveFlag_TC(USART_TypeDef*)
{
    return true;
}
inline void LL_USART_TransmitData8(USART_TypeDef*, uint8_t) {}
