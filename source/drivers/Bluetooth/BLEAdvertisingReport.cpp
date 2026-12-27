#include "BLEAdvertisingReport.h"

#include <algorithm>

#include "ble_utils.h"

using namespace std;

// Position of the fields in the event
constexpr size_t ADDRESS     = 4;
constexpr size_t DATA_LENGTH = 10;
constexpr size_t DATA        = 11;

BLEAdvertisingReport::BLEAdvertisingReport(vector<uint8_t>& eventData)
    : rssi(0x7B), address(0, 0), flags(0xFF), name("")
{
    /**
     * WARNING :
     * Most of the time, there is only one report per event, but the BLE Specification allows more
     * It seems that the BLUENRG only sends one report per event.
     */

    // eventData[0] == 0x02 (Advertising report event)
    // uint8_t numReport = eventData[1];
    // uint8_t eventType   = eventData[2];
    // uint8_t addressType = eventData[3];
    if (eventData.size() < DATA) return;

    const uint8_t* a    = eventData.data() + ADDRESS;
    uint32_t addressLSB = ((uint32_t)a[3] << 24) | ((uint32_t)a[2] << 16) | ((uint32_t)a[1] << 8) | a[0];
    uint32_t addressMSB = ((uint32_t)a[5] << 8) | a[4];
    address             = BLEAddress(addressMSB, addressLSB);

    // The advertising data comes from any device nearby: no length in it can be trusted.
    const size_t announcedEnd = DATA + eventData[DATA_LENGTH];
    const size_t end          = min(announcedEnd, eventData.size());
    if (announcedEnd < eventData.size()) rssi = eventData[announcedEnd];

    for (size_t i = DATA; i < end;) {
        // the length counts the type and the value, not itself; 0 ends the data
        const size_t length = eventData[i++];
        if (length == 0 || length > end - i) break;

        const uint8_t* value   = eventData.data() + i + 1;
        const size_t valueSize = length - 1;

        switch (static_cast<GAP_DataType>(eventData[i])) {
            case GAP_DataType::FLAGS:
                if (valueSize >= 1) flags = value[0];
                break;

            case GAP_DataType::COMPLETE_LOCAL_NAME:
                name.clear();
                for (size_t n = 0; n < valueSize; ++n) name.push_back(BLE_Utils::safeChar(value[n]));
                break;

            case GAP_DataType::SERVICE_DATA:
                if (valueSize >= 2) {
                    GAPServiceData data;
                    data.uuid = ((uint16_t)value[1] << 8) | value[0];
                    data.data.assign(value + 2, value + valueSize);
                    serviceData.push_back(data);
                }
                break;

            default:
                break;
        }

        i += length;
    }
}
