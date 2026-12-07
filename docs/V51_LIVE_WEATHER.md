# V5.1 live weather (experimental backend)

Built against `82477a1`. The Wi-Fi firmware starts a separate low-priority PSRAM-stack worker; the offline profile returns DISABLED. Safe mode does not start it. No LVGL call or blocking HTTP in the connectivity/UI worker.

## Data sources and privacy

- HTTPS `https://ipapi.co/json/` estimates city/coordinates from the device's public IP. It is not GPS and may return the ISP's city or VPN exit. Automatic lookup sends the public IP implicitly to ipapi.co. This prototype enables it automatically in the Wi-Fi build; add a visible opt-in/disable and manual city selection before general distribution.
- Open-Meteo forecast API receives the resulting coordinates; current conditions are model estimates, not an on-board sensor. Non-commercial API terms and attribution apply: https://open-meteo.com/en/terms and https://open-meteo.com/en/docs. IP API trial availability/limits: https://ipapi.co/free/. Domestic network access is not yet verified.
- Reference architecture: https://components.espressif.com/components/solderedelectronics/inkplate/examples/inkplate6/projects/openmeteo_weather_station and ESP-IDF v5.5 HTTP client documentation. Original implementation, no copied third-party code.

## Contract

`lw_weather_get(&snapshot)` copies a thread-safe snapshot. Check valid, stale, status, and online. No fabricated values before the first success. Location refresh on connection/network change or every six hours; forecast every 15 minutes; failure backoff 1–15 minutes. Last successful snapshot remains in RAM, marked stale after one hour; no persistence across reboot. Location and forecast are committed together on success. When SSID or local IP changes, the previous weather is invalidated until the new location and forecast are obtained. Reconnecting to the same network can retain the last snapshot while refresh runs. UTC observation time is provided. Weather code maps to clear/cloud/fog/rain/snow/storm. UI not wired yet: link lw_weather into lw_ui or use a service callback; do not draw from worker. Unknown/stale weather should use neutral ambience.

HTTPS requires real OS time from SNTP, not the existing manual/demo UI clock. Certificate verification is never bypassed. Payload capped at 4096 bytes; HTTP status and completeness checked; bounded per-I/O timeout; no redirects.

## Verification

New host model test:
```sh
cc -std=c11 -Wall -Wextra -Werror -Ifirmware/components/lw_weather/include -Ifirmware/components/lw_net/include firmware/components/lw_weather/lw_weather_model.c tests/host/test_lw_weather.c -lm -o /tmp/lw_weather_test
/tmp/lw_weather_test
```
This commit does not claim to have run the host test or IDF build. Run offline and Wi-Fi build scripts with fresh sdkconfig; check 6 MiB app partition and TLS internal heap before flashing. On board test SNTP success, HTTPS availability in China, disconnect/reconnect, changed city, 429 and malformed responses, then sustained render performance. Add a UI consent switch, manual override and provider fallback before release. No flash performed.
