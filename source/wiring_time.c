/*
  Copyright (c) 2011 Arduino.  All right reserved.

  This library is free software; you can redistribute it and/or
  modify it under the terms of the GNU Lesser General Public
  License as published by the Free Software Foundation; either
  version 2.1 of the License, or (at your option) any later version.

  This library is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
  See the GNU Lesser General Public License for more details.

  You should have received a copy of the GNU Lesser General Public
  License along with this library; if not, write to the Free Software
  Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
*/

/**
 * @file wiring_time.c
 * @brief Time functions: millis(), micros(), delay() and _gettimeofday().
 */

#include "wiring_time.h"

#include <sys/time.h>

#include "clock.h"

#ifdef __cplusplus
extern "C" {
#endif
void yield(void);

/**
 * @brief Get the number of milliseconds since the board started.
 *
 * @note Interrupts are not disabled while the counter is read, see the ToDo in the implementation.
 *
 * @return Milliseconds since startup. Overflows after about 49 days.
 */
uint32_t millis(void)
{
    // ToDo: ensure no interrupts while reading the counter
    return getCurrentMillis();
}

/**
 * @brief Get the number of microseconds since the board started.
 *
 * Interrupt-compatible version.
 *
 * @return Microseconds since startup. Overflows after about 70 minutes.
 */
uint32_t micros(void)
{
    return getCurrentMicros();
}

/**
 * @brief Pause the program for the given number of milliseconds.
 *
 * Calls yield() while waiting, so cooperative threads can run.
 *
 * @param ms Number of milliseconds to pause.
 */
void delay(uint32_t ms)
{
    if (ms != 0) {
        uint32_t start = getCurrentMillis();
        do {
            yield();
        } while (getCurrentMillis() - start < ms);
    }
}

/**
 * @brief Gives the number of seconds and microseconds since the Epoch.
 *
 * Based on milliseconds since last power on.
 *
 * @note The function is declared as weak to be overwritten in case of other
 * implementations in user file (using RTC values for example).
 *
 * @param tv Argument is a struct timeval.
 * @param tz Argument is a struct timezone (unused).
 * @return 0, always.
 */
int __attribute__((weak)) _gettimeofday(struct timeval* tv, void* tz)
{
    (void)tz;
    tv->tv_sec  = getCurrentMillis() / 1000;
    tv->tv_usec = getCurrentMicros() - (tv->tv_sec * 1000000);  // get remaining microseconds
    return 0;
}

#ifdef __cplusplus
}
#endif
