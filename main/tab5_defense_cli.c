#include "tab5_defense_cli.h"

#include <limits.h>
#include <string.h>

static bool positive_index(const char *text, int *out)
{
    if (!text || !*text || !out) return false;
    int value = 0;
    for (const char *p = text; *p; ++p) {
        if (*p < '0' || *p > '9' || value > (INT_MAX - (*p - '0')) / 10)
            return false;
        value = value * 10 + (*p - '0');
    }
    if (value < 1 || value > 255) return false;
    *out = value;
    return true;
}

bool tab5_defense_cli_parse(int argc, char *const argv[],
                            tab5_defense_cli_request_t *out)
{
    if (!out || !argv || argc < 1 || !argv[0] || strcmp(argv[0], "defense"))
        return false;
    memset(out, 0, sizeof(*out));
    if (argc == 1 || (argc == 2 && !strcmp(argv[1], "help"))) {
        out->action = TAB5_DEFENSE_CLI_HELP;
        return true;
    }
    if (argc == 3 && !strcmp(argv[1], "use") &&
        (!strcmp(argv[2], "grove") || !strcmp(argv[2], "usb") ||
         !strcmp(argv[2], "mbus"))) {
        out->action = TAB5_DEFENSE_CLI_USE;
        memcpy(out->tab, argv[2], strlen(argv[2]) + 1);
        return true;
    }
    if (argc == 2) {
        static const struct { const char *word; tab5_defense_cli_action_t action; } simple[] = {
            {"open", TAB5_DEFENSE_CLI_OPEN}, {"scan", TAB5_DEFENSE_CLI_SCAN},
            {"networks", TAB5_DEFENSE_CLI_NETWORKS}, {"status", TAB5_DEFENSE_CLI_STATUS},
            {"stop", TAB5_DEFENSE_CLI_STOP},
        };
        for (size_t i = 0; i < sizeof(simple) / sizeof(simple[0]); ++i) {
            if (!strcmp(argv[1], simple[i].word)) {
                out->action = simple[i].action;
                return true;
            }
        }
    }
    if (argc == 3 && !strcmp(argv[1], "start") && !strcmp(argv[2], "all")) {
        out->action = TAB5_DEFENSE_CLI_START_ALL;
        return true;
    }
    if ((argc == 4 || argc == 5) && !strcmp(argv[1], "start") &&
        !strcmp(argv[2], "--only") && positive_index(argv[3], &out->index) &&
        (argc == 4 || !strcmp(argv[4], "--active"))) {
        out->action = TAB5_DEFENSE_CLI_START_ONLY;
        out->active = argc == 5;
        return true;
    }
    return false;
}
