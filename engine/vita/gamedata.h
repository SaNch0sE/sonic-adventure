#ifndef VITA_GAMEDATA_H
#define VITA_GAMEDATA_H
/* load tools/recipe.py bake's file at path into the program; progress, where not NULL, hears how many KB of the
 * file are in of how many. 1 where all of it is in, 0 where none or part is, which the log says */
int gamedata_load(const char *path, void (*progress)(unsigned done, unsigned total));
#endif
