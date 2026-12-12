idf_build_get_property(lw_legacy_firmware LW_LEGACY_FIRMWARE)
if(NOT lw_legacy_firmware)
    idf_component_register(
        SRCS "src/lw_assets.c" "src/lw_pack.c" "src/lw_sprite.c"
             "src/lw_v52_resident_motion.c"
             "src/lw_v52_resident_interaction.c" "src/lw_v52_resident_link.c"
             "src/lw_v52_lighting.c" "src/lw_v52_scene_audio.c" "src/lw_v52_wardrobe.c"
             "src/lw_v51_room.c" "src/lw_v51_courtyard.c" "src/lw_v52_weather_art.c" "src/lw_v52_effects.c" "src/lw_v51_glass.c" "src/lw_v51_gift.c" "src/lw_v51_controls.c"
             "src/lw_v51_motion.c" "src/lw_v51_perf.c" "src/lw_v51_ime.c" "src/lw_v51_pinyin_dict.c"
             "src/lw_v5.c" "src/lw_v5_photo.c" "src/lw_v5_reminders.c"
             "src/lw_v5_reminders_ui.c" "src/lw_ui_clock.c"
             "fonts/lw_font_device_18.c" "fonts/lw_font_device_22.c"
             "fonts/lw_font_18.c" "fonts/lw_font_22.c" "fonts/lw_font_28.c"
             "fonts/lw_font_44.c" "fonts/lw_font_88.c"
        INCLUDE_DIRS "include" "src"
        REQUIRES lvgl__lvgl lw_core lw_system lw_storage lw_engine lw_content lw_environment lw_weather lw_backend log
        PRIV_REQUIRES espressif__esp_lvgl_adapter lwip
        EMBED_FILES "art/lw_v51_pair.rgb565a8"
                    "../../../assets/visual-v4-2/runtime/daily-room-day.lwr"
    )
    return()
endif()

idf_component_register(
    SRCS
        "src/lw_assets.c"
        "src/lw_char_pack.c"
        "src/lw_pack.c"
        "src/lw_sprite.c"
        "src/lw_scene.c"
        "src/lw_world.c"
        "src/lw_duo_view.c"
        "src/lw_os.c"
        "src/lw_os_design.c"
        "src/lw_visual_assets.c"
        "src/lw_ui_asset_view.c"
        "src/lw_ui_clock.c"
        "src/lw_polish.c"
        "src/lw_ambience.c"
        "src/lw_almanac_view.c"
        "src/lw_almanac_art.c"
        "src/lw_clock_settings.c"
        "src/lw_skin.c"
        "src/lw_motion.c"
        "src/lw_rpg_view.c"
        "src/lw_ui.c"
        "src/lw_theme.c"
        "src/lw_widgets.c"
        "src/lw_icons.c"
        "src/lw_apps.c"
        "src/lw_app_state.c"
        "src/lw_shell.c"
        "src/lw_pet_view.c"
        "src/lw_app_home.c"
        "src/lw_app_pet.c"
        "src/lw_app_album.c"
        "src/lw_app_music.c"
        "src/lw_app_memories.c"
        "src/lw_app_settings.c"
        "src/lw_arcade.c"
        "fonts/lw_font_18.c"
        "fonts/lw_font_22.c"
        "fonts/lw_font_28.c"
        "fonts/lw_font_44.c"
        "fonts/lw_font_88.c"
    INCLUDE_DIRS "include"
    REQUIRES lvgl__lvgl lw_core arcade_core lw_duo lw_system lw_rpg lw_storage lw_engine lw_content log
    PRIV_REQUIRES esp32_p4_wifi6_touch_lcd_7b
    EMBED_FILES "panels/skinpanels.bin"
)
