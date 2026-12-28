/* the Saves tab's rules and state (saves.h). row 0 makes a backup, and the
 * list's follow it */
#include <stdio.h>
#include <string.h>

#include "native.h"
#include "saves.h"

#define NOTE SA_UI("A backup holds your last save, not your place in a level.", "Copie de la sauvegarde, sans la position en jeu.")
#define YES_NO SA_UI("Cross: yes   Circle: no", "X : oui   O : non")

enum saves_state { LISTED, ASK_USE, ASK_DELETE, NAMING, SWITCHED };

/* what is known of a backup's file, which takes a read of it all */
enum { UNREAD, DAMAGED, WHOLE };
struct known {
    int state;
    int saves; /* 1 where slot is the game's */
    struct saves_slot slot[SAVES_SLOTS];
};

int (*sa1_name_ask)(const char *title, const char *now);
int (*sa1_name_poll)(char *name, size_t size);
void (*sa1_restart)(void);

static enum saves_state state;
static struct native_backup list[NATIVE_BACKUPS];
static struct known known[NATIVE_BACKUPS];
static int count, cursor, top;
/* what the last act came to, until the cursor moves */
static char told[160];
static char detail[160], question[512];

static void listed(void)
{
    count = native_backups(list, NATIVE_BACKUPS);
    memset(known, 0, sizeof known);
    if (cursor > count) {
        cursor = count;
    }
}

void saves_open(void)
{
    state = LISTED;
    cursor = top = 0;
    told[0] = 0;
    listed();
}

/* read one backup not read yet, the cursor's first */
static void read_one(void)
{
    static uint8_t file[SAVES_FILE];
    int at = cursor - 1, got;

    if (at < 0 || known[at].state != UNREAD) {
        for (at = 0; at < count && known[at].state != UNREAD; at++) {
        }
    }
    if (at >= count) {
        return;
    }
    got = native_backup_file(&list[at], saves_file_name, file, sizeof file);
    known[at].state = got < 0 ? DAMAGED : WHOLE;
    known[at].saves = got == SAVES_FILE && saves_read(file, known[at].slot);
}

static void tell(const char *words, const char *name)
{
    snprintf(told, sizeof told, words, name);
    fprintf(stderr, "saves: %s\n", told);
}

static void date_of(const struct native_backup *backup, char *date, size_t date_size, char *time, size_t time_size)
{
    static const char *const months[] = {SA_UI("Jan", "jan"), SA_UI("Feb", "fév"), SA_UI("Mar", "mar"), SA_UI("Apr", "avr"), SA_UI("May", "mai"), SA_UI("Jun", "juin"),
                                         SA_UI("Jul", "juil"), SA_UI("Aug", "août"), SA_UI("Sep", "sep"), SA_UI("Oct", "oct"), SA_UI("Nov", "nov"), SA_UI("Dec", "déc")};
    const struct tm *when = &backup->when;

    snprintf(date, date_size, "%d %s %d", when->tm_mday, months[(unsigned)when->tm_mon % 12], when->tm_year + 1900);
    snprintf(time, time_size, "%02d:%02d", when->tm_hour, when->tm_min);
}

static void ask(enum saves_state what)
{
    const struct native_backup *backup = &list[cursor - 1];
    char date[16], time[8];

    date_of(backup, date, sizeof date, time, sizeof time);
    snprintf(question, sizeof question,
             what == ASK_USE ? SA_UI("Switch to this save?\n%.60s\n%s  %s\n\nYour current save will be kept in the list.\n", "Charger cette copie ?\n%.60s\n%s  %s\n\nLa partie actuelle restera dans la liste.\n")
                               SA_UI("Anything since your last save will be lost.\nThe game will restart.", "Tout progrès non enregistré sera perdu.\nLe jeu redémarrera.")
                             : SA_UI("Delete this backup?\n%.60s\n%s  %s\n\nIt can't be brought back.", "Effacer la copie ?\n%.60s\n%s  %s\n\nAction irréversible."),
             backup->name, date, time);
    state = what;
}

static void press_row(uint32_t press)
{
    const struct native_backup *backup;
    time_t now = time(NULL);
    struct tm local;

    if (!cursor) {
        if (press & SAVES_USE) {
            native_clock(&now, &local);
            tell(native_backup_make(NULL, &local) ? SA_UI("Your last save is backed up.%s", "Sauvegarde copiée.%s")
                                                  : SA_UI("The backup couldn't be made. Is the memory card full?%s", "Échec de la copie. Carte mémoire pleine ?%s"), "");
            listed();
        }
        return;
    }
    backup = &list[cursor - 1];
    if (press & SAVES_USE) {
        if (known[cursor - 1].state == DAMAGED) {
            tell(SA_UI("This backup is damaged, and can't be used.%s", "Copie endommagée et inutilisable.%s"), "");
        } else {
            ask(ASK_USE);
        }
    } else if ((press & (SAVES_DELETE | SAVES_NAME)) && backup->automatic) {
        tell(SA_UI("The game keeps this one itself. It can only be used.%s", "Copie automatique en lecture seule.%s"), "");
    } else if (press & SAVES_DELETE) {
        ask(ASK_DELETE);
    } else if ((press & SAVES_NAME) && sa1_name_ask && sa1_name_poll) {
        if (sa1_name_ask(SA_UI("Name of the backup", "Nom de la copie"), backup->name)) {
            state = NAMING;
        } else {
            tell(SA_UI("The keyboard didn't open.%s", "Clavier indisponible.%s"), "");
        }
    }
}

static enum saves_act answer(uint32_t press)
{
    struct native_backup *backup = &list[cursor - 1];
    time_t now = time(NULL);
    struct tm local;

    if (press & SAVES_BACK) {
        state = LISTED;
    } else if ((press & SAVES_USE) && state == ASK_DELETE) {
        state = LISTED;
        tell(native_backup_delete(backup) ? SA_UI("Deleted: %.60s", "Effacé : %.60s") : SA_UI("Couldn't delete %.60s", "Échec : %.60s"), backup->name);
        listed();
    } else if (press & SAVES_USE) {
        native_clock(&now, &local);
        if (native_backup_use(backup, &local)) {
            snprintf(question, sizeof question, SA_UI("The game restarts now...", "Redémarrage du jeu..."));
            state = SWITCHED;
        } else {
            state = LISTED;
            tell(SA_UI("Nothing was switched. Is the memory card full?%s", "Échec. Carte mémoire pleine ?%s"), "");
            listed();
        }
    }
    return SAVES_BUSY;
}

static void name_typed(void)
{
    char name[NATIVE_BACKUP_FILE];
    int typed = sa1_name_poll(name, sizeof name);

    if (!typed) {
        return;
    }
    state = LISTED;
    if (typed > 0) {
        if (!native_backup_rename(&list[cursor - 1], name)) {
            tell(SA_UI("The name stays: %.60s", "Nom conservé : %.60s"), list[cursor - 1].name);
        }
        listed();
    }
}

enum saves_act saves_step(uint32_t press)
{
    switch (state) {
    case ASK_USE:
    case ASK_DELETE:
        return answer(press);
    case NAMING:
        name_typed();
        return SAVES_BUSY;
    case SWITCHED: /* its words have been drawn */
        return SAVES_RESTART;
    case LISTED:
        break;
    }
    if (press & (SAVES_UP | SAVES_DOWN)) {
        cursor = (cursor + (press & SAVES_UP ? count : 1)) % (count + 1);
        told[0] = 0;
    }
    read_one();
    if (press & (SAVES_USE | SAVES_NAME | SAVES_DELETE)) {
        press_row(press);
    }
    return state == LISTED ? SAVES_IDLE : SAVES_BUSY;
}

/* the cursor's backup, its three saves in a line */
static void describe(void)
{
    const struct known *k = &known[cursor - 1];
    int length = 0;

    if (k->state == UNREAD) {
        detail[0] = 0;
    } else if (k->state == DAMAGED) {
        snprintf(detail, sizeof detail, SA_UI("This backup is damaged.", "Copie endommagée."));
    } else if (!k->saves) {
        snprintf(detail, sizeof detail, SA_UI("No saves of the game are in it.", "Aucune sauvegarde."));
    } else {
        for (int i = 0; i < SAVES_SLOTS; i++) {
            const struct saves_slot *slot = &k->slot[i];

            length += slot->used ? snprintf(detail + length, sizeof detail - (size_t)length, SA_UI("%s%d: %d emblems, %d:%02d", "%s%d: %d embl., %d:%02d"),
                                            i ? "     " : "", i + 1, slot->emblems, slot->minutes / 60, slot->minutes % 60)
                                 : snprintf(detail + length, sizeof detail - (size_t)length, SA_UI("%s%d: empty", "%s%d: vide"),
                                            i ? "     " : "", i + 1);
        }
    }
}

const struct saves_view *saves_view(void)
{
    static struct saves_view view;
    const int rows = count + 1;

    if (cursor < top) {
        top = cursor;
    }
    if (cursor >= top + SAVES_ROWS) {
        top = cursor - SAVES_ROWS + 1;
    }
    if (top > rows - SAVES_ROWS) {
        top = rows > SAVES_ROWS ? rows - SAVES_ROWS : 0;
    }
    memset(&view, 0, sizeof view);
    view.rows = rows - top < SAVES_ROWS ? rows - top : SAVES_ROWS;
    view.cursor = cursor - top;
    view.above = top > 0;
    view.below = top + view.rows < rows;
    for (int i = 0; i < view.rows; i++) {
        struct saves_row *row = &view.row[i];
        const int at = top + i - 1;

        if (at < 0) {
            row->name = SA_UI("Back up now", "Copier");
            continue;
        }
        row->name = list[at].name;
        row->damaged = known[at].state == DAMAGED;
        date_of(&list[at], row->date, sizeof row->date, row->time, sizeof row->time);
    }
    if (told[0]) {
        view.detail = told;
    } else if (cursor) {
        describe();
        view.detail = detail;
    } else {
        view.detail = NOTE;
    }
    view.hint = !cursor                        ? SA_UI("L/R: tab   Up/Down: choose   Cross: back up   Circle/Select: close", "L/R : onglet   H/B : choix   X : copier   O/Select : fermer")
                : list[cursor - 1].automatic   ? SA_UI("L/R: tab   Up/Down: choose   Cross: use   Circle/Select: close", "L/R : onglet   H/B : choix   X : charger   O/Select : fermer")
                : sa1_name_ask ? SA_UI("Up/Down: choose   Cross: use   Triangle: rename   Square: delete   Circle: close", "H/B : choix   X : charger   Triangle : renommer   Carré : effacer   O : fermer")
                               : SA_UI("Up/Down: choose   Cross: use   Square: delete   Circle: close", "H/B : choix   X : charger   Carré : effacer   O : fermer");
    if (state == ASK_USE || state == ASK_DELETE || state == SWITCHED) {
        view.ask = question;
        view.ask_hint = state == SWITCHED ? "" : YES_NO;
    }
    return &view;
}
