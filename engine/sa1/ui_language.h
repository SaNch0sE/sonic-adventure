/* Keep the other hosts' UI and stored names unchanged. SA_TEST_FR lets
 * host tests exercise the same French strings as the Vita. */
#ifndef SA_UI_LANGUAGE_H
#define SA_UI_LANGUAGE_H
#if defined(__vita__) || defined(SA_TEST_FR)
#define SA_UI(english, french) french
#else
#define SA_UI(english, french) english
#endif
#endif
