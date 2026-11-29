#ifndef GAMES_H
#define GAMES_H

typedef struct {
    const char *id;            /* CLI id */
    const char *name;          /* display name */
    const char *game_id;       /* value sent in <game_id> */
    const char *soft_version;  /* value sent in <soft_version> */
    const char *api_url;       /* Eacnet entrypoint */
    const char *flavour;       /* "eacnet" or "p2d" */
    const char *protocol;      /* protocol_version form value */
    const char *salt;          /* signature salt (shared by konasteapp games) */
    const char *default_dir;   /* suggested output subdirectory */
    int infinas;               /* INFINITAS needs service discovery */
} GameProfile;

const GameProfile *game_find(const char *id);
void game_list(void);
extern const GameProfile games[];
extern const int games_count;

#endif
