#include "STM32I2C.h"

#include "PeripheralPins.h"
#include "codal_target_hal.h"
#include "digital_io.h"

using namespace std;
using namespace codal;

static constexpr uint32_t I2C_OWN_ADDRESS = 0x33;

STM32I2C::STM32I2C(STM32Pin& sda, STM32Pin& scl)
    : I2C(sda, scl), frequency(100'000), currentAddress(0), isOnTransmission(false)
{
    i2c.sda           = (PinName)sda.name;
    i2c.scl           = (PinName)scl.name;
    i2c.isMaster      = 1;
    i2c.generalCall   = 0;
    i2c.NoStretchMode = 0;
}

int STM32I2C::setFrequency(uint32_t frequency)
{
    // The peripheral knows three speeds: the fastest one that is not above what is asked.
    if (frequency >= 1'000'000)
        this->frequency = 1'000'000;
    else if (frequency >= 400'000)
        this->frequency = 400'000;
    else if (frequency >= 100'000)
        this->frequency = 100'000;
    else
        return DEVICE_INVALID_PARAMETER;

    return DEVICE_OK;
}

void STM32I2C::beginTransmission(uint16_t address)
{
    if (isOnTransmission) return;

    // target_disable_irq();

    isOnTransmission = true;
    currentAddress   = address;
    dataToSent.clear();
}

i2c_status_e STM32I2C::endTransmission(bool sendStop)
{
    if (!isOnTransmission) return i2c_status_e::I2C_ERROR;

    i2c_init(&i2c, frequency, I2C_OWN_ADDRESS);

    // In one piece: each call starts again with the address, and the device would take the next byte as a register.
    // Without data, it only tells if the device answers.
    setXferOptions(sendStop);
    i2c_status_e lastStatus = i2c_master_write(&i2c, currentAddress, dataToSent.data(), dataToSent.size());

    i2c_deinit(&i2c);
    if (lastStatus != I2C_OK) freeBus();
    isOnTransmission = false;
    currentAddress   = 0;

    return lastStatus;
    // target_enable_irq();
}

bool STM32I2C::isDeviceAvailable(uint8_t address)
{
    bool result = false;
    i2c_init(&i2c, frequency, I2C_OWN_ADDRESS);
    result = i2c_IsDeviceReady(&i2c, address, 3) == i2c_status_e::I2C_OK;
    i2c_deinit(&i2c);
    if (!result) freeBus();

    return result;
}

int STM32I2C::write(uint8_t data)
{
    if (!isOnTransmission) {
        return 0;
    }

    dataToSent.push_back(data);

    return DEVICE_OK;
}

int STM32I2C::write(uint8_t* data, size_t len)
{
    if (!isOnTransmission) {
        return 0;
    }

    dataToSent.insert(dataToSent.end(), data, data + len);

    return DEVICE_OK;
}

void STM32I2C::writeRegister(uint8_t reg, uint8_t value)
{
    write(reg);
    write(value);
}

vector<uint8_t> STM32I2C::read(uint8_t address, size_t len, bool sendStop)
{
    // target_disable_irq();

    vector<uint8_t> data(len);

    i2c_init(&i2c, frequency, I2C_OWN_ADDRESS);

    setXferOptions(sendStop);
    i2c_status_e status = i2c_master_read(&i2c, address, data.data(), len);

    i2c_deinit(&i2c);
    if (status != I2C_OK) freeBus();

    // target_enable_irq();

    return data;
}

vector<uint8_t> STM32I2C::readRegister(uint8_t address, uint8_t reg, size_t len, bool sendStop)
{
    beginTransmission(address);
    write(reg);
    endTransmission(false);

    return read(address, len, sendStop);
}

int STM32I2C::write(uint16_t address, uint8_t* data, int len, bool repeated)
{
    beginTransmission(address);
    write(data, len);

    return endTransmission(!repeated) == I2C_OK ? DEVICE_OK : DEVICE_I2C_ERROR;
}

int STM32I2C::read(uint16_t address, uint8_t* data, int len, bool repeated)
{
    i2c_init(&i2c, frequency, I2C_OWN_ADDRESS);
    setXferOptions(!repeated);
    i2c_status_e status = i2c_master_read(&i2c, address, data, len);
    i2c_deinit(&i2c);

    if (status == I2C_OK) return DEVICE_OK;

    freeBus();
    memset(data, 0, len);
    return DEVICE_I2C_ERROR;
}

void STM32I2C::setXferOptions(bool sendStop)
{
#if defined(I2C_OTHER_FRAME)
    if (sendStop) {
        i2c.handle.XferOptions = I2C_OTHER_AND_LAST_FRAME;
    }
    else {
        i2c.handle.XferOptions = I2C_OTHER_FRAME;
    }
#endif
}

// A device cut in the middle of a byte waits for the clock, with SDA low: i2c_init() resets our side only. As
// TwoWire::recoverBus() of the Arduino core.
void STM32I2C::freeBus()
{
    pin_function(i2c.sda, STM_PIN_DATA(STM_PIN_INPUT, LL_GPIO_PULL_NO, 0));

    // SDA can still be low for a moment after a refused address: this is not a blocked bus.
    bool held = true;
    for (int i = 0; held && i < 10; i++) {
        held = digitalReadFast(i2c.sda) == LOW;
        if (held) target_wait_us(10);
    }

    if (held) {
        digitalWriteFast(i2c.scl, HIGH);
        pin_function(i2c.scl, STM_PIN_DATA(STM_MODE_OUTPUT_OD, LL_GPIO_PULL_NO, 0));
        for (int i = 0; i < 20; i++) {
            digitalWriteFast(i2c.scl, LOW);
            target_wait_us(10);
            digitalWriteFast(i2c.scl, HIGH);
            target_wait_us(10);
        }
        pin_function(i2c.scl, STM_PIN_DATA(STM_MODE_ANALOG, LL_GPIO_PULL_NO, 0));
    }

    // As i2c_deinit() leaves it.
    pin_function(i2c.sda, STM_PIN_DATA(STM_MODE_ANALOG, LL_GPIO_PULL_NO, 0));
}
