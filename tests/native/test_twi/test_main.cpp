#include <twi.h>
#include <unity.h>

#include <vector>

// The real twi.c, with the headers of ST: only the functions of the HAL are fake.

struct FakeHal {
    HAL_StatusTypeDef accepts = HAL_OK;  // the answer to a new transfer
    int busyAttempts          = -1;      // after this number of refusals, transfers are accepted
    HAL_StatusTypeDef ready   = HAL_OK;  // the answer to "is the device there?"
    uint32_t error            = HAL_I2C_ERROR_NONE;
    bool endless              = false;
    uint32_t tick             = 0;

    int transfers = 0;
    int pings     = 0;
    uint16_t address;
    uint32_t options;
    std::vector<uint8_t> sent;
};

static FakeHal hal;
static i2c_t i2c;

static void startTransfer()
{
    hal.transfers++;
    if (hal.busyAttempts == 0) hal.accepts = HAL_OK;
    hal.busyAttempts--;
}

extern "C" {
uint32_t HAL_GetTick()
{
    return hal.tick++;
}

HAL_StatusTypeDef HAL_I2C_Master_Seq_Transmit_IT(I2C_HandleTypeDef*, uint16_t address, uint8_t* data, uint16_t size,
                                                 uint32_t options)
{
    startTransfer();
    hal.address = address;
    hal.options = options;
    hal.sent.assign(data, data + size);
    return hal.accepts;
}

HAL_StatusTypeDef HAL_I2C_Master_Seq_Receive_IT(I2C_HandleTypeDef*, uint16_t address, uint8_t* data, uint16_t size,
                                                uint32_t options)
{
    startTransfer();
    hal.address = address;
    hal.options = options;
    if (hal.accepts == HAL_OK && hal.error == HAL_I2C_ERROR_NONE) {
        for (uint16_t i = 0; i < size; i++) data[i] = i + 1;
    }
    return hal.accepts;
}

HAL_StatusTypeDef HAL_I2C_IsDeviceReady(I2C_HandleTypeDef*, uint16_t, uint32_t, uint32_t)
{
    hal.pings++;
    return hal.ready;
}

HAL_I2C_StateTypeDef HAL_I2C_GetState(const I2C_HandleTypeDef*)
{
    return hal.endless ? HAL_I2C_STATE_BUSY : HAL_I2C_STATE_READY;
}

uint32_t HAL_I2C_GetError(const I2C_HandleTypeDef*)
{
    return hal.error;
}
}

void setUp()
{
    hal              = FakeHal();
    i2c              = i2c_t();
    i2c.handle.State = HAL_I2C_STATE_READY;
}
void tearDown() {}

static uint8_t bytes[3] = {0x10, 0x20, 0x30};

void writes_the_bytes_at_the_address()
{
    i2c.handle.XferOptions = I2C_OTHER_FRAME;
    TEST_ASSERT_EQUAL(I2C_OK, i2c_master_write(&i2c, 0xEC, bytes, 3));

    TEST_ASSERT_EQUAL(1, hal.transfers);
    TEST_ASSERT_EQUAL_HEX(0xEC, hal.address);
    TEST_ASSERT_EQUAL_HEX(I2C_OTHER_FRAME, hal.options);
    TEST_ASSERT_EQUAL(3, hal.sent.size());
    TEST_ASSERT_EQUAL_HEX8_ARRAY(bytes, hal.sent.data(), 3);
}

void reads_the_bytes_at_the_address()
{
    uint8_t data[2] = {};
    i2c.handle.XferOptions = I2C_OTHER_AND_LAST_FRAME;
    TEST_ASSERT_EQUAL(I2C_OK, i2c_master_read(&i2c, 0xEC, data, 2));

    TEST_ASSERT_EQUAL_HEX(0xEC, hal.address);
    TEST_ASSERT_EQUAL_HEX(I2C_OTHER_AND_LAST_FRAME, hal.options);
    TEST_ASSERT_EQUAL(1, data[0]);
    TEST_ASSERT_EQUAL(2, data[1]);
}

// Nothing goes out when the HAL refuses a transfer, so it is not a success.
void a_refused_transfer_is_an_error()
{
    hal.accepts = HAL_ERROR;
    TEST_ASSERT_EQUAL(I2C_ERROR, i2c_master_write(&i2c, 0xEC, bytes, 3));
    TEST_ASSERT_EQUAL(I2C_ERROR, i2c_master_read(&i2c, 0xEC, bytes, 3));
    TEST_ASSERT_EQUAL(2, hal.transfers);
}

void tries_again_while_the_bus_is_busy()
{
    hal.accepts      = HAL_BUSY;
    hal.busyAttempts = 3;
    TEST_ASSERT_EQUAL(I2C_OK, i2c_master_write(&i2c, 0xEC, bytes, 3));
    TEST_ASSERT_EQUAL(4, hal.transfers);

    hal.accepts      = HAL_BUSY;
    hal.busyAttempts = 3;
    TEST_ASSERT_EQUAL(I2C_OK, i2c_master_read(&i2c, 0xEC, bytes, 3));
    TEST_ASSERT_EQUAL(8, hal.transfers);
}

void gives_up_on_a_bus_that_stays_busy()
{
    hal.accepts = HAL_BUSY;
    TEST_ASSERT_EQUAL(I2C_BUSY, i2c_master_write(&i2c, 0xEC, bytes, 3));
    TEST_ASSERT_EQUAL(I2C_BUSY, i2c_master_read(&i2c, 0xEC, bytes, 3));
}

void tells_what_went_wrong()
{
    struct {
        uint32_t error;
        i2c_status_e status;
    } const cases[] = {
        {HAL_I2C_ERROR_AF, I2C_NACK_DATA},
        {HAL_I2C_ERROR_BERR, I2C_ERROR},
        {HAL_I2C_ERROR_ARLO, I2C_ERROR},
        {HAL_I2C_ERROR_TIMEOUT, I2C_TIMEOUT},
    };
    for (auto& c : cases) {
        hal.error = c.error;
        TEST_ASSERT_EQUAL(c.status, i2c_master_write(&i2c, 0xEC, bytes, 3));
        TEST_ASSERT_EQUAL(c.status, i2c_master_read(&i2c, 0xEC, bytes, 3));
    }
}

void gives_up_on_a_transfer_that_never_ends()
{
    hal.endless = true;
    TEST_ASSERT_EQUAL(I2C_TIMEOUT, i2c_master_write(&i2c, 0xEC, bytes, 3));
    TEST_ASSERT_EQUAL(I2C_TIMEOUT, i2c_master_read(&i2c, 0xEC, bytes, 3));
}

void an_empty_write_asks_if_the_device_is_there()
{
    TEST_ASSERT_EQUAL(I2C_OK, i2c_master_write(&i2c, 0xEC, nullptr, 0));

    hal.ready = HAL_ERROR;
    TEST_ASSERT_EQUAL(I2C_NACK_ADDR, i2c_master_write(&i2c, 0xEC, nullptr, 0));

    TEST_ASSERT_EQUAL(2, hal.pings);
    TEST_ASSERT_EQUAL(0, hal.transfers);
}

int main()
{
    UNITY_BEGIN();
    RUN_TEST(writes_the_bytes_at_the_address);
    RUN_TEST(reads_the_bytes_at_the_address);
    RUN_TEST(a_refused_transfer_is_an_error);
    RUN_TEST(tries_again_while_the_bus_is_busy);
    RUN_TEST(gives_up_on_a_bus_that_stays_busy);
    RUN_TEST(tells_what_went_wrong);
    RUN_TEST(gives_up_on_a_transfer_that_never_ends);
    RUN_TEST(an_empty_write_asks_if_the_device_is_there);
    return UNITY_END();
}
