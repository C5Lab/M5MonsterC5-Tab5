#include "tab5_ui_cli_parse.h"
#include <assert.h>
#include <string.h>

static void check(int argc, char *argv[], tab5_ui_cli_action_t expected)
{
    tab5_ui_cli_request_t out;
    assert(tab5_ui_cli_parse(argc, argv, &out));
    assert(out.action == expected);
}

int main(void)
{
    char *tabs[] = {"tab5", "tabs"};
    char *use[] = {"tab5", "use", "mbus"};
    char *open[] = {"tab5", "open", "13"};
    char *controls[] = {"tab5", "controls", "10"};
    char *click[] = {"tab5", "click", "21:4"};
    char *set[] = {"tab5", "set", "21:4", "a value with spaces"};
    char *append[] = {"tab5", "append", "21:4", "one more"};
    char *newline[] = {"tab5", "newline", "21:4"};
    char *describe[] = {"tab5", "describe", "21:4"};
    char *commit[] = {"tab5", "commit", "21:4"};
    char *secret[] = {"tab5", "secret", "21:4"};
    char *run[] = {"tab5", "run", "21:4"};
    char *catalog[] = {"tab5", "catalog"};
    char *open_path[] = {"tab5", "open", "settings"};
    char *path_get[] = {"tab5", "get", "settings.brightness"};
    char *path_set[] = {"tab5", "set", "settings.brightness", "80"};
    char *path_run[] = {"tab5", "run", "settings.brightness.open"};
    char *bad_path[] = {"tab5", "get", "settings/Brightness"};
    char long_value[TAB5_UI_CLI_VALUE_MAX + 1];
    memset(long_value, 'x', sizeof(long_value) - 1);
    long_value[sizeof(long_value) - 1] = 0;
    char *too_long[] = {"tab5", "set", "21:4", long_value};
    char *bad_handle[] = {"tab5", "click", "21:0"};
    char *bad_tile[] = {"tab5", "open", "31"};
    char *bad_tab[] = {"tab5", "use", "other"};
    tab5_ui_cli_request_t out;
    check(2, tabs, TAB5_UI_CLI_TABS);
    check(3, use, TAB5_UI_CLI_USE);
    check(3, open, TAB5_UI_CLI_OPEN);
    check(3, controls, TAB5_UI_CLI_CONTROLS);
    check(3, click, TAB5_UI_CLI_CLICK);
    check(4, set, TAB5_UI_CLI_SET);
    check(4, append, TAB5_UI_CLI_APPEND);
    check(3, newline, TAB5_UI_CLI_NEWLINE);
    check(3, describe, TAB5_UI_CLI_DESCRIBE);
    check(3, commit, TAB5_UI_CLI_COMMIT);
    check(3, secret, TAB5_UI_CLI_SECRET);
    check(3, run, TAB5_UI_CLI_CLICK);
    check(2, catalog, TAB5_UI_CLI_CATALOG);
    check(3, open_path, TAB5_UI_CLI_OPEN);
    check(3, path_get, TAB5_UI_CLI_PATH_GET);
    check(4, path_set, TAB5_UI_CLI_PATH_SET);
    check(3, path_run, TAB5_UI_CLI_PATH_RUN);
    assert(!strcmp(tab5_ui_cli_tile_path(33), "settings"));
    assert(tab5_ui_cli_tile_path(31) == NULL);
    assert(tab5_ui_cli_route_count() == 25U);
    for (size_t i = 0; i < tab5_ui_cli_route_count(); ++i) {
        const tab5_ui_cli_route_t *route = tab5_ui_cli_route_at(i);
        assert(route && route->path && route->action);
        assert(tab5_ui_cli_route(route->path) == route);
    }
    assert(tab5_ui_cli_route_at(25) == NULL);
    assert(tab5_ui_cli_parse(3, open_path, &out) && out.tile_id == 33);
    assert(tab5_ui_cli_parse(4, set, &out));
    assert(out.generation == 21 && out.id == 4);
    assert(!strcmp(out.value, "a value with spaces"));
    assert(!tab5_ui_cli_parse(3, bad_handle, &out));
    assert(!tab5_ui_cli_parse(3, bad_tile, &out));
    assert(!tab5_ui_cli_parse(3, bad_tab, &out));
    assert(!tab5_ui_cli_parse(3, bad_path, &out));
    assert(!tab5_ui_cli_parse(4, too_long, &out));
    return 0;
}
