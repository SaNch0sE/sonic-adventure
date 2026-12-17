/* play math's sines, whose words engine/numeric/sine.c prints from the library */
#include <stdint.h>
#define sine_words vita_words
#include "sine.h"
extern const uint32_t vita_sines[0x8000] __attribute__((alias("vita_words")));
