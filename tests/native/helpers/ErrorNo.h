#pragma once

enum ErrorCode {
    DEVICE_OK                = 0,
    DEVICE_INVALID_PARAMETER = -1'001,
    DEVICE_I2C_ERROR         = -1'010,
    DEVICE_INVALID_STATE     = -1'015,
};
