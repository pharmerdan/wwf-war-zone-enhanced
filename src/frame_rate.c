#include "mod_plugins.h"

#include <string.h>

static void activate_frame_rate(void) {
    char mode[16];
    if (!psx_mod_current_option_value("mode", mode, sizeof mode)) return;

    psx_mod_set_frame_interpolation_source(PSX_MOD_FRAME_SOURCE_FLIP);
    if (strcmp(mode, "unlocked") == 0) {
        psx_mod_set_frame_interpolation_blend(PSX_MOD_FRAME_INTERPOLATION_HOLD);
        psx_mod_set_unlocked_presentation();
    } else {
        psx_mod_set_frame_interpolation_blend(PSX_MOD_FRAME_INTERPOLATION_MOTION_ADAPTIVE);
        psx_mod_set_frame_interpolation(strcmp(mode, "120") == 0 ? 120 : 60);
    }
}

PSX_MOD_CONSTRUCTOR(register_frame_rate) {
    psx_mod_register_activation_plugin("wwfwarzone.frame-rate", activate_frame_rate);
}
