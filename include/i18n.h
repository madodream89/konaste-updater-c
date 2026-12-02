#ifndef I18N_H
#define I18N_H

typedef enum {
    LANG_ES = 0,
    LANG_EN = 1,
    LANG_JA = 2
} Lang;

/* Reads KONASTE_LANG; defaults to Spanish. */
void i18n_init(void);
int i18n_parse_lang(const char *name);
void i18n_set_lang(Lang lang);
Lang i18n_lang(void);
const char *i18n_lang_name(void);

/* Returns the format string for `key` in the active language. */
const char *tr(const char *key);

#endif
