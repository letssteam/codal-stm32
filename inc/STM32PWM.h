#pragma once

#include "PinNames.h"
#include "pinmap.h"

namespace codal {
class STM32PWM {
  public:
    STM32PWM(PinName pin, uint32_t frequency);
    ~STM32PWM() {}

    /**
     * Configures the timer and the pin. Nothing is touched before: a pin that never does PWM leaves
     * its timer and its mode alone.
     *
     * @return false when the timer of the pin counts the time of the system (STM32LowLevelTimer)
     */
    bool init();
    void setFrequency(uint32_t freq);
    void setDutyCyle(uint8_t percent);
    void setDutyCycleFromResolution(uint32_t value, uint8_t resolution = 10);
    void setDutyCycleFromUs(uint32_t us);
    /** @return false when the PWM is not available on this pin: see init() */
    bool start();
    void stop();

  private:
    bool isStart;
    bool ready;
    PinName pinName;
    uint32_t timFunction;
    uint32_t frequency;

    TIM_OC_InitTypeDef sConfigOC;
    TIM_MasterConfigTypeDef sMasterConfig;
    TIM_HandleTypeDef htim;

    uint32_t getTimChannel(uint32_t channel);
    void enableRccClock(GPIO_TypeDef* port);
    void restart();
    uint32_t map(uint32_t x, uint32_t in_min, uint32_t in_max, uint32_t out_min, uint32_t out_max);
};
}  // namespace codal