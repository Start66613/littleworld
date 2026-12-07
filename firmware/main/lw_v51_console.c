/* Little World V5.1 - the hand-testing door.
 *
 * The V5 image is a product build: no REPL, no screenshot command, nothing that
 * a person could reach by accident. That is right for the board and wrong for
 * the desk, where the yard has four paintings (clear/rain, day/night) that are
 * otherwise only reachable by opening the yard, tapping a button and waiting
 * forty seconds for a 460 KB screenshot to crawl over 115200 baud.
 *
 * With CONFIG_LW_V51_DEBUG_CONSOLE the image grows one command:
 *
 *     w                 print what the yard is showing
 *     w clear           clear weather, keep the light
 *     w rain            rain, keep the light
 *     w day / w night   change the light, keep the weather
 *
 * It calls the same two functions the on-screen strip calls on the host, so what
 * is tested here is the path the suite exercises.
 *
 * SPDX-License-Identifier: MIT
 */
#include "sdkconfig.h"

#if CONFIG_LW_BOOT_MODE_V5 && CONFIG_LW_V51_DEBUG_CONSOLE

#include <stdio.h>
#include <string.h>

#include "esp_console.h"
#include "esp_log.h"

#include "lw_v51_courtyard.h"
#include "lw_v51_console.h"

static const char *TAG = "lw_console";

static int weather_command(int argc, char **argv)
{
    if (argc < 2) {
        printf("weather: rain=%d ready=%d\n", lw_v51_courtyard_is_rain(), lw_v51_courtyard_ready());
        return 0;
    }
    const char *what = argv[1];
    if (strcmp(what, "clear") == 0) {
        lw_v51_courtyard_debug_weather(false);
    } else if (strcmp(what, "rain") == 0) {
        lw_v51_courtyard_debug_weather(true);
    } else if (strcmp(what, "day") == 0) {
        lw_v51_courtyard_debug_night(false);
    } else if (strcmp(what, "night") == 0) {
        lw_v51_courtyard_debug_night(true);
    } else {
        printf("weather: unknown \"%s\" (clear|rain|day|night)\n", what);
        return 1;
    }
    printf("weather: rain=%d night=%d ready=%d\n", lw_v51_courtyard_is_rain(),
           lw_v51_courtyard_is_night(), lw_v51_courtyard_ready());
    return 0;
}

bool lw_v51_console_start(void)
{
    esp_console_repl_t *repl = NULL;
    esp_console_repl_config_t repl_config = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    repl_config.prompt = "lw>";
    repl_config.max_cmdline_length = 128;

    esp_console_dev_uart_config_t uart_config = ESP_CONSOLE_DEV_UART_CONFIG_DEFAULT();
    if (esp_console_new_repl_uart(&uart_config, &repl_config, &repl) != ESP_OK) {
        ESP_LOGW(TAG, "console REPL unavailable");
        return false;
    }

    esp_console_register_help_command();
    const esp_console_cmd_t weather = {
        .command = "w",
        .help = "Yard weather: w [clear|rain|day|night]",
        .hint = NULL,
        .func = weather_command,
    };
    esp_console_cmd_register(&weather);
    if (esp_console_start_repl(repl) != ESP_OK) {
        ESP_LOGW(TAG, "console REPL did not start");
        return false;
    }
    ESP_LOGI(TAG, "hand testing: \"w rain\", \"w night\"");
    return true;
}

#endif /* CONFIG_LW_BOOT_MODE_V5 && CONFIG_LW_V51_DEBUG_CONSOLE */
