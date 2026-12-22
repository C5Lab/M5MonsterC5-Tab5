#ifndef TAB5_DEFENSE_CLI_H
#define TAB5_DEFENSE_CLI_H

#include <stdbool.h>

typedef enum {
    TAB5_DEFENSE_CLI_HELP,
    TAB5_DEFENSE_CLI_USE,
    TAB5_DEFENSE_CLI_OPEN,
    TAB5_DEFENSE_CLI_SCAN,
    TAB5_DEFENSE_CLI_NETWORKS,
    TAB5_DEFENSE_CLI_STATUS,
    TAB5_DEFENSE_CLI_START_ALL,
    TAB5_DEFENSE_CLI_START_ONLY,
    TAB5_DEFENSE_CLI_STOP,
} tab5_defense_cli_action_t;

typedef struct {
    tab5_defense_cli_action_t action;
    int index;
    bool active;
    char tab[8];
} tab5_defense_cli_request_t;

/* argv includes the literal "defense" command at position zero. */
bool tab5_defense_cli_parse(int argc, char *const argv[],
                            tab5_defense_cli_request_t *out);

#endif
