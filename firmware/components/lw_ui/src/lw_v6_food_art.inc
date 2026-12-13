/* Small, in-house V6 kitchen sprites. SPDX-License-Identifier: MIT
 *
 * All images use a 1:1 RGB565 plane followed by an A8 plane, as the
 * plate renderer does. A meal can never be at the counter, heating and
 * served simultaneously: the preparation plate and steam reuse slot 0.
 * Allocate the pair once per mount in PSRAM. If the allocation fails,
 * the existing vector kitchen is still drawn, including its timer.
 */
#include "lw_pixel_utils.h"
#include "src/misc/cache/instance/lv_image_cache.h"

enum { TABLE_ART_CAPACITY = 40 * 22, TABLE_ART_SLOT_BYTES = TABLE_ART_CAPACITY * 3 };
typedef struct {
    lv_obj_t *image;
    lv_image_dsc_t source;
} meal_image_t;

static struct {
    uint8_t *pixels;
    meal_image_t slot[2];
} table_art;

static const uint32_t meal_palette[] = {
    0x704333, 0x7e4e39, 0xb57b56, 0xd9ae80, 0xf6dcb0, 0xfff3d5, /* A..F: shadow, glaze */
    0x536b5b, 0x819557, 0xb9be5a, 0xb94e37,                     /* G..J: leaves, rose */
    0xa94226, 0xd56b31, 0xe98c40, 0xffdf9a,                     /* K..N: tomato broth */
    0xbc792e, 0xe9a638, 0xf5c555, 0xffec9b,                     /* O..R: millet */
    0xea6430, 0xff9841, 0x8a5545, 0xddae72, 0xffda92            /* S..W: vegetables */
};

static const char meal_bowl[] =
    "........................................"
    "...........CFFFFFFFFFFFFFFC............."
    ".......CFFFFFFFFFFFFFFFFFFFFFFC........."
    "....CFFFFFFCDDDDDDDDDDDDDDCFFFFFFC......"
    "...CFFFCDDDDDDDDDDDDDDDDDDDDDDCFFFC....."
    "..CFFCDDDDDDDDDDDDDDDDDDDDDDDDDDCFFC...."
    ".CFFCEEFFFFEEEEEEEEEEEEEEEEEEEEEECFFC..."
    ".BFFCEEFFFFEEEEEEEEEEEEEEEEEEEEEECFFB..."
    "..FFFDEEFFFFEEEEEEEEEEEEEEEEEEEEDFFF...."
    "..BBFFEEDEEEEEEEEEEEEEEEEEEEEDEEFFBB...."
    "...BDBFFFEEEDEEEEEEEEEEEEDEEEFFFBDB....."
    "...BDEFFBFFFFFFFFFFFFFFFFFFFFBCCCCB....."
    "....BDEGHHFFBEGJJGEEEEEEHHGEECCCCB......"
    ".....BDEGHHFIGEFJEGIEEHHGEEDCCCCB......."
    "......BDEGGHHFJJJJFHGGGEEEDCCCCB........"
    ".......BDEFFGFFJJEEGEEEEEDCCCCB........."
    ".........BDEFFGGGGEEEEEDCCCCBAAAAAA....."
    ".......AAAABDGGGGGGGGGGGGCBAAAAAAAAAAA.."
    "........AAAABCEFFFFEEEECCBAAAAAAAAAAAAA."
    "..........AAABCDCCCCCCCCBAAAAAAAAAAAA..."
    ".............AAAAAAAAAAAAAAAAAAAAA......"
    ".................AAAAAAAAAAAAA..........";

static const char meal_servings[2][3][30 * 8 + 1] = {
    {
        ".............................."
        ".............................."
        ".............................."
        ".............................."
        "...........NORQQSSR..........."
        ".........ORRNQJNJORPO........."
        ".........ORRNQQQQQONO........."
        "............OPOPNO............",
        ".............................."
        ".............................."
        ".........ONRRPPOPNRPO........."
        "......OORRQQQNNQQJSSONPO......"
        ".....ORRRQQNFSQQQKJQQQQPO....."
        ".....ORRNQQQQHSNQRRQQQNPO....."
        ".......ORORQQQQQQNRNQPO......."
        "..........OPPPOPNPRO..........",
        "........ORRRPPPPPPPPPO........"
        "....ORNRPJSSPNNPPPRQNPPOPO...."
        "..ONRRPPPPJSPPPFPNRSJSPPNPPO.."
        ".ORRRQQOQQQQQQQQQQRQOSQQQQQPN."
        ".ORRNQQQQQFNOQQHQQRQNQQQQOQPO."
        "..ORORQQNQQQQQIGHGRQQQNQQQPO.."
        "....ONRRQOQNNQQQQQRNQQOQPO...."
        "........ONRRPPOPNPRPPO........"
    },
    {
        ".............................."
        ".............................."
        ".............................."
        ".............................."
        "...........KLNSMMLK..........."
        ".........KNNGHISSFMLK........."
        ".........KNNHHMMMMNLK........."
        "............KLLLLK............",
        ".............................."
        ".............................."
        ".........KNNNLLLLLLLK........."
        "......KNNMMMMGHMMWWSSMLK......"
        ".....KNNNMFMMHHMMMSMMMMLK....."
        ".....KNNNMSSMMIMMMIGHMMLK....."
        ".......KNNNNMMMMMHGMMLK......."
        "..........KLLLLLLLLK..........",
        "........KNNNLLLLLLLLLK........"
        "....KNNHILLWWLLLLSSLFLHLLK...."
        "..KNNNGGHLLLWLLLMSSLLIGHLLLK.."
        ".KNNNMMMIMMMMMMMMITMMGHMMMMLK."
        ".KNNNMMKKMMIHGMMMMMMMMMMMMMLK."
        "..KNNNMSMMMGGMMFMMMWWNMMMMLK.."
        "....KNNNMMMMIMMMMMKLMMMMLK...."
        "........KNNNLLLLLLLLLK........"
    }
};

static const char meal_ingredients[2][32 * 16 + 1] = {
    "................................"
    "................................"
    "...............N................"
    "...........NRPPPRQ.............."
    "........NQPORQPPPQPN............"
    "......PPQOQPRQNNOPQRP..........."
    ".....OQPOQPNNOQOPRQQOP.........."
    "....OPNQROQOPQPRLOQPQOP........."
    "...OPPQQNPOPRQSSQPNPPQRO........"
    "....PQOPPLPQQSSOQPNRRPODDBAA...."
    ".BDEEEORQNPOPQPRQLPQPOEEEEDDBAA."
    "BDEGGGGGGLOPQRQQPOOGGGGGGGGDDBAA"
    "BDEGGGGGGGGGGGGGGGGGGGGGGGGDDBAA"
    "..BDEGGGGGGGGGGGGGGGGGGGGDDBAA.."
    ".....BDEEEEEEEEEEEEEEEDDBAA....."
    "........BDEEEEEEEEEDDBAA........",
    "................................"
    ".............H..I..............."
    "......II..HH.IG.HH.............."
    "......IIH..HGHGHHH...I.........."
    "....S..HHGGIGGHIII..H..........."
    "...STSS.HHGHHGHH...HGI.........."
    "....STSSS..IGGG..W.WHGG........."
    "....KSSSSSMG..WWFWWWWIGI........"
    ".....KSSMMMS.WFWNKKWKK.........."
    "....BDEESSSEEEWWKEESSSEDDBAA...."
    ".BDEEEEEESSEEGHGEEMSSEEEEEDDBAA."
    "BDEGNHGGGGGGGGIGGGHGGGGGGGGDDBAA"
    "BDEGGGGGGGGGGGGGGGGGGGGGGGGDDBAA"
    "..BDEGGGGGGGGGGGGGGGGGGGGDDBAA.."
    ".....BDEEEEEEEEEEEEEEEDDBAA....."
    "........BDEEEEEEEEEDDBAA........"
};

_Static_assert(sizeof(meal_bowl) == TABLE_ART_CAPACITY + 1u, "bowl art dimensions");
_Static_assert(32u * 16u <= TABLE_ART_CAPACITY, "preparation art buffer");

static bool meal_art_mount(lv_obj_t *parent)
{
    table_art.pixels = lw_pixel_alloc(2u * TABLE_ART_SLOT_BYTES);
    if (!table_art.pixels) return false;
    for (unsigned i = 0; i < 2; ++i) {
        lv_obj_t *image = lv_image_create(parent);
        if (!image) {
            while (i) lv_obj_delete(table_art.slot[--i].image);
            free(table_art.pixels);
            memset(&table_art, 0, sizeof(table_art));
            return false;
        }
        lv_obj_remove_flag(image, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
        lv_image_set_antialias(image, false);
        lv_obj_add_flag(image, LV_OBJ_FLAG_HIDDEN);
        table_art.slot[i].image = image;
    }
    return true;
}

static void meal_art_unmount(void)
{
    if (!table_art.pixels) return;
    for (unsigned i = 0; i < 2; ++i) {
        meal_image_t *slot = &table_art.slot[i];
        if (slot->source.data) {
            lv_image_set_src(slot->image, NULL);
            lv_image_cache_drop(&slot->source);
        }
    }
    free(table_art.pixels);
    memset(&table_art, 0, sizeof(table_art));
}

/* Invalidate only the small object, not the room-sized parent. */
static uint8_t *meal_begin(unsigned index, unsigned w, unsigned h)
{
    meal_image_t *slot = &table_art.slot[index];
    uint8_t *data = table_art.pixels + index * TABLE_ART_SLOT_BYTES;
    if (slot->source.data) lv_image_cache_drop(&slot->source);
    memset(data, 0, w * h * 3u);
    slot->source = lw_pixel_rgb565_image(data, w, h, true);
    return data;
}

static void meal_show(unsigned index, int x, int y)
{
    meal_image_t *slot = &table_art.slot[index];
    lv_image_set_src(slot->image, &slot->source);
    lv_obj_set_pos(slot->image, x, y);
    lv_obj_remove_flag(slot->image, LV_OBJ_FLAG_HIDDEN);
    lv_obj_invalidate(slot->image);
}

static void meal_pixel(uint8_t *data, unsigned count, unsigned p, uint16_t color, uint8_t alpha)
{
    data[p * 2u] = (uint8_t)color;
    data[p * 2u + 1u] = (uint8_t)(color >> 8);
    data[count * 2u + p] = alpha;
}

static uint16_t meal_color(uint32_t rgb, unsigned gain)
{
    unsigned r = (rgb >> 16) * gain / 255u;
    unsigned g = ((rgb >> 8) & 255u) * gain / 255u;
    unsigned b = (rgb & 255u) * gain / 255u;
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}

static unsigned meal_gain(const lw_v6_room_lighting_t *light)
{
    return light->lamp_on ? 191u + light->daylight * 64u / 255u
                          : 109u + light->daylight * 126u / 255u;
}

static uint8_t *meal_paint(bool served, bool soup, unsigned index, unsigned remaining,
                           const lw_v6_room_lighting_t *light)
{
    unsigned w = served ? 40u : 32u;
    unsigned h = served ? 22u : 16u;
    unsigned gain = meal_gain(light);
    /* The pendant is left of centre: leave a two-step falloff at night. */
    if (served && index == 1 && light->lamp_on) gain -= (255u - light->daylight) / 15u;
    uint16_t colors[sizeof(meal_palette) / sizeof(meal_palette[0])];
    for (unsigned i = 0; i < sizeof(colors) / sizeof(colors[0]); ++i)
        colors[i] = meal_color(meal_palette[i], gain);
    const char *base = served ? meal_bowl : meal_ingredients[soup ? 1 : 0];
    const char *food = served && remaining > 0 && remaining <= 3
            ? meal_servings[soup ? 1 : 0][remaining - 1u] : NULL;
    uint8_t *data = meal_begin(index, w, h);
    for (unsigned y = 0; y < h; ++y) {
        for (unsigned x = 0; x < w; ++x) {
            const unsigned p = y * w + x;
            char c = base[p];
            if (food && x >= 4 && x < 34 && y >= 3 && y < 11) {
                char topping = food[(y - 3) * 30u + (x - 4)];
                if (topping != '.') c = topping;
            }
            if (c >= 'A' && c <= 'W')
                meal_pixel(data, w * h, p, colors[c - 'A'], c == 'A' ? 98u : 255u);
        }
    }
    return data;
}

static void meal_draw(bool served, bool soup, unsigned index, unsigned remaining,
                      const lw_v6_room_lighting_t *light)
{
    (void)meal_paint(served, soup, index, remaining, light);
    if (served) meal_show(index, index == 0 ? 624 : 735, 450);
    else meal_show(0, 512, 301);
}

static void meal_steam(unsigned phase, const lw_v6_room_lighting_t *light)
{
    /* The spout ends at 205,293. A rising core fades into two cooler
     * transparent curls. Sixteen distinct frames, 120 ms per timer tick.
     * All three paths fit in the same slot as one bowl. */
    static const int8_t wave[16] = {0, 1, 2, 3, 4, 4, 3, 2, 0,-1,-2,-3,-4,-4,-3,-1};
    enum { W = 24, H = 36 };
    uint8_t *data = meal_begin(0, W, H);
    _Static_assert(W * H <= TABLE_ART_CAPACITY, "steam art buffer");
    const uint16_t color = meal_color(0xfffcf2, light->lamp_on ? 255u : 206u + light->daylight * 49u / 255u);
    const uint16_t cool = meal_color(0x919bb2, 255u);
    for (int strand = 0; strand < 3; ++strand) {
        for (int j = 0; j < H; ++j) {
            unsigned t = (phase + (unsigned)strand * 5u - (unsigned)j / 2u) & 15u;
            int x = 12 - j / 9 + (strand - 1) * (1 + j / 12)
                    + wave[t] * (j + 8) / 44;
            int pulse = 7 + wave[(t + 3) & 15u];
            int opa = ((strand == 1 ? 166 : 108) * (H - j) * pulse) / (H * 11);
            for (int k = -1; k <= 1; ++k) {
                int xx = x + k;
                if (xx < 0 || xx >= W) continue;
                unsigned p = (unsigned)((H - j - 1) * W + xx);
                unsigned a = (unsigned)(k ? opa / 3 : opa);
                /* A cool reflected edge against the pale daylight wall;
                 * at night the white core is enough to read the steam. */
                bool edge = k == -1 && light->daylight > 96u;
                if (edge) a = a * light->daylight / 210u;
                if (a > data[2u * W * H + p])
                    meal_pixel(data, W * H, p, edge ? cool : color, (uint8_t)a);
            }
        }
    }
    meal_show(0, 193, 257);
}
