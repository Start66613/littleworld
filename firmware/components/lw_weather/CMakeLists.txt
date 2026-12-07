idf_component_register(SRCS "lw_weather.c" "lw_weather_model.c"
    INCLUDE_DIRS "include" REQUIRES lw_net
    PRIV_REQUIRES esp_http_client mbedtls json esp_timer)
