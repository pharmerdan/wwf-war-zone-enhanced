#include "mod_plugins.h"

#include <string.h>

static int match_display(void) {
    /* Matches use the 640-pixel mode. Front-end scenes use 512 pixels and
     * video streams use 320, so retain their original presentation. */
    return psx_mod_display_width() == 640;
}

static void activate_widescreen(void) {
    char aspect[8];
    if (!psx_mod_current_option_value("aspect", aspect, sizeof aspect)) return;

    unsigned width;
    if (strcmp(aspect, "16:9") == 0) width = 16;
    else if (strcmp(aspect, "21:9") == 0) width = 21;
    else if (strcmp(aspect, "32:9") == 0) width = 32;
    else return;

    if (psx_mod_set_fixed_display_aspect(width, 9)) {
        psx_mod_set_world_scene_predicate(match_display);
    }
}

PSX_MOD_CONSTRUCTOR(register_widescreen) {
    psx_mod_register_activation_plugin("wwfwarzone.widescreen", activate_widescreen);
}
