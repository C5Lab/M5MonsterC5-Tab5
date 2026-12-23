#include "tab5_ui_cli_view.h"
#include "src/widgets/spinbox/lv_spinbox_private.h"

#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

#define CLI_CONTROL_LIMIT 512U
#define CLI_PAGE_SIZE 30U
#define CLI_TREE_DEPTH 32U

typedef enum {
    K_BUTTON, K_CHECKBOX, K_SWITCH, K_DROPDOWN, K_ROLLER,
    K_SLIDER, K_ARC, K_SPINBOX, K_TEXTAREA,
} control_kind_t;

typedef struct {
    lv_obj_t *object;
    lv_obj_t *parent;
    uint32_t child_index;
    uint32_t fingerprint;
    control_kind_t kind;
} control_entry_t;

/* Allocate only when a CLI snapshot is requested. Keeping this table in BSS
 * consumed internal RAM before ESP-IDF reserved its DMA pool on Tab5. */
static control_entry_t *entries;
static uint16_t entry_count;
static uint32_t generation;
static int snapshot_tab = -1;
static bool truncated;

static void emit(tab5_ui_cli_write_fn write, void *context, const char *fmt, ...)
{
    char line[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(line, sizeof(line), fmt, args);
    va_end(args);
    write(context, line);
}

static const char *kind_name(control_kind_t kind)
{
    static const char *const names[] = {
        "button", "checkbox", "switch", "dropdown", "roller",
        "slider", "arc", "spinbox", "text",
    };
    return kind < sizeof(names) / sizeof(names[0]) ? names[kind] : "unknown";
}

static bool shown(lv_obj_t *object, bool enabled)
{
    if (!object) return false;
    for (lv_obj_t *parent = object; parent; parent = lv_obj_get_parent(parent)) {
        if (lv_obj_has_flag(parent, LV_OBJ_FLAG_HIDDEN)) return false;
        if (enabled && lv_obj_has_state(parent, LV_STATE_DISABLED)) return false;
    }
    lv_obj_t *root = lv_obj_get_screen(object);
    return root == lv_screen_active() || root == lv_layer_top() ||
           root == lv_layer_sys();
}

static bool reachable(lv_obj_t *object)
{
    if (!shown(object, true)) return false;
    lv_area_t area;
    lv_obj_get_coords(object, &area);
    if (area.x2 <= area.x1 || area.y2 <= area.y1) return false;
    lv_point_t point = {(area.x1 + area.x2) / 2, (area.y1 + area.y2) / 2};
    lv_obj_t *hit = lv_indev_search_obj(lv_layer_sys(), &point);
    if (!hit) hit = lv_indev_search_obj(lv_layer_top(), &point);
    if (!hit) hit = lv_indev_search_obj(lv_screen_active(), &point);
    for (; hit; hit = lv_obj_get_parent(hit))
        if (hit == object) return true;
    return false;
}

static bool kind_of(lv_obj_t *object, control_kind_t *kind)
{
    if (lv_obj_check_type(object, &lv_checkbox_class)) *kind = K_CHECKBOX;
    else if (lv_obj_check_type(object, &lv_switch_class)) *kind = K_SWITCH;
    else if (lv_obj_check_type(object, &lv_dropdown_class)) *kind = K_DROPDOWN;
    else if (lv_obj_check_type(object, &lv_roller_class)) *kind = K_ROLLER;
    else if (lv_obj_check_type(object, &lv_slider_class)) *kind = K_SLIDER;
    else if (lv_obj_check_type(object, &lv_arc_class)) *kind = K_ARC;
    else if (lv_obj_check_type(object, &lv_spinbox_class)) *kind = K_SPINBOX;
    else if (lv_obj_check_type(object, &lv_textarea_class)) *kind = K_TEXTAREA;
    else if ((lv_obj_check_type(object, &lv_button_class) ||
              lv_obj_get_event_count(object) != 0U) &&
             lv_obj_has_flag(object, LV_OBJ_FLAG_CLICKABLE)) *kind = K_BUTTON;
    else return false;
    return true;
}

static void readable(const char *source, char *out, size_t size)
{
    if (!out || size == 0U) return;
    size_t i = 0;
    if (source) for (; *source && i + 1U < size; ++source) {
        unsigned char c = (unsigned char)*source;
        if (c == '\n' || c == '\r' || c == '\t') c = ' ';
        if (c < 32U || c == 127U) continue;
        out[i++] = (char)c;
    }
    out[i] = 0;
}

static void label_search(lv_obj_t *root, char *out, size_t size, unsigned depth)
{
    if (!root || depth > 3U) return;
    if (lv_obj_check_type(root, &lv_label_class)) {
        char candidate[96];
        readable(lv_label_get_text(root), candidate, sizeof(candidate));
        if (strlen(candidate) > strlen(out)) {
            strncpy(out, candidate, size - 1U);
            out[size - 1U] = 0;
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i)
        label_search(lv_obj_get_child(root, i), out, size, depth + 1U);
}

static void control_label(lv_obj_t *object, control_kind_t kind,
                          char out[96])
{
    out[0] = 0;
    if (kind == K_CHECKBOX) readable(lv_checkbox_get_text(object), out, 96U);
    else if (kind == K_TEXTAREA)
        readable(lv_textarea_get_placeholder_text(object), out, 96U);
    else label_search(object, out, 96U, 0U);
    if (!out[0]) strcpy(out, "(unnamed)");
}

static uint32_t fingerprint(lv_obj_t *object, control_kind_t kind)
{
    char label[96];
    control_label(object, kind, label);
    uint32_t hash = 2166136261U ^ (uint32_t)kind;
    for (const unsigned char *p = (const unsigned char *)label; *p; ++p)
        hash = (hash ^ *p) * 16777619U;
    /* Include every displayed descendant label, not just the longest one.
     * Dynamic rows may share an SSID but differ in their visible BSSID. */
    lv_obj_t *stack[CLI_TREE_DEPTH];
    uint8_t depth[CLI_TREE_DEPTH];
    unsigned top = 0;
    stack[top] = object;
    depth[top++] = 0U;
    while (top) {
        lv_obj_t *node = stack[--top];
        unsigned level = depth[top];
        const char *part = lv_obj_check_type(node, &lv_label_class) ?
            lv_label_get_text(node) : lv_obj_check_type(node, &lv_checkbox_class) ?
            lv_checkbox_get_text(node) : NULL;
        if (part) for (const unsigned char *p = (const unsigned char *)part; *p; ++p)
            hash = (hash ^ *p) * 16777619U;
        if (level >= 3U) continue;
        uint32_t children = lv_obj_get_child_count(node);
        for (uint32_t i = 0; i < children && top < CLI_TREE_DEPTH; ++i) {
            stack[top] = lv_obj_get_child(node, i);
            depth[top++] = (uint8_t)(level + 1U);
        }
    }
    return hash;
}

static void collect(lv_obj_t *root, unsigned depth)
{
    if (!root || depth >= CLI_TREE_DEPTH || !shown(root, false)) return;
    control_kind_t kind;
    if (kind_of(root, &kind)) {
        if (entry_count < CLI_CONTROL_LIMIT) {
            entries[entry_count++] = (control_entry_t){
                root, lv_obj_get_parent(root), lv_obj_get_index(root),
                fingerprint(root, kind), kind};
        } else truncated = true;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i)
        collect(lv_obj_get_child(root, i), depth + 1U);
}

static bool contains(lv_obj_t *root, lv_obj_t *target, unsigned depth)
{
    if (!root || depth >= CLI_TREE_DEPTH || !shown(root, false)) return false;
    if (root == target) return true;
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i)
        if (contains(lv_obj_get_child(root, i), target, depth + 1U)) return true;
    return false;
}

static void update_layout(void)
{
    lv_obj_update_layout(lv_screen_active());
    lv_obj_update_layout(lv_layer_top());
    lv_obj_update_layout(lv_layer_sys());
}

static lv_obj_t *find_named(lv_obj_t *root, const char *action,
                            lv_event_cb_t callback, unsigned depth)
{
    if (!root || depth >= CLI_TREE_DEPTH || !shown(root, false)) return NULL;
    for (uint32_t i = 0; i < lv_obj_get_event_count(root); ++i) {
        lv_event_dsc_t *event = lv_obj_get_event_dsc(root, i);
        if (lv_event_dsc_get_cb(event) != callback) continue;
        const char *key = lv_event_dsc_get_user_data(event);
        if (key && !strcmp(key, action)) return root;
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i) {
        lv_obj_t *match = find_named(lv_obj_get_child(root, i), action,
                                     callback, depth + 1U);
        if (match) return match;
    }
    return NULL;
}

bool tab5_ui_cli_click_named(lv_obj_t *root, const char *action,
                            lv_event_cb_t callback)
{
    if (!root || !action || !callback) return false;
    update_layout();
    lv_obj_t *tile = find_named(root, action, callback, 0U);
    if (!tile || !shown(tile, true)) return false;
    /* Nested tile grids are not themselves scrollable; the page ancestor is. */
    lv_obj_scroll_to_view_recursive(tile, LV_ANIM_OFF);
    update_layout();
    if (!reachable(tile)) return false;
    lv_obj_send_event(tile, LV_EVENT_CLICKED, NULL);
    tab5_ui_cli_invalidate();
    return true;
}

static unsigned find_callback(lv_obj_t *root, lv_event_cb_t callback,
                              lv_obj_t **match, unsigned depth)
{
    if (!root || depth >= CLI_TREE_DEPTH || !shown(root, false)) return 0U;
    unsigned count = 0U;
    for (uint32_t i = 0; i < lv_obj_get_event_count(root); ++i) {
        lv_event_dsc_t *event = lv_obj_get_event_dsc(root, i);
        if (lv_event_dsc_get_cb(event) == callback) {
            *match = root;
            ++count;
        }
    }
    for (uint32_t i = 0; i < lv_obj_get_child_count(root); ++i)
        count += find_callback(lv_obj_get_child(root, i), callback, match,
                               depth + 1U);
    return count;
}

bool tab5_ui_cli_set_dropdown(lv_obj_t *root, lv_event_cb_t callback,
                              uint32_t index)
{
    if (!root || !callback) return false;
    update_layout();
    lv_obj_t *dropdown = NULL;
    if (find_callback(root, callback, &dropdown, 0U) != 1U ||
        !lv_obj_check_type(dropdown, &lv_dropdown_class) ||
        !shown(dropdown, true) || !reachable(dropdown) ||
        index >= lv_dropdown_get_option_count(dropdown)) return false;
    lv_dropdown_set_selected(dropdown, index);
    lv_obj_send_event(dropdown, LV_EVENT_VALUE_CHANGED, NULL);
    tab5_ui_cli_invalidate();
    return true;
}

bool tab5_ui_cli_set_switch(lv_obj_t *root, lv_event_cb_t callback,
                            bool checked)
{
    if (!root || !callback) return false;
    update_layout();
    lv_obj_t *sw = NULL;
    if (find_callback(root, callback, &sw, 0U) != 1U ||
        !lv_obj_check_type(sw, &lv_switch_class) ||
        !shown(sw, true) || !reachable(sw)) return false;
    if (checked) lv_obj_add_state(sw, LV_STATE_CHECKED);
    else lv_obj_remove_state(sw, LV_STATE_CHECKED);
    lv_obj_send_event(sw, LV_EVENT_VALUE_CHANGED, NULL);
    tab5_ui_cli_invalidate();
    return true;
}

void tab5_ui_cli_invalidate(void)
{
    entry_count = 0U;
    snapshot_tab = -1;
    if (++generation == 0U) generation = 1U;
}

void tab5_ui_cli_list(uint16_t offset, int tab, tab5_ui_cli_write_fn write,
                      void *context)
{
    if (!write) return;
    if (!entries) {
#ifdef ESP_PLATFORM
        entries = heap_caps_malloc(sizeof(*entries) * CLI_CONTROL_LIMIT,
                                   MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
        entries = malloc(sizeof(*entries) * CLI_CONTROL_LIMIT);
#endif
        if (!entries) {
            emit(write, context, "[TAB5/CLI] ERROR control snapshot allocation failed");
            return;
        }
    }
    update_layout();
    tab5_ui_cli_invalidate();
    snapshot_tab = tab;
    truncated = false;
    collect(lv_screen_active(), 0U);
    collect(lv_layer_top(), 0U);
    collect(lv_layer_sys(), 0U);
    emit(write, context, "[TAB5/CLI] CONTROLS GEN=%" PRIu32 " TAB=%d COUNT=%u TRUNCATED=%u",
         generation, tab, (unsigned)entry_count, (unsigned)truncated);
    if (offset >= entry_count) return;
    uint16_t end = entry_count - offset > CLI_PAGE_SIZE
        ? (uint16_t)(offset + CLI_PAGE_SIZE) : entry_count;
    for (uint16_t i = offset; i < end; ++i) {
        control_entry_t *entry = &entries[i];
        char label[96];
        control_label(entry->object, entry->kind, label);
        emit(write, context, "[TAB5/CLI] %" PRIu32 ":%u TYPE=%s ENABLED=%u LABEL=%s",
             generation, (unsigned)(i + 1U), kind_name(entry->kind),
             (unsigned)shown(entry->object, true), label);
    }
    if (end < entry_count)
        emit(write, context, "[TAB5/CLI] MORE tab5 controls %u", (unsigned)end);
}

static lv_obj_t *resolve(const tab5_ui_cli_request_t *request, int tab,
                         tab5_ui_cli_write_fn write, void *context,
                         control_kind_t *kind)
{
    if (snapshot_tab != tab || request->generation != generation ||
        request->id == 0U || request->id > entry_count) {
        emit(write, context, "[TAB5/CLI] ERROR stale control; run tab5 controls again");
        return NULL;
    }
    control_entry_t *entry = &entries[request->id - 1U];
    lv_obj_t *object = entry->object;
    if (!(contains(lv_screen_active(), object, 0U) ||
          contains(lv_layer_top(), object, 0U) ||
          contains(lv_layer_sys(), object, 0U))) {
        emit(write, context, "[TAB5/CLI] ERROR control was removed; refresh list");
        return NULL;
    }
    control_kind_t current;
    if (!kind_of(object, &current) || current != entry->kind ||
        lv_obj_get_parent(object) != entry->parent ||
        lv_obj_get_index(object) != entry->child_index ||
        fingerprint(object, current) != entry->fingerprint) {
        emit(write, context, "[TAB5/CLI] ERROR control changed; refresh list");
        return NULL;
    }
    *kind = current;
    return object;
}

static bool integer(const char *text, int32_t *value)
{
    if (!text || !*text || !value) return false;
    errno = 0;
    char *end = NULL;
    long parsed = strtol(text, &end, 10);
    if (errno || !end || *end || parsed < INT32_MIN || parsed > INT32_MAX) return false;
    *value = (int32_t)parsed;
    return true;
}

static bool ascii_contains(const char *text, const char *word)
{
    if (!text || !word || !*word) return false;
    for (; *text; ++text) {
        const char *a = text, *b = word;
        while (*a && *b) {
            unsigned char ca = (unsigned char)*a, cb = (unsigned char)*b;
            if (ca >= 'A' && ca <= 'Z') ca += 'a' - 'A';
            if (cb >= 'A' && cb <= 'Z') cb += 'a' - 'A';
            if (ca != cb) break;
            ++a; ++b;
        }
        if (!*b) return true;
    }
    return false;
}

static bool sensitive_text(lv_obj_t *object)
{
    if (lv_textarea_get_password_mode(object)) return true;
    const char *placeholder = lv_textarea_get_placeholder_text(object);
    if (ascii_contains(placeholder, "password") ||
        ascii_contains(placeholder, "passphrase") ||
        ascii_contains(placeholder, "secret") ||
        ascii_contains(placeholder, "token") ||
        ascii_contains(placeholder, "credential") ||
        ascii_contains(placeholder, "api key")) return true;
    /* Several GUI focus callbacks clear the placeholder. Do not expose a
     * focused field whose identity can no longer be established. */
    return lv_obj_has_state(object, LV_STATE_FOCUSED) &&
           (!placeholder || !*placeholder);
}

static void value_line(lv_obj_t *object, control_kind_t kind,
                       tab5_ui_cli_write_fn write, void *context)
{
    char value[96] = {0};
    switch (kind) {
    case K_CHECKBOX: case K_SWITCH:
        snprintf(value, sizeof(value), "%u", (unsigned)lv_obj_has_state(object, LV_STATE_CHECKED)); break;
    case K_DROPDOWN:
        lv_dropdown_get_selected_str(object, value, sizeof(value)); break;
    case K_ROLLER:
        lv_roller_get_selected_str(object, value, sizeof(value)); break;
    case K_SLIDER:
        snprintf(value, sizeof(value), "%" PRId32 " RANGE=%" PRId32 "..%" PRId32,
                 lv_slider_get_value(object), lv_slider_get_min_value(object),
                 lv_slider_get_max_value(object)); break;
    case K_ARC:
        snprintf(value, sizeof(value), "%" PRId32 " RANGE=%" PRId32 "..%" PRId32,
                 lv_arc_get_value(object), lv_arc_get_min_value(object),
                 lv_arc_get_max_value(object)); break;
    case K_SPINBOX:
        snprintf(value, sizeof(value), "%" PRId32 " RANGE=%" PRId32 "..%" PRId32,
                 lv_spinbox_get_value(object), ((lv_spinbox_t *)object)->range_min,
                 ((lv_spinbox_t *)object)->range_max); break;
    case K_TEXTAREA:
        readable(sensitive_text(object) ? "<secret>" :
                 lv_textarea_get_text(object), value, sizeof(value)); break;
    default: strcpy(value, "action"); break;
    }
    emit(write, context, "[TAB5/CLI] VALUE TYPE=%s DATA=%s", kind_name(kind), value);
}

static void options_line(lv_obj_t *object, control_kind_t kind,
                         tab5_ui_cli_write_fn write, void *context)
{
    const char *options = NULL;
    uint32_t count = 0U;
    if (kind == K_DROPDOWN) {
        options = lv_dropdown_get_options(object);
        count = lv_dropdown_get_option_count(object);
    } else if (kind == K_ROLLER) {
        options = lv_roller_get_options(object);
        count = lv_roller_get_option_count(object);
    }
    if (!options) {
        value_line(object, kind, write, context);
        return;
    }
    emit(write, context, "[TAB5/CLI] OPTIONS COUNT=%" PRIu32, count);
    uint32_t index = 0U;
    while (*options && index < count) {
        const char *end = strchr(options, '\n');
        size_t length = end ? (size_t)(end - options) : strlen(options);
        char label[96];
        size_t copy = length < sizeof(label) - 1U ? length : sizeof(label) - 1U;
        memcpy(label, options, copy);
        label[copy] = 0;
        emit(write, context, "[TAB5/CLI] OPTION %" PRIu32 " %s", index, label);
        ++index;
        if (!end) break;
        options = end + 1U;
    }
}

static bool set_value(lv_obj_t *object, control_kind_t kind, const char *value,
                      bool secret_input,
                      tab5_ui_cli_write_fn write, void *context)
{
    int32_t number;
    if (kind == K_CHECKBOX || kind == K_SWITCH) {
        if (strcmp(value, "0") && strcmp(value, "1")) return false;
        if (value[0] == '1') lv_obj_add_state(object, LV_STATE_CHECKED);
        else lv_obj_remove_state(object, LV_STATE_CHECKED);
    } else if (kind == K_DROPDOWN || kind == K_ROLLER) {
        if (!integer(value, &number) || number < 0 ||
            (uint32_t)number >= (kind == K_DROPDOWN ?
                lv_dropdown_get_option_count(object) : lv_roller_get_option_count(object)))
            return false;
        if (kind == K_DROPDOWN) lv_dropdown_set_selected(object, (uint32_t)number);
        else lv_roller_set_selected(object, (uint32_t)number, LV_ANIM_OFF);
    } else if (kind == K_SLIDER || kind == K_ARC) {
        int32_t minimum = kind == K_SLIDER ? lv_slider_get_min_value(object) :
                          lv_arc_get_min_value(object);
        int32_t maximum = kind == K_SLIDER ? lv_slider_get_max_value(object) :
                          lv_arc_get_max_value(object);
        if (!integer(value, &number) || number < minimum || number > maximum)
            return false;
        if (kind == K_SLIDER) lv_slider_set_value(object, number, LV_ANIM_OFF);
        else lv_arc_set_value(object, number);
    } else if (kind == K_SPINBOX) {
        if (!integer(value, &number)) return false;
        /* LVGL has no public range getter. Check the pinned widget's range
         * before calling its setter: a rejected, clamped value would already
         * emit VALUE_CHANGED and could persist an unintended setting. */
        const lv_spinbox_t *spinbox = (const lv_spinbox_t *)object;
        if (number < spinbox->range_min || number > spinbox->range_max)
            return false;
        lv_spinbox_set_value(object, number);
        return true; /* lv_spinbox_set_value already emitted VALUE_CHANGED. */
    } else if (kind == K_TEXTAREA) {
        if (sensitive_text(object) && !secret_input) {
            emit(write, context, "[TAB5/CLI] ERROR secret field requires no-echo input");
            return false;
        }
        uint32_t max_length = lv_textarea_get_max_length(object);
        if (max_length && strlen(value) > max_length) return false;
        const char *accepted = lv_textarea_get_accepted_chars(object);
        if (accepted && strspn(value, accepted) != strlen(value)) return false;
        lv_textarea_set_text(object, value);
        return true; /* LVGL emits VALUE_CHANGED while setting text. */
    } else return false;
    lv_obj_send_event(object, LV_EVENT_VALUE_CHANGED, NULL);
    /* A real slider gesture ends with RELEASED. Brightness and screen-lock
     * handlers commit at that boundary, so VALUE_CHANGED alone is incomplete. */
    if (kind == K_SLIDER && lv_obj_is_valid(object))
        lv_obj_send_event(object, LV_EVENT_RELEASED, NULL);
    return true;
}

static bool append_text(lv_obj_t *object, const char *chunk)
{
    if (sensitive_text(object)) return false;
    size_t old_length = strlen(lv_textarea_get_text(object));
    size_t add_length = strlen(chunk);
    uint32_t max_length = lv_textarea_get_max_length(object);
    if (max_length && (old_length > max_length || add_length > max_length - old_length))
        return false;
    const char *accepted = lv_textarea_get_accepted_chars(object);
    if (accepted && strspn(chunk, accepted) != add_length) return false;
    if (lv_textarea_get_one_line(object) && strchr(chunk, '\n')) return false;
    lv_textarea_add_text(object, chunk);
    return true; /* LVGL emits VALUE_CHANGED. */
}

static void readback_if_live(lv_obj_t *object, control_kind_t expected,
                             tab5_ui_cli_write_fn write, void *context)
{
    control_kind_t current;
    if (!lv_obj_is_valid(object) || !kind_of(object, &current) ||
        current != expected ||
        !(contains(lv_screen_active(), object, 0U) ||
          contains(lv_layer_top(), object, 0U) ||
          contains(lv_layer_sys(), object, 0U)))
        return;
    value_line(object, current, write, context);
}

static bool raw_mutation_authorized(const tab5_ui_cli_request_t *request,
                                    lv_obj_t *object)
{
    (void)request;
    (void)object;
    /* No raw widget mutation has been reviewed as safe for every GUI state.
     * Reviewed actions are introduced through stable semantic paths. */
    return false;
}

void tab5_ui_cli_control(const tab5_ui_cli_request_t *request, int tab,
                         tab5_ui_cli_write_fn write, void *context)
{
    if (!request || !write) return;
    update_layout();
    control_kind_t kind;
    lv_obj_t *object = resolve(request, tab, write, context, &kind);
    if (!object) return;
    if (request->action == TAB5_UI_CLI_GET) {
        value_line(object, kind, write, context);
        return;
    }
    if (request->action == TAB5_UI_CLI_DESCRIBE) {
        char label[96];
        control_label(object, kind, label);
        emit(write, context, "[TAB5/CLI] CONTROL TYPE=%s ENABLED=%u LABEL=%s",
             kind_name(kind), (unsigned)shown(object, true), label);
        options_line(object, kind, write, context);
        return;
    }
    if (request->action == TAB5_UI_CLI_OPTIONS) {
        options_line(object, kind, write, context);
        return;
    }
    /* A generation-bound widget is not an authorization boundary. The old
     * raw click/run path could reach active RF and destructive controls with
     * no stable action or target. Keep inspection, but require reviewed
     * semantic commands for mutations. */
    if (!raw_mutation_authorized(request, object)) {
        emit(write, context,
             "[TAB5/CLI] ERROR raw mutation unavailable; use a named semantic action");
        return;
    }
    if (!shown(object, true)) {
        emit(write, context, "[TAB5/CLI] ERROR disabled or hidden control");
        return;
    }
    lv_obj_scroll_to_view(object, LV_ANIM_OFF);
    update_layout();
    if (!reachable(object)) {
        emit(write, context, "[TAB5/CLI] ERROR control is covered or unreachable");
        return;
    }
    if (request->action == TAB5_UI_CLI_SET ||
        request->action == TAB5_UI_CLI_SECRET) {
        bool secret_input = request->action == TAB5_UI_CLI_SECRET;
        if (secret_input && (kind != K_TEXTAREA || !sensitive_text(object))) {
            emit(write, context, "[TAB5/CLI] ERROR secret input requires a sensitive text field");
            return;
        }
        if (!set_value(object, kind, request->value, secret_input, write, context)) {
            emit(write, context, "[TAB5/CLI] ERROR invalid value or control type");
            return;
        }
        emit(write, context, "[TAB5/CLI] SET dispatched; inspect status/readback");
        readback_if_live(object, kind, write, context);
    } else if (request->action == TAB5_UI_CLI_APPEND ||
               request->action == TAB5_UI_CLI_NEWLINE) {
        if (kind != K_TEXTAREA || !append_text(object,
                request->action == TAB5_UI_CLI_NEWLINE ? "\n" : request->value)) {
            emit(write, context, "[TAB5/CLI] ERROR text field or appended value unavailable");
            return;
        }
        emit(write, context, "[TAB5/CLI] TEXT dispatched; inspect readback");
        readback_if_live(object, kind, write, context);
    } else if (request->action == TAB5_UI_CLI_CLICK ||
               request->action == TAB5_UI_CLI_LONG) {
        if (kind != K_BUTTON) {
            emit(write, context, "[TAB5/CLI] ERROR use tab5 set for this control");
            return;
        }
        lv_obj_send_event(object, request->action == TAB5_UI_CLI_LONG ?
                          LV_EVENT_LONG_PRESSED : LV_EVENT_CLICKED, NULL);
        emit(write, context, "[TAB5/CLI] ACTION dispatched; inspect status");
    } else if (request->action == TAB5_UI_CLI_COMMIT) {
        if (kind != K_TEXTAREA) {
            emit(write, context, "[TAB5/CLI] ERROR commit requires a text field");
            return;
        }
        lv_obj_send_event(object, LV_EVENT_READY, NULL);
        emit(write, context, "[TAB5/CLI] text ready event dispatched");
    } else return;
    tab5_ui_cli_invalidate();
}
