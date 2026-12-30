/* the VMU's screen (vmu.h), in place of Shinobi's calls that write to one */
#include "vmu.h"

#include <ninja.h>
#include <sg_lcd.h>
#include <shinobi.h>
#include <string.h>

int port_vmu_shown;
static uint8_t picture[VMU_BYTES];
static uint32_t pictures;

const uint8_t *vmu_picture(uint32_t *count)
{
    if (count) {
        *count = pictures;
    }
    return picture;
}

/* the game asks at every eighth update, so a screen comes and goes with
 * port_vmu_shown. the first pad's first socket alone has one */
Sint32 pdVmsLcdIsReady(Uint32 port)
{
    return port_vmu_shown && port == PDD_PORT_A1;
}

Sint32 pdLcdGetDirection(Uint32 port)
{
    (void)port;
    return PDD_LCD_DIRECTION_NORMAL;
}

Sint32 pdVmsLcdWrite1(Uint32 port, void *data)
{
    if (port != PDD_PORT_A1) {
        return PDD_LCDERR_NO_LCD;
    }
    memcpy(picture, data, sizeof picture);
    pictures++;
    return PDD_LCDERR_OK;
}
