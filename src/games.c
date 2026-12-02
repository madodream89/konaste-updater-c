#include "games.h"
#include "i18n.h"

#include <stdio.h>
#include <string.h>

/* Verified against the live API in November 2026: all konasteapp games
 * accept the same signature salt and protocol version. */
#define KON_API "https://p.eagate.573.jp/game/konasteapp/APIEX/servletex/needless_auth/GetResourceInfo"
#define KON_SALT "d4BK3JFREkH5WuyTVEJQ2jbS9h2-df4D"
#define KON_PROTO "2020090800"
#define IIDX_SVC "https://p.eagate.573.jp/game/eac2dx/infinitas/APIEX/servletex2/preProcess/GetServices"
#define IIDX_PROTO "P2D:2015091800"
#define IIDX_SALT "fAwHp6G2FLPHN_ZGBhREJG5flt3hNu"

const GameProfile games[] = {
    {"sdvx", "SOUND VOLTEX EXCEED GEAR コナステ", "sdvx", "",
     KON_API, "eacnet", KON_PROTO, KON_SALT, "SOUND VOLTEX EXCEED GEAR", 0},
    {"bombergirl", "ボンバーガール", "bomber-girl", "QBG:J:B:A:2021122100",
     KON_API, "eacnet", KON_PROTO, KON_SALT, "BomberGirl", 0},
    {"ddr", "DanceDanceRevolution GRAND PRIX", "ddr", "",
     KON_API, "eacnet", KON_PROTO, KON_SALT, "DanceDanceRevolution", 0},
    {"iidx", "beatmania IIDX INFINITAS", "iidx", "",
     IIDX_SVC, "p2d", IIDX_PROTO, IIDX_SALT, "beatmania IIDX INFINITAS", 1},
    {"popn", "pop'n music Lively", "popn-music", "",
     KON_API, "eacnet", KON_PROTO, KON_SALT, "pop'n music Lively", 0},
    {"gitadora", "GITADORA コナステ", "gitadora", "",
     KON_API, "eacnet", KON_PROTO, KON_SALT, "GITADORA", 0},
    {"nostalgia", "ノスタルジア", "nostalgia", "",
     KON_API, "eacnet", KON_PROTO, KON_SALT, "NOSTALGIA", 0},
};

const int games_count = (int)(sizeof(games) / sizeof(games[0]));

const GameProfile *game_find(const char *id) {
    if (!id) return NULL;
    for (int i = 0; i < games_count; i++)
        if (strcmp(games[i].id, id) == 0) return &games[i];
    return NULL;
}

void game_list(void) {
    printf("%s", tr("games_available"));
    for (int i = 0; i < games_count; i++)
        printf("  %-12s %s\n", games[i].id, games[i].name);
}
