// The single wire protocols (Jacdac) switch a pin between input, output and edge interrupt within
// a few microseconds: this file is optimised even when the target is built with -O0.
#pragma GCC optimize("O2")

#include "STM32Pin.h"

#include "EventModel.h"
#include "PeripheralPins.h"
#include "PinConfigured.h"
#include "analog.h"
#include "codal_target_hal.h"
#include "clock.h"
#include "digital_io.h"
#include "interrupt.h"
#include "pins_arduino.h"
#include "stm32yyxx_ll_exti.h"

using namespace codal;

#ifndef DEFAULT_PWM_FREQ
    #define DEFAULT_PWM_FREQ 20'000
#endif

#ifndef PWM_SERVO_FREQ
    #define PWM_SERVO_FREQ 50
#endif

#ifndef ANALOG_PWM_RESOLUTION
    #define ANALOG_PWM_RESOLUTION 10
#endif

#ifndef ADC_SENSOR_RESOLUTION
    #define ADC_SENSOR_RESOLUTION 12
#endif

#ifndef ADC_OUPUT_RESOLUTION
    #define ADC_OUPUT_RESOLUTION 10
#endif

extern uint32_t g_anOutputPinConfigured[MAX_NB_PORT];
constexpr uint8_t INTERRUPT_ON_EDGE = 0x01;
constexpr uint8_t EVT_ON_EDGE       = 0x02;
constexpr uint8_t EVT_ON_PULSE      = 0x04;

// Priority of the interrupt of a pin in DEVICE_PIN_INTERRUPT_ON_EDGE mode: above the timers and
// the serial ports, as the single wire protocols expect.
constexpr uint32_t RAW_IRQ_PRIORITY = 1;

constexpr uint16_t EVENT_STATUS =
    IO_STATUS_EVENT_ON_EDGE | IO_STATUS_EVENT_PULSE_ON_EDGE | IO_STATUS_INTERRUPT_ON_EDGE;

// Position of a pin in its port (0 to 15) and its EXTI line.
static inline uint32_t pinPosition(PinNumber name)
{
    return STM_PIN(name);
}

static inline uint32_t extiLine(PinNumber name)
{
    return 1UL << pinPosition(name);
}

// True if the EXTI line of the pin is routed to its port.
static inline bool extiRoutedTo(PinNumber name)
{
#if defined(SYSCFG) && defined(GPIO_GET_INDEX)
    const uint32_t position = pinPosition(name);
    const uint32_t selected = (SYSCFG->EXTICR[position >> 2] >> (4 * (position & 3))) & 0xF;
    return selected == GPIO_GET_INDEX(get_GPIO_Port(STM_PORT(name)));
#else
    (void)name;
    return false;
#endif
}

static inline uint32_t llPull(codal::PullMode pull)
{
    switch (pull) {
        case codal::PullMode::Up:
            return LL_GPIO_PULL_UP;
        case codal::PullMode::Down:
            return LL_GPIO_PULL_DOWN;
        default:
            return LL_GPIO_PULL_NO;
    }
}

static inline uint32_t mapResolution(uint32_t value, uint32_t from, uint32_t to)
{
    if (from != to) {
        if (from > to) {
            value = (value < (uint32_t)(1 << (from - to))) ? 0 : ((value + 1) >> (from - to)) - 1;
        }
        else {
            if (value != 0) {
                value = ((value + 1) << (to - from)) - 1;
            }
        }
    }
    return value;
}

STM32Pin::STM32Pin(int id, PinNumber name, PinCapability capability)
    : codal::Pin(id, name, capability), pwm(nullptr), analogFrequency(DEFAULT_PWM_FREQ)
{
    this->pullMode = DEVICE_DEFAULT_PULLMODE;

    // Power up in a disconnected, low power state.
    // If we're unused, this is how it will stay...
    this->status                = 0x00;
    this->pulseInitialTimestamp = 0;
    this->eventFlags            = 0x0;
    this->extiAttached          = false;
    this->gpioReady             = false;

    if ((PIN_CAPABILITY_ANALOG & capability) && pin_in_pinmap((PinName)name, PinMap_PWM)) {
        pwm = new STM32PWM((PinName)name, analogFrequency);
    }
}

inline int map(codal::PullMode pinMode)
{
    switch (pinMode) {
        case PullMode::Up:
            return GPIO_PULLUP;
        case PullMode::Down:
            return GPIO_PULLDOWN;
        case PullMode::None:
            return GPIO_NOPULL;
    }

    return GPIO_NOPULL;
}

inline PinName to_pinName(PinNumber pin)
{
    return (PinName)pin;
}

void STM32Pin::disconnect()
{
    // Mask the edge interrupt: the line stays attached, so that eventOn() gets it back quickly.
    if (this->eventFlags != 0) {
        LL_EXTI_DisableIT_0_31(extiLine(this->name));
        this->eventFlags = 0x0;
    }

    this->status = 0x00;
    if (!(PIN_CAPABILITY_ANALOG & capability)) return;

    if (pwm != nullptr) {
        pwm->stop();
    }
}

int STM32Pin::setDigitalValue(int value)
{
    // Ensure we have a valid value.
    if (value < 0 || value > 1) return DEVICE_INVALID_PARAMETER;

    GPIO_TypeDef* port  = get_GPIO_Port(STM_PORT(this->name));
    const uint32_t mask = STM_LL_GPIO_PIN(this->name);

    // Move into a Digital output state if necessary.
    if (!(this->status & IO_STATUS_DIGITAL_OUT)) {
        disconnect();
        // A write to a port without its clock is lost.
        if (!this->gpioReady) set_GPIO_Port_Clock(STM_PORT(this->name));
        // The level first: the pin never drives the previous one.
        digital_io_write(port, mask, value);
        if (this->gpioReady) {
            // The port is clocked and the pin known: only its direction changes.
            LL_GPIO_SetPinOutputType(port, mask, LL_GPIO_OUTPUT_PUSHPULL);
            LL_GPIO_SetPinMode(port, mask, LL_GPIO_MODE_OUTPUT);
        }
        else {
            pin_function(to_pinName(this->name), STM_PIN_DATA(STM_MODE_OUTPUT_PP, map(this->pullMode), 0));
            this->gpioReady = true;
        }
        this->status |= IO_STATUS_DIGITAL_OUT;
        return DEVICE_OK;
    }

    digital_io_write(port, mask, value);
    return DEVICE_OK;
}

int STM32Pin::getDigitalValue()
{
    // Move into a Digital input state if necessary.
    if (!(status & (IO_STATUS_DIGITAL_IN | EVENT_STATUS))) {
        disconnect();
        if (this->gpioReady) {
            GPIO_TypeDef* port  = get_GPIO_Port(STM_PORT(this->name));
            const uint32_t mask = STM_LL_GPIO_PIN(this->name);
            LL_GPIO_SetPinPull(port, mask, llPull(this->pullMode));
            LL_GPIO_SetPinMode(port, mask, LL_GPIO_MODE_INPUT);
        }
        else {
            pin_function(to_pinName(this->name), STM_PIN_DATA(STM_PIN_INPUT, map(this->pullMode), 0));
            this->gpioReady = true;
        }
        status |= IO_STATUS_DIGITAL_IN;
    }

    uint8_t level = 0;
    level         = digital_io_read(get_GPIO_Port(STM_PORT(this->name)), STM_LL_GPIO_PIN(this->name));

    return (level) ? HIGH : LOW;
}

int STM32Pin::getAndSetDigitalValue(int value)
{
    if (value < 0 || value > 1) return DEVICE_INVALID_PARAMETER;

    if (!(status & (IO_STATUS_DIGITAL_IN | EVENT_STATUS))) return DEVICE_BUSY;

    GPIO_TypeDef* port  = get_GPIO_Port(STM_PORT(this->name));
    const uint32_t mask = STM_LL_GPIO_PIN(this->name);
    int result          = DEVICE_BUSY;

    // Nothing may happen between the reading of the line and the moment the pin drives it.
    target_disable_irq();
    if ((digital_io_read(port, mask) ? 1 : 0) == !value) {
        disconnect();
        digital_io_write(port, mask, value);
        LL_GPIO_SetPinOutputType(port, mask, LL_GPIO_OUTPUT_PUSHPULL);
        LL_GPIO_SetPinMode(port, mask, LL_GPIO_MODE_OUTPUT);
        this->status |= IO_STATUS_DIGITAL_OUT;
        result = DEVICE_OK;
    }
    target_enable_irq();

    return result;
}

int STM32Pin::setAnalogValue(int value)
{
    // check if this pin has an analogue mode...
    if (!(PIN_CAPABILITY_ANALOG & capability)) return DEVICE_NOT_SUPPORTED;

    if (pwm == nullptr) return DEVICE_NOT_SUPPORTED;

    if (!(status & IO_STATUS_ANALOG_OUT)) {
        disconnect();
        // not on the timer of the system clock
        if (!pwm->init()) return DEVICE_NOT_SUPPORTED;

        status = IO_STATUS_ANALOG_OUT;
    }

    // sanitise the level value
    if (value < 0 || value > DEVICE_PIN_MAX_OUTPUT) return DEVICE_INVALID_PARAMETER;

    if (pwm == nullptr) return DEVICE_NOT_SUPPORTED;

    pwm->setFrequency(analogFrequency);
    pwm->setDutyCycleFromResolution(value, ANALOG_PWM_RESOLUTION);
    if (!pwm->start()) return DEVICE_NOT_SUPPORTED;

    return DEVICE_OK;
}

int STM32Pin::setServoValue(int value, int range, int center)
{
    // check if this pin has an analogue mode...
    if (!(PIN_CAPABILITY_ANALOG & capability)) return DEVICE_NOT_SUPPORTED;

    if (pwm == nullptr) return DEVICE_NOT_SUPPORTED;

    // sanitise the servo level
    if (value < 0 || range < 1 || center < 1) return DEVICE_INVALID_PARAMETER;

    // clip - just in case
    if (value > DEVICE_PIN_MAX_SERVO_RANGE) value = DEVICE_PIN_MAX_SERVO_RANGE;

    // calculate the lower bound based on the midpoint
    int lower = (center - (range / 2)) * 1'000;

    value     = value * 1'000;

    // add the percentage of the range based on the value between 0 and 180
    int scaled = lower + (range * (value / DEVICE_PIN_MAX_SERVO_RANGE));

    return setServoPulseUs(scaled / 1'000);
}

int STM32Pin::getAnalogValue()
{
    // check if this pin has an analogue mode...
    if (!(PIN_CAPABILITY_ANALOG & capability)) return DEVICE_NOT_SUPPORTED;

    if (!(status & IO_STATUS_ANALOG_IN)) {
        disconnect();
        pin_function(to_pinName(this->name), STM_PIN_DATA(STM_PIN_ANALOG, map(this->pullMode), 0));

        status = IO_STATUS_ANALOG_IN;
    }

    uint32_t value = 0;
    PinName p      = to_pinName(this->name);
    if (p != NC) {
        value = adc_read_value(p, ADC_SENSOR_RESOLUTION);
        value = mapResolution(value, ADC_SENSOR_RESOLUTION, ADC_OUPUT_RESOLUTION);
    }

    uint16_t adc_offset = 0;

    if (value <= 0)
        adc_offset = value;
    else if (value > 4'095)
        adc_offset = value - 4'095;

    return (value - adc_offset);
}

int STM32Pin::isTouched()
{
    return DEVICE_NOT_SUPPORTED;
}

int STM32Pin::setServoPulseUs(uint32_t pulseWidthUs)
{
    // check if this pin has an analogue mode...
    if (!(PIN_CAPABILITY_ANALOG & capability)) return DEVICE_NOT_SUPPORTED;

    if (pwm == nullptr) return DEVICE_NOT_SUPPORTED;

    pwm->setFrequency(PWM_SERVO_FREQ);
    pwm->setDutyCycleFromUs(pulseWidthUs);
    if (!pwm->start()) return DEVICE_NOT_SUPPORTED;

    return DEVICE_OK;
}

int STM32Pin::setAnalogPeriod(int periodMs)
{
    // check if this pin has an analogue mode...
    if (!(PIN_CAPABILITY_ANALOG & capability)) return DEVICE_NOT_SUPPORTED;

    if (pwm == nullptr) return DEVICE_NOT_SUPPORTED;

    analogFrequency = (uint32_t)1'000 / periodMs;

    return DEVICE_OK;
}
int STM32Pin::setAnalogPeriodUs(uint32_t periodUs)
{
    // check if this pin has an analogue mode...
    if (!(PIN_CAPABILITY_ANALOG & capability)) return DEVICE_NOT_SUPPORTED;

    if (pwm == nullptr) return DEVICE_NOT_SUPPORTED;

    analogFrequency = (uint32_t)1'000'000 / periodUs;

    return DEVICE_OK;
}
uint32_t STM32Pin::getAnalogPeriodUs()
{
    // check if this pin has an analogue mode...
    if (!(PIN_CAPABILITY_ANALOG & capability)) return 0;

    if (pwm == nullptr) return 0;

    return (uint32_t)1'000'000 / analogFrequency;
}
int STM32Pin::setPull(PullMode newPullMode)
{
    if (pullMode == newPullMode) return DEVICE_OK;

    pullMode = newPullMode;

    // have to disconnect to flush the change to the hardware
    disconnect();
    getDigitalValue();

    return DEVICE_OK;
}

int STM32Pin::eventOn(int eventType)
{
    switch (eventType) {
        case DEVICE_PIN_INTERRUPT_ON_EDGE:
        case DEVICE_PIN_EVENT_ON_EDGE:
        case DEVICE_PIN_EVENT_ON_PULSE:
            enableRiseFallEvents(eventType);
            break;

        case DEVICE_PIN_EVENT_NONE:
            disableEvents();
            break;

        default:
            return DEVICE_INVALID_PARAMETER;
    }

    return DEVICE_OK;
}

void STM32Pin::eventRiseAndFall()
{
    // The interrupt is shared between several lines: a masked line may be called.
    if (this->eventFlags == 0) return;

    GPIO_PinState state = HAL_GPIO_ReadPin(get_GPIO_Port(STM_PORT(this->name)), STM_LL_GPIO_PIN(this->name));

    if (this->eventFlags & INTERRUPT_ON_EDGE && this->gpio_irq != NULL) this->gpio_irq(state);

    if (state == GPIO_PIN_RESET) {
        if (this->eventFlags & EVT_ON_EDGE) Event(this->id, DEVICE_PIN_EVT_FALL, CREATE_AND_FIRE);

        if (this->eventFlags & EVT_ON_PULSE) {
            if (getPolarity() > 0) {
                Event(this->id, DEVICE_PIN_EVT_PULSE_HI, getCurrentMicros() - this->pulseInitialTimestamp,
                      CREATE_AND_FIRE);
            }
            else {
                this->pulseInitialTimestamp = getCurrentMicros();
            }
        }
    }
    else {
        if (this->eventFlags & EVT_ON_EDGE) Event(this->id, DEVICE_PIN_EVT_RISE, CREATE_AND_FIRE);

        if (this->eventFlags & EVT_ON_PULSE) {
            if (getPolarity() > 0) {
                this->pulseInitialTimestamp = getCurrentMicros();
            }
            else {
                Event(this->id, DEVICE_PIN_EVT_PULSE_LO, getCurrentMicros() - this->pulseInitialTimestamp,
                      CREATE_AND_FIRE);
            }
        }
    }
}

/**
 * Enables interrupts at the hardware level and generates Codal Events when an interruption occurs
 * @param eventType The type of event to generate
 * @return DEVICE_OK if method is supported, DEVICE_NOT_SUPPORTED otherwise
 */
int STM32Pin::enableRiseFallEvents(int eventType)
{
    uint8_t flag;
    uint16_t statusFlag;

    switch (eventType) {
        case DEVICE_PIN_INTERRUPT_ON_EDGE:
            flag       = INTERRUPT_ON_EDGE;
            statusFlag = IO_STATUS_INTERRUPT_ON_EDGE;
            break;
        case DEVICE_PIN_EVENT_ON_EDGE:
            flag       = EVT_ON_EDGE;
            statusFlag = IO_STATUS_EVENT_ON_EDGE;
            break;
        case DEVICE_PIN_EVENT_ON_PULSE:
            flag       = EVT_ON_PULSE;
            statusFlag = IO_STATUS_EVENT_PULSE_ON_EDGE;
            break;
        default:
            return DEVICE_INVALID_PARAMETER;
    }

    // Edges are read on an input.
    getDigitalValue();

    this->eventFlags = eventFlags | flag;
    this->status |= statusFlag;

    if (this->extiAttached && extiRoutedTo(this->name)) {
        // The line is still ours: unmask it. The edges seen while it was masked are forgotten:
        // every interrupt from here on is an edge that came after this call.
        LL_EXTI_ClearFlag_0_31(extiLine(this->name));
        LL_EXTI_EnableIT_0_31(extiLine(this->name));
    }
    else {
        set_GPIO_Port_Clock(STM_PORT(this->name));
        stm32_interrupt_enable(get_GPIO_Port(STM_PORT(this->name)), STM_LL_GPIO_PIN(this->name),
                               std::bind(&STM32Pin::eventRiseAndFall, this), GPIO_MODE_IT_RISING_FALLING);
        this->extiAttached = true;
    }

    if (eventType == DEVICE_PIN_INTERRUPT_ON_EDGE) {
        NVIC_SetPriority(stm32_interrupt_irqn(STM_LL_GPIO_PIN(this->name)), RAW_IRQ_PRIORITY);
    }

    return DEVICE_OK;
}

int STM32Pin::disableEvents()
{
    if (this->eventFlags != 0 || (status & EVENT_STATUS)) {
        // Masked only: see disconnect(). The pin stays a digital input.
        LL_EXTI_DisableIT_0_31(extiLine(this->name));
        this->eventFlags = 0x0;
        this->status     = (this->status & ~EVENT_STATUS) | IO_STATUS_DIGITAL_IN;
    }

    return DEVICE_OK;
}
