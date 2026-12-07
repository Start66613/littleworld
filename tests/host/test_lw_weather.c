/* SPDX-License-Identifier: MIT */
#include "lw_weather.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
int main(void)
{
    assert(lw_weather_classify(0)==LW_WEATHER_CLEAR);
    assert(lw_weather_classify(3)==LW_WEATHER_CLOUDY);
    assert(lw_weather_classify(48)==LW_WEATHER_FOG);
    assert(lw_weather_classify(66)==LW_WEATHER_RAIN);
    assert(lw_weather_classify(85)==LW_WEATHER_SNOW);
    assert(lw_weather_classify(99)==LW_WEATHER_STORM);
    assert(lw_weather_classify(100)==LW_WEATHER_UNKNOWN);
    assert(lw_weather_coordinates_valid(27.83,112.94));
    assert(!lw_weather_coordinates_valid(NAN,0));
    assert(!lw_weather_coordinates_valid(91,0));
    assert(!lw_weather_is_stale(3599999,0));
    assert(lw_weather_is_stale(3600000,0));
    assert(lw_weather_is_stale(1,2));
    puts("weather model: 13 checks passed");
    return 0;
}
