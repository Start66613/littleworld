/* Little World - lv_conf.h for the desktop simulator build. */
#ifndef LV_CONF_H
#define LV_CONF_H

#define LV_COLOR_DEPTH 16
#define LV_USE_SNAPSHOT 1
#define LV_USE_OS LV_OS_NONE

#define LV_USE_STDLIB_MALLOC LV_STDLIB_CLIB
#define LV_USE_STDLIB_STRING LV_STDLIB_CLIB
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_CLIB

#define LV_DEF_REFR_PERIOD 15

#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_28 1
#define LV_FONT_DEFAULT &lv_font_montserrat_14

#define LV_USE_LOG 0
#define LV_USE_SYSMON 1
#define LV_USE_PERF_MONITOR 0
#define LV_USE_MEM_MONITOR 0

#define LV_USE_FS_MEMFS 1
#define LV_FS_MEMFS_LETTER 'M'

/* Chinese input: the pinyin IME is compiled in and fed by our own dictionary
 * (lw_v51_pinyin_dict.c), so the built-in demo table stays out. */
#define LV_USE_IME_PINYIN 1
#define LV_IME_PINYIN_USE_DEFAULT_DICT 0
#define LV_IME_PINYIN_CAND_TEXT_NUM 6

/* The writing sheet needs both widgets; LVGL leaves them off unless asked. */
#define LV_USE_TINY_TTF 1

#define LV_TINY_TTF_FILE_SUPPORT 1

#define LV_USE_KEYBOARD 1
#define LV_USE_TEXTAREA 1
#define LV_USE_BUTTON 1

#define LV_USE_FLEX 1
#define LV_USE_GRID 1

#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1

#define LV_USE_DRAW_SW 1
#define LV_DRAW_SW_DRAW_UNIT_CNT 1

#endif /* LV_CONF_H */
