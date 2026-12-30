/* the pad as the game's camera reads it. on a Dreamcast the d-pad looks round
 * and zooms the Chao garden, and L and R turn. the Vita's d-pad walks too,
 * and the camera ends a look round as the stick moves, so there one of the
 * right stick and the d-pad moves the camera alone (controls.h). only the
 * camera's step sees this pad: the menus keep the d-pad */
#include <ninja.h>
#include <shinobi.h>

#include "camera/camera.h"
#include "controls.h"
#include "system/pad.h"
#include "system/port.h"

#define TURN (PDD_DGT_TL | PDD_DGT_TR)

static PDS_PERIPHERAL kept[2];
static Uint32 last;

static Uint32 word(int sides, int looking, Uint32 on)
{
    Uint32 held = on & ~PAD_DIRECTIONS;

    held |= sides & CAMERA_UP ? PDD_DGT_KU : 0;
    held |= sides & CAMERA_DOWN ? PDD_DGT_KD : 0;
    /* a look round turns by the d-pad's sides, anything else by L and R */
    if (looking) {
        held |= sides & CAMERA_LEFT ? PDD_DGT_KL : 0;
        held |= sides & CAMERA_RIGHT ? PDD_DGT_KR : 0;
    } else {
        held |= sides & CAMERA_TURN_LEFT ? PDD_DGT_TL : 0;
        held |= sides & CAMERA_TURN_RIGHT ? PDD_DGT_TR : 0;
    }
    return held;
}

static void give(PDS_PERIPHERAL *pad, Uint32 held)
{
    const Uint32 ours = PAD_DIRECTIONS | TURN;

    pad->press = (pad->press & ~ours) | (held & ~last & ours);
    pad->on = held;
    pad->off = ~held;
    pad->l = held & PDD_DGT_TL ? 255 : 0;
    pad->r = held & PDD_DGT_TR ? 255 : 0;
}

void port_camera_pad(int on)
{
    static int given;
    Uint32 held;

    if (!on) {
        if (given) {
            *per_info[0] = kept[0];
            pad_records[0] = kept[1];
            given = 0;
        }
        return;
    }
    /* where the pads don't move the player, as in an event, the camera has
     * none either */
    if (port_camera_sides < 0 || !pad_is_enabled() ||
        !pad_player_is_enabled(0)) {
        last = ~0U; /* what is held as the pads come back is no press */
        return;
    }
    kept[0] = *per_info[0];
    kept[1] = pad_records[0];
    given = 1;
    held = word(port_camera_sides, camera_get_mode() == CAMERA_MODE_SURVEY,
                per_info[0]->on);
    give(per_info[0], held);
    give(&pad_records[0], held);
    last = held;
}
