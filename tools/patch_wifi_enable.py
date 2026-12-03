"""Make `lw_services_wifi_enable` wake the C6 link and realign the model.

The Wi-Fi model is created during boot as UNSUPPORTED because the link is
deliberately down then (starting it early raced the TF mount for internal DMA
memory). Only `lw_services_scan` re-checked the capability afterwards, so the
first "turn Wi-Fi on" tap - the one the room's Wi-Fi page issues - was refused
and nothing retried. Pull the same realignment into enable.
"""

import io

p = r'D:\LittleWorld-V5-Anniversary\firmware\components\lw_net\src\lw_services.c'
s = io.open(p, encoding='utf-8').read()

old = """bool lw_services_wifi_enable(lw_services_t *services, bool enabled, uint32_t now_ms)
{
    LW_SERVICES_LOCK();
    bool ok = lw_wifi_enable(&services->wifi, enabled, now_ms);"""

new = """bool lw_services_wifi_enable(lw_services_t *services, bool enabled, uint32_t now_ms)
{
    if (enabled) {
        /* Turning the radio on is the user's first Wi-Fi interaction, and the
         * model was created during boot as UNSUPPORTED because the link is
         * deliberately down then. Without this the very first "Wi-Fi on" tap is
         * refused and nothing retries - only a scan used to recover it. */
        const bool avail = lw_net_esp_wifi_built() && lw_net_esp_wifi_available();
        if (!avail) {
            (void)lw_net_esp_wifi_start_async(4000);
            (void)lw_net_esp_wifi_wait(6000);
        }
        const bool now = lw_net_esp_wifi_built() && lw_net_esp_wifi_available();
        LW_SERVICES_LOCK();
        if (services->caps.wifi_backend != now) {
            services->caps.wifi_backend = now;
            lw_wifi_init(&services->wifi, now);
        }
        LW_SERVICES_UNLOCK();
    }
    LW_SERVICES_LOCK();
    bool ok = lw_wifi_enable(&services->wifi, enabled, now_ms);"""

if old not in s:
    raise SystemExit('anchor not found')
s = s.replace(old, new, 1)
io.open(p, 'w', encoding='utf-8', newline='\n').write(s)
print('wifi_enable now wakes the link and realigns the model')
