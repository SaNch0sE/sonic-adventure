# Translating the port

The game's own text comes from the disc, in the languages the disc has. The port adds its own: the Select menu, the messages, the loading screen and the guide on the LiveArea page. Those are in [`translations/`](../../translations), one JSON file for each language, and anybody can correct one or add another. You don't need the disc or the Vita tools.

## Correct a language

Open its file, change the text, and send a pull request. GitHub's own editor is enough.

## Add a language

1. Start the file, here for Italian. It has every text in English, ready to translate:

   ```
   python3 engine/tools/translations.py new it
   ```

   With no Python, copy [`fr.json`](../../translations/fr.json) and give it your language's `vita` numbers (below).
2. Put your language's name in `language` and yours in `by`.
3. In `menus`, write each translation in `to`, beside its English. An empty one stays English, so you can do a part of it.
4. In `guide`, replace the English. Leave the whole `guide` out, and the Vita opens the English one.
5. Run the tool. It checks the file, makes the menus' table and draws the guide's pages. This part needs Pillow and the Open Sans font. If you can't run it, send the `.json` alone and say so.

   ```
   python3 engine/tools/translations.py
   ```

## What to look out for

- **Keep `%s`, `%d` and the like**, in the same order. The tool refuses a file where they differ, since the game could stop there.
- **A list is a text of several lines.** Its lines may break elsewhere than the English ones.
- **Keep it short.** The menu has the room its English text takes, and makes a longer one smaller. The tool stops where a line of the guide leaves the page.
- **Use one name for one thing:** the guide has to call a menu what the menu calls itself.
- **The loading screen** has only the capital letters A to Z, with no accents.
- **Letters:** the accented letters of French, German and Spanish are known to show on the Vita. Others have to be looked at on a Vita first.
- **The guide's font** is Open Sans, for Latin, Greek and Cyrillic letters. Another one goes in `font`, as in [`ja.json`](../../translations/ja.json).

## Which language a player gets

The port follows the language set on the Vita, so a file needs the Vita's number for its language:

| Language | `vita` | Language | `vita` | Language | `vita` |
|---|---|---|---|---|---|
| Japanese | 0 | Portuguese (Portugal) | 7 | Danish | 14 |
| English (US, UK) | 1, 18 | Russian | 8 | Norwegian | 15 |
| French | 2 | Korean | 9 | Polish | 16 |
| Spanish | 3 | Chinese, traditional | 10 | Portuguese (Brazil) | 17 |
| German | 4 | Chinese, simplified | 11 | Turkish | 19 |
| Italian | 5 | Finnish | 12 | | |
| Dutch | 6 | Swedish | 13 | | |

A language the Vita doesn't have, as Ukrainian, can't be picked this way yet.

`game` is the number of the game's own text to start a new save with: 0 Japanese, 1 English, 2 German, 3 French, 4 Spanish, 5 Italian. Without it the game starts in English. The player can change it in the game's Options.

## Who made them

Each file tells in `by`. The French is by Pathz0rum. The German, the Spanish and the Japanese guide are made by AI, and no native speaker has checked them yet, so corrections are very welcome.
