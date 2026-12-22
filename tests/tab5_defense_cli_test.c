#include "../main/tab5_defense_cli.h"

#include <assert.h>
#include <stdio.h>
#include <string.h>

static tab5_defense_cli_request_t parse(int count, char *words[])
{
    tab5_defense_cli_request_t request;
    assert(tab5_defense_cli_parse(count, words, &request));
    return request;
}

int main(void)
{
    char *help[] = {"defense"};
    assert(parse(1, help).action == TAB5_DEFENSE_CLI_HELP);
    char *use[] = {"defense", "use", "mbus"};
    tab5_defense_cli_request_t request = parse(3, use);
    assert(request.action == TAB5_DEFENSE_CLI_USE && !strcmp(request.tab, "mbus"));
    char *scan[] = {"defense", "scan"};
    assert(parse(2, scan).action == TAB5_DEFENSE_CLI_SCAN);
    char *networks[] = {"defense", "networks"};
    assert(parse(2, networks).action == TAB5_DEFENSE_CLI_NETWORKS);
    char *status[] = {"defense", "status"};
    assert(parse(2, status).action == TAB5_DEFENSE_CLI_STATUS);
    char *stop[] = {"defense", "stop"};
    assert(parse(2, stop).action == TAB5_DEFENSE_CLI_STOP);
    char *all[] = {"defense", "start", "all"};
    request = parse(3, all);
    assert(request.action == TAB5_DEFENSE_CLI_START_ALL && !request.active);
    char *only[] = {"defense", "start", "--only", "11"};
    request = parse(4, only);
    assert(request.action == TAB5_DEFENSE_CLI_START_ONLY && request.index == 11 &&
           !request.active);
    char *active[] = {"defense", "start", "--only", "6", "--active"};
    request = parse(5, active);
    assert(request.action == TAB5_DEFENSE_CLI_START_ONLY && request.index == 6 &&
           request.active);

    char *active_all[] = {"defense", "start", "all", "--active"};
    assert(!tab5_defense_cli_parse(4, active_all, &request));
    char *unknown[] = {"defense", "raw", "download"};
    assert(!tab5_defense_cli_parse(3, unknown, &request));
    char *zero[] = {"defense", "start", "--only", "0"};
    assert(!tab5_defense_cli_parse(4, zero, &request));
    char *overflow[] = {"defense", "start", "--only", "2147483648"};
    assert(!tab5_defense_cli_parse(4, overflow, &request));
    char *junk[] = {"defense", "start", "--only", "6x"};
    assert(!tab5_defense_cli_parse(4, junk, &request));
    char *too_high[] = {"defense", "start", "--only", "256"};
    assert(!tab5_defense_cli_parse(4, too_high, &request));
    puts("tab5_defense_cli_test: OK");
    return 0;
}
