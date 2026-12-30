/* the card's image and file, for backups.c. card.c has the calls the game makes */
#ifndef NATIVE_CARD_H
#define NATIVE_CARD_H

#include <stdint.h>

#define CARD_BYTES (256 * 512)

/* the card as the game last stored it, or null where the run has none */
const uint8_t *native_card_image(void);
/* the file at path into image: 1 where it holds a card whose every save adds up to its checksum */
int native_card_read_whole(const char *path, uint8_t *image);
/* the start of image's file name into to: how many bytes. image is a whole card */
uint32_t native_card_extract(uint8_t *image, const char *name, uint8_t *to, uint32_t size);
/* image to a new file at path, waited for and read back: 1 where it is there whole. else no file is left */
int native_card_write(const char *path, const uint8_t *image);
/* image as the card's file, with the one before it kept: 1 once it is there. for a run without the game, whose memory
 * would hold the other card's progress */
int native_card_keep(const uint8_t *image);
/* image as the card's file and as the kept one, so that a repair brings it back and not the card before it. the game's
 * memory holds the other card's progress, so the card then takes no more changes in this run */
int native_card_replace(const uint8_t *image);

#endif
