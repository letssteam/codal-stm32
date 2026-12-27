# Tests of the hardware-independent code, on the computer. Same targets as arduino-steami-lib.
#   make test-native        every suite
#   make test-native-asan   the same under AddressSanitizer and UndefinedBehaviorSanitizer

#   make test-arm           the suites that need an ARM processor, emulated: arm-linux-gnueabihf-g++ and qemu-arm

# Unity v2.6.1
UNITY_COMMIT := cbcd08fa7de711053a3deec6339ee89cad5d2697
UNITY        := .build/unity-$(UNITY_COMMIT)
SUITES       := $(patsubst %/test_main.cpp,%,$(wildcard test_*/test_main.cpp))

# The sources of the library that each suite needs, from source/. None for a header.
# C_SOURCE is one more, in C, from the maker of the sensor: its warnings are left aside.
SOURCES_test_ble_advertising := $(addprefix drivers/Bluetooth/,AdvertisingData.cpp BLEAdvertisingReport.cpp BLERemoteDevice.cpp)
SOURCES_test_ble_hci         := $(addprefix drivers/Bluetooth/,HCI.cpp BLEDevice.cpp) $(SOURCES_test_ble_advertising)
SOURCES_test_frame_buffer    := frameBuffer.cpp
SOURCES_test_microphone      := pdm2pcm.cpp
SOURCES_test_i2c             := STM32I2C.cpp
SOURCES_test_apds9960        := STM32I2C.cpp drivers/APDS9960/APDS9960.cpp
SOURCES_test_bme280          := STM32I2C.cpp drivers/BME280/BME280.cpp
SOURCES_test_bq27441         := STM32I2C.cpp drivers/BQ27441/BQ27441.cpp
SOURCES_test_daplink_flash   := STM32I2C.cpp drivers/daplink_flash/daplink_flash.cpp
SOURCES_test_hts221          := STM32I2C.cpp drivers/HTS221/HTS221.cpp
SOURCES_test_ism330dl        := STM32I2C.cpp drivers/ISM330DL/ism330dl.cpp
SOURCES_test_lis2mdl         := STM32I2C.cpp drivers/LIS2MDL/lis2mdl.cpp
SOURCES_test_lsm6dsl         := STM32I2C.cpp drivers/LSM6DSL/LSM6DSL.cpp
C_SOURCE_test_lsm6dsl        := drivers/LSM6DSL/LSM6DSL_ACC_GYRO_Driver.c
SOURCES_test_mcp23009e       := STM32I2C.cpp drivers/MCP23009-E/mcp23009-e.cpp
C_SOURCE_test_twi            := twi.c
SOURCES_test_spi             := STM32SPI.cpp
SOURCES_test_wsen_pads       := STM32I2C.cpp drivers/WSEN-PADS/WSEN-PADS.cpp

# helpers/ comes first: its fakes stand for the headers of the board. char is unsigned on ARM.
SENSORS      := APDS9960 BME280 BQ27441 daplink_flash HTS221 ISM330DL LIS2MDL LSM6DSL MCP23009-E WSEN-PADS
BLUETOOTH    := ../../inc/drivers/Bluetooth
INCLUDES     := -Ihelpers -I../../inc -I../../inc/drivers -I$(BLUETOOTH) -I$(BLUETOOTH)/utils -I$(BLUETOOTH)/builders $(SENSORS:%=-I../../inc/drivers/%) -isystem $(UNITY)/src
FLAGS         = -g -O1 -funsigned-char -Wall -Wextra -Werror -Wno-unused-parameter $(INCLUDES)

# A suite of the low level takes the headers of ST instead of the fakes. It gives the functions of the HAL that it
# needs, and the linker drops the functions of the source that call the others. -fpermissive: these headers keep
# addresses on 32 bits.
SYSTEM       := ../../system
CMSIS        := $(SYSTEM)/CMSIS_5/CMSIS/Core/Include $(SYSTEM)/Drivers/CMSIS/Device/ST/STM32WBxx/Include
HAL_HEADERS  := ../../source ../../source/stm32 $(SYSTEM)/STM32WBxx $(SYSTEM)/Drivers/STM32WBxx_HAL_Driver/Inc $(CMSIS)
HAL_FLAGS    := -DSTM32WBxx -DSTM32WB55xx -DHAL_I2C_MODULE_ENABLED -DVARIANT_H='"no_variant.h"' -ffunction-sections -fdata-sections -Wl,--gc-sections -fpermissive -w
%/test_twi: INCLUDES := -Itest_twi $(HAL_HEADERS:%=-isystem %) -isystem $(UNITY)/src $(HAL_FLAGS)

# The SPI of the board, with its FIFO, is a fake one.
%/test_spi: INCLUDES := -Itest_spi $(INCLUDES)

SANITIZERS   := -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer

# The code in assembly. A Cortex-A7 runs the instructions of the Cortex-M4 that it uses.
ARM_SUITES   := $(patsubst %/test_main.cpp,%,$(wildcard arm_*/test_main.cpp))
ARM_FLAGS    := -g -O1 -static -Wl,--no-warn-execstack -mcpu=cortex-a7 -mthumb -mfpu=neon-vfpv4 -mfloat-abi=hard -Wall -Wextra -Werror -I../../inc -isystem $(UNITY)/src

.PHONY: test-native test-native-asan test-arm clean

test-native: $(SUITES:%=.build/plain/%)
	@set -e; for suite in $^; do echo "== $$suite"; ./$$suite; done

test-native-asan: $(SUITES:%=.build/asan/%)
	@set -e; for suite in $^; do echo "== $$suite"; ./$$suite; done

test-arm: $(ARM_SUITES:%=.build/arm/%)
	@set -e; for suite in $^; do echo "== $$suite"; qemu-arm ./$$suite; done

.build/asan/%: FLAGS += $(SANITIZERS)

# Always rebuilt: the suites are small, and this follows every change of the headers.
define BUILD
@mkdir -p $(@D)
$(CC) $(FLAGS) -c $(UNITY)/src/unity.c -o $@.unity.o
$(if $(C_SOURCE_$(@F)),$(CC) $(FLAGS) -w -c ../../source/$(C_SOURCE_$(@F)) -o $@.c.o)
$(CXX) -std=c++17 $(FLAGS) $< $(addprefix ../../source/,$(SOURCES_$(@F))) $(if $(C_SOURCE_$(@F)),$@.c.o) $@.unity.o -o $@
endef

.build/plain/%: %/test_main.cpp $(UNITY) FORCE
	$(BUILD)

.build/asan/%: %/test_main.cpp $(UNITY) FORCE
	$(BUILD)

.build/arm/%: %/test_main.cpp $(UNITY) FORCE
	@mkdir -p $(@D)
	arm-linux-gnueabihf-gcc $(ARM_FLAGS) -c $(UNITY)/src/unity.c -o $@.unity.o
	arm-linux-gnueabihf-g++ -std=c++17 $(ARM_FLAGS) $< ../../asm/CortexContextSwitch.S $@.unity.o -o $@

$(UNITY):
	git init -q $@.tmp
	git -C $@.tmp fetch -q --depth 1 https://github.com/ThrowTheSwitch/Unity $(UNITY_COMMIT)
	git -C $@.tmp checkout -q FETCH_HEAD
	mv $@.tmp $@

FORCE:

clean:
	rm -rf .build
