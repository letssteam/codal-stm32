#include "AdvertisingData.h"

#include <algorithm>

#include "GAP_const.h"
#include "ble_utils.h"

constexpr uint16_t SERVICEDTA_UUID = 0x181C;

std::array<uint8_t, 31> AdvertisingData::toData()
{
    std::array<uint8_t, 31> result = {0x00};
    uint8_t index                  = 0;

    // Flags
    if (isFlagsSet) {
        result[index++] = 2;
        result[index++] = 0x01;
        result[index++] = flags;
    }

    // local name: complete, or its beginning when it does not fit
    if (!localName.empty()) {
        const size_t size = std::min(localName.size(), result.size() - index - 2);
        const bool isCut  = size < localName.size();
        result[index++]   = size + 1;
        result[index++]   = (uint8_t)(isCut ? GAP_DataType::SHORT_LOCAL_NAME : GAP_DataType::COMPLETE_LOCAL_NAME);

        for (size_t i = 0; i < size; ++i) result[index++] = (uint8_t)localName[i];
    }

    // Send user data
    if (!userdata.empty() && index < 28) {
        const size_t size = std::min(userdata.size(), result.size() - index - 4);
        result[index++]   = size + 1 + 2;
        result[index++]   = (uint8_t)GAP_DataType::SERVICE_DATA;
        result[index++]   = BLE_Utils::getLsb(SERVICEDTA_UUID);
        result[index++]   = BLE_Utils::getMsb(SERVICEDTA_UUID);

        for (size_t i = 0; i < size; ++i) result[index++] = (uint8_t)userdata[i];
    }

    significantPartSize = index;
    return result;
}