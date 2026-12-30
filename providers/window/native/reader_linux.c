/* Screen readers of Linux, as Orca, through AT-SPI: the components of the window are objects on a bus
   of their own. The library of D-Bus is looked for when the program runs, so it also starts where it
   is missing, and nothing goes on the bus until somebody turns on a screen reader. */
#include "reader.h"

#if !defined(_WIN32) && !defined(__APPLE__)

#include <fcntl.h>
#include <poll.h>
#include <unistd.h>

typedef struct DBusConnection DBusConnection;
typedef struct DBusMessage DBusMessage;
/* The library keeps its own things in these, and both are smaller there. */
typedef struct DBusMessageIter {
    void* room[32];
} DBusMessageIter;
typedef struct DBusError {
    const char *name, *message;
    unsigned int flags;
    void* room[4];
} DBusError;
typedef unsigned int dbus_bool;

enum { BUS_SESSION = 0, CALL = 1, SIGNAL = 4 };

#define BUS_CALLS(X)                                                                               \
    X(DBusConnection*, bus_get_private, (int, DBusError*))                                         \
    X(dbus_bool, bus_register, (DBusConnection*, DBusError*))                                      \
    X(const char*, bus_get_unique_name, (DBusConnection*))                                         \
    X(void, bus_add_match, (DBusConnection*, const char*, DBusError*))                             \
    X(void, error_init, (DBusError*))                                                              \
    X(void, error_free, (DBusError*))                                                              \
    X(DBusConnection*, connection_open_private, (const char*, DBusError*))                         \
    X(void, connection_close, (DBusConnection*))                                                   \
    X(void, connection_unref, (DBusConnection*))                                                   \
    X(void, connection_set_exit_on_disconnect, (DBusConnection*, dbus_bool))                       \
    X(dbus_bool, connection_get_unix_fd, (DBusConnection*, int*))                                  \
    X(dbus_bool, connection_read_write, (DBusConnection*, int))                                    \
    X(DBusMessage*, connection_pop_message, (DBusConnection*))                                     \
    X(dbus_bool, connection_get_is_connected, (DBusConnection*))                                   \
    X(dbus_bool, connection_send, (DBusConnection*, DBusMessage*, unsigned int*))                  \
    X(void, connection_flush, (DBusConnection*))                                                   \
    X(DBusMessage*, connection_send_with_reply_and_block,                                          \
      (DBusConnection*, DBusMessage*, int, DBusError*))                                            \
    X(DBusMessage*, message_new_method_call, (const char*, const char*, const char*, const char*)) \
    X(DBusMessage*, message_new_method_return, (DBusMessage*))                                     \
    X(DBusMessage*, message_new_error, (DBusMessage*, const char*, const char*))                   \
    X(DBusMessage*, message_new_signal, (const char*, const char*, const char*))                   \
    X(void, message_unref, (DBusMessage*))                                                         \
    X(int, message_get_type, (DBusMessage*))                                                       \
    X(const char*, message_get_path, (DBusMessage*))                                               \
    X(const char*, message_get_interface, (DBusMessage*))                                          \
    X(const char*, message_get_member, (DBusMessage*))                                             \
    X(dbus_bool, message_get_no_reply, (DBusMessage*))                                             \
    X(dbus_bool, message_iter_init, (DBusMessage*, DBusMessageIter*))                              \
    X(void, message_iter_init_append, (DBusMessage*, DBusMessageIter*))                            \
    X(int, message_iter_get_arg_type, (DBusMessageIter*))                                          \
    X(void, message_iter_get_basic, (DBusMessageIter*, void*))                                     \
    X(dbus_bool, message_iter_next, (DBusMessageIter*))                                            \
    X(void, message_iter_recurse, (DBusMessageIter*, DBusMessageIter*))                            \
    X(dbus_bool, message_iter_append_basic, (DBusMessageIter*, int, const void*))                  \
    X(dbus_bool, message_iter_open_container,                                                      \
      (DBusMessageIter*, int, const char*, DBusMessageIter*))                                      \
    X(dbus_bool, message_iter_close_container, (DBusMessageIter*, DBusMessageIter*))

typedef struct bus_calls {
#define X(result, name, arguments) result(*name) arguments;
    BUS_CALLS(X)
#undef X
} bus_calls;

static bus_calls bus;

static bool bus_load(void) {
    static bool asked, found;
    if (asked)
        return found;
    asked = true;
    SDL_SharedObject* library = SDL_LoadObject("libdbus-1.so.3");
    if (library == NULL)
        return false;
    found = true;
#define X(result, name, arguments)                                                                 \
    bus.name = (result(*) arguments)SDL_LoadFunction(library, "dbus_" #name);                      \
    found = found && bus.name != NULL;
    BUS_CALLS(X)
#undef X
    return found;
}

/* One thing that a screen reader hears. The thread of the bus sends it. */
typedef struct note {
    struct note* next;
    int32_t element;
    const char *interface, *member, *detail;
    int32_t first, second;
    /* A text to send, or NULL. */
    char* text;
    /* The number to send when there is no text. */
    int32_t number;
    bool has_child;
} note;

typedef struct linux_reader {
    SDL_Thread* thread;
    int wake[2];
    SDL_AtomicInt listens, stops;
    note *first, *last;
    DBusConnection *session, *link;
    char name[64];
    char desktop[64], desktop_path[128];
    int32_t number;
} linux_reader;

#define A11Y "org.a11y.atspi."
#define PATH "/org/a11y/atspi/accessible/"
#define ROOT PATH "root"
#define NULL_PATH "/org/a11y/atspi/null"

static void node_path(int32_t element, char path[64]) {
    if (element == 0)
        SDL_strlcpy(path, PATH "window", 64);
    else
        SDL_snprintf(path, 64, PATH "%d", (int)element);
}

static const char* role_name(const reads_node* node, uint32_t* number) {
    static const struct {
        uint32_t number;
        const char* name;
    } roles[READS_COUNT] = {
        [READS_WINDOW] = {23, "frame"},
        [READS_GROUP] = {99, "grouping"},
        [READS_HEADING] = {83, "heading"},
        [READS_TEXT] = {116, "static"},
        [READS_STATUS] = {54, "status bar"},
        [READS_BUTTON] = {43, "button"},
        [READS_MENU_BUTTON] = {43, "button"},
        /* Many readers do not know the role of a switch yet, so its attributes tell it. */
        [READS_SWITCH] = {62, "toggle button"},
        [READS_CHECK] = {7, "check box"},
        [READS_SLIDER] = {51, "slider"},
        [READS_FIELD] = {79, "entry"},
        [READS_WRITING] = {79, "entry"},
        [READS_CHOICES] = {99, "grouping"},
        [READS_RADIO] = {44, "radio button"},
        [READS_TABS] = {38, "page tab list"},
        [READS_TAB] = {37, "page tab"},
        [READS_PAGE] = {39, "panel"},
        [READS_MENU] = {33, "menu"},
        [READS_COMMAND] = {35, "menu item"},
        [READS_DIALOG] = {16, "dialog"},
        [READS_PROGRESS] = {42, "progress bar"},
        [READS_TABLE] = {55, "table"},
        [READS_ROW] = {90, "table row"},
        [READS_HEAD] = {57, "table column header"},
        [READS_CELL] = {56, "table cell"},
        [READS_ITEM] = {43, "button"},
        [READS_TOGGLE] = {62, "toggle button"},
        [READS_LIST] = {98, "list box"},
        [READS_LIST_ITEM] = {32, "list item"},
        [READS_TREE] = {65, "tree"},
        [READS_TREE_ITEM] = {91, "tree item"},
    };
    *number = roles[node->reads].number;
    return roles[node->reads].name;
}

static Uint64 state_of(const reader* self, const reads_node* node) {
    enum {
        ACTIVE = 1,
        CHECKED = 4,
        EDITABLE = 7,
        ENABLED = 8,
        EXPANDABLE = 9,
        EXPANDED = 10,
        FOCUSABLE = 11,
        FOCUSED = 12,
        MODAL = 16,
        MULTI_LINE = 17,
        PRESSED = 20,
        SELECTABLE = 22,
        SELECTED = 23,
        SENSITIVE = 24,
        SHOWING = 25,
        SINGLE_LINE = 26,
        VISIBLE = 30,
        INVALID_ENTRY = 36,
        SELECTABLE_TEXT = 38,
        CHECKABLE = 41,
        HAS_POPUP = 42,
    };
#define BIT(state) ((Uint64)1 << (state))
    const bool on = (node->flags & READS_ON) != 0;
    Uint64 states = BIT(ENABLED) | BIT(SENSITIVE) | BIT(VISIBLE);
    /* The rows of a list over and under those in sight have no height. */
    if (node->height > 0 || node->element == 0)
        states |= BIT(SHOWING);
    if ((node->flags & READS_ACTIVE) != 0)
        states |= BIT(FOCUSABLE);
    if ((node->flags & READS_FOCUSED) != 0)
        states |= BIT(FOCUSED);
    if ((node->flags & READS_WRONG) != 0)
        states |= BIT(INVALID_ENTRY);
    switch (node->reads) {
    case READS_WINDOW:
        if (self->active)
            states |= BIT(ACTIVE);
        break;
    case READS_MENU_BUTTON:
        states |= BIT(HAS_POPUP) | BIT(EXPANDABLE) | (on ? BIT(EXPANDED) : 0);
        break;
    case READS_CHECK:
    case READS_RADIO:
        states |= BIT(CHECKABLE) | (on ? BIT(CHECKED) : 0);
        break;
    case READS_SWITCH:
    case READS_TOGGLE:
        states |= BIT(CHECKABLE) | (on ? BIT(CHECKED) | BIT(PRESSED) : 0);
        break;
    case READS_TAB:
    case READS_LIST_ITEM:
        states |= BIT(SELECTABLE) | (on ? BIT(SELECTED) : 0);
        break;
    case READS_ROW:
        if (reads_line(node))
            states |= BIT(SELECTABLE) | (on ? BIT(SELECTED) : 0);
        break;
    case READS_TREE_ITEM:
        if (reads_opens(node))
            states |= BIT(EXPANDABLE) | (on ? BIT(EXPANDED) : 0);
        if (reads_line(node))
            states |= BIT(SELECTABLE) | (reads_chosen(node) ? BIT(SELECTED) : 0);
        break;
    case READS_FIELD:
        states |= BIT(EDITABLE) | BIT(SINGLE_LINE) | BIT(SELECTABLE_TEXT);
        break;
    case READS_WRITING:
        states |= BIT(EDITABLE) | BIT(MULTI_LINE) | BIT(SELECTABLE_TEXT);
        break;
    case READS_DIALOG:
        states |= BIT(MODAL);
        break;
    default:
        break;
    }
    return states;
#undef BIT
}

/* The parts of an answer, one after the other. */
static void put(DBusMessageIter* to, int type, const void* value) {
    bus.message_iter_append_basic(to, type, value);
}

static void put_text(DBusMessageIter* to, const char* text) {
    /* The bus takes only text that is right. */
    const char* words = text == NULL ? "" : text;
    put(to, 's', &words);
}

static void put_number(DBusMessageIter* to, int32_t value) {
    put(to, 'i', &value);
}

static void put_count(DBusMessageIter* to, uint32_t value) {
    put(to, 'u', &value);
}

static void put_bool(DBusMessageIter* to, bool value) {
    const dbus_bool whole = value;
    put(to, 'b', &whole);
}

static void put_real(DBusMessageIter* to, double value) {
    put(to, 'd', &value);
}

static void put_object(DBusMessageIter* to, const char* name, const char* path) {
    DBusMessageIter pair;
    bus.message_iter_open_container(to, 'r', NULL, &pair);
    put(&pair, 's', &name);
    put(&pair, 'o', &path);
    bus.message_iter_close_container(to, &pair);
}

static void put_node(const linux_reader* own, DBusMessageIter* to, const reads_node* node) {
    char path[64] = NULL_PATH;
    if (node != NULL)
        node_path(node->element, path);
    put_object(to, node == NULL ? "" : own->name, path);
}

static void put_pair(DBusMessageIter* to, int32_t first, int32_t second) {
    DBusMessageIter pair;
    bus.message_iter_open_container(to, 'r', NULL, &pair);
    put_number(&pair, first);
    put_number(&pair, second);
    bus.message_iter_close_container(to, &pair);
}

static void put_states(DBusMessageIter* to, Uint64 states) {
    DBusMessageIter list;
    bus.message_iter_open_container(to, 'a', "u", &list);
    put_count(&list, (uint32_t)states);
    put_count(&list, (uint32_t)(states >> 32));
    bus.message_iter_close_container(to, &list);
}

static void put_pairs(DBusMessageIter* to, const char* const* pairs, size_t count) {
    DBusMessageIter list, entry;
    bus.message_iter_open_container(to, 'a', "{ss}", &list);
    for (size_t at = 0; at + 1 < count; at += 2) {
        bus.message_iter_open_container(&list, 'e', NULL, &entry);
        put_text(&entry, pairs[at]);
        put_text(&entry, pairs[at + 1]);
        bus.message_iter_close_container(&list, &entry);
    }
    bus.message_iter_close_container(to, &list);
}

/* The arguments of a call. */
static bool take(DBusMessageIter* from, int type, void* value) {
    if (bus.message_iter_get_arg_type(from) != type)
        return false;
    bus.message_iter_get_basic(from, value);
    bus.message_iter_next(from);
    return true;
}

/* AT-SPI counts letters, and the program bytes. */
static int32_t letters_of(const char* text, size_t bytes) {
    int32_t count = 0;
    for (size_t at = 0; at < bytes && text[at] != 0; at++)
        count += (text[at] & 0xC0) != 0x80;
    return count;
}

static size_t bytes_of(const char* text, int32_t letters) {
    size_t at = 0;
    while (text[at] != 0) {
        if ((text[at] & 0xC0) != 0x80 && letters-- <= 0)
            break;
        at++;
    }
    return at;
}

static char* piece_of(const char* text, size_t from, size_t to) {
    return SDL_strndup(text + from, to > from ? to - from : 0);
}

/* What a client of AT-SPI asks for: characters, words, sentences, lines and paragraphs. */
static enum reads_unit unit_of(uint32_t kind) {
    static const enum reads_unit units[] = {UNIT_CHARACTER, UNIT_WORD, UNIT_BLOCK, UNIT_LINE};
    return kind < SDL_arraysize(units) ? units[kind] : UNIT_BLOCK;
}

static bool has_value(const reads_node* node) {
    return node->reads == READS_SLIDER || node->reads == READS_PROGRESS;
}

static bool is_cell(const reads_node* node) {
    return node->reads == READS_CELL || node->reads == READS_HEAD;
}

static size_t interfaces_of(const reads_node* node, const char* names[8]) {
    size_t count = 0;
    names[count++] = A11Y "Accessible";
    if (node == NULL) {
        names[count++] = A11Y "Application";
        return count;
    }
    names[count++] = A11Y "Component";
    if (reads_can_press(node))
        names[count++] = A11Y "Action";
    if (has_value(node))
        names[count++] = A11Y "Value";
    if (reads_writes(node->reads)) {
        names[count++] = A11Y "Text";
        names[count++] = A11Y "EditableText";
    }
    if (node->reads == READS_TABLE)
        names[count++] = A11Y "Table";
    if (is_cell(node))
        names[count++] = A11Y "TableCell";
    return count;
}

/* The names of the properties of an interface, so that GetAll can go through them. */
static const char* const accessible_names[] = {"Name",       "Description", "Parent", "ChildCount",
                                               "Locale",     "AccessibleId", "HelpText", NULL};
static const char* const application_names[] = {"ToolkitName", "Version", "ToolkitVersion",
                                                "AtspiVersion", "Id", NULL};
static const char* const action_names[] = {"NActions", NULL};
static const char* const value_names[] = {"MinimumValue", "MaximumValue", "MinimumIncrement",
                                          "CurrentValue", "Text", NULL};
static const char* const text_names[] = {"CharacterCount", "CaretOffset", NULL};
static const char* const table_names[] = {"NRows",         "NColumns", "Caption", "Summary",
                                          "NSelectedRows", "NSelectedColumns", NULL};
static const char* const cell_names[] = {"ColumnSpan", "Position", "RowSpan", "Table", NULL};
static const char* const no_names[] = {NULL};

static const char* const* names_of(const char* interface) {
    const char* name = interface;
    if (SDL_strncmp(name, A11Y, sizeof A11Y - 1) != 0)
        return no_names;
    name += sizeof A11Y - 1;
    if (SDL_strcmp(name, "Accessible") == 0)
        return accessible_names;
    if (SDL_strcmp(name, "Application") == 0)
        return application_names;
    if (SDL_strcmp(name, "Action") == 0)
        return action_names;
    if (SDL_strcmp(name, "Value") == 0)
        return value_names;
    if (SDL_strcmp(name, "Text") == 0)
        return text_names;
    if (SDL_strcmp(name, "Table") == 0)
        return table_names;
    if (SDL_strcmp(name, "TableCell") == 0)
        return cell_names;
    return no_names;
}

/* The text beside a line of a list. */
static bool has_words(const reads_node* node) {
    return node->reads == READS_ITEM || node->reads == READS_LIST_ITEM ||
           node->reads == READS_TREE_ITEM;
}

/* The rows of a table that are chosen, which are among those that it draws. */
static size_t chosen_rows(const reads_tree* tree, const reads_node* table, int32_t* rows, size_t room) {
    size_t count = 0;
    for (size_t at = 0; at < tree->count; at++) {
        const reads_node* one = &tree->nodes[at];
        if (one->parent != table->element || !reads_line(one) || !reads_chosen(one))
            continue;
        if (count < room)
            rows[count] = reads_spot_of(tree, one).row;
        count++;
    }
    return count;
}

/* Writes the value of a property as a variant. The node is NULL for the program itself. */
static bool put_property(const reader* self, const reads_node* node, const char* property,
                         DBusMessageIter* to) {
    const linux_reader* own = self->system;
    DBusMessageIter value;
#define IS(name) (SDL_strcmp(property, name) == 0)
#define WRAP(signature, work)                                                                      \
    do {                                                                                           \
        bus.message_iter_open_container(to, 'v', signature, &value);                               \
        work;                                                                                      \
        bus.message_iter_close_container(to, &value);                                              \
        return true;                                                                               \
    } while (0)
    if (IS("Name"))
        WRAP("s", put_text(&value, node == NULL || node->element == 0 ? self->title : node->name));
    if (IS("Description"))
        WRAP("s", put_text(&value, node != NULL && has_words(node)       ? node->value
                                 : node != NULL && node->help != NULL ? node->help
                                                                      : ""));
    if (IS("HelpText"))
        WRAP("s", put_text(&value, node != NULL && node->help != NULL ? node->help : ""));
    if (IS("Locale"))
        WRAP("s", put_text(&value, ""));
    if (IS("AccessibleId")) {
        char id[16] = "";
        if (node != NULL)
            SDL_snprintf(id, sizeof id, "%d", (int)node->element);
        WRAP("s", put_text(&value, id));
    }
    if (IS("Parent")) {
        if (node == NULL)
            WRAP("(so)", put_object(&value, own->desktop, own->desktop_path));
        if (node->element == 0)
            WRAP("(so)", put_object(&value, own->name, ROOT));
        WRAP("(so)", put_node(own, &value, reads_find(&self->now, node->parent)));
    }
    if (IS("ChildCount"))
        WRAP("i", put_number(&value, node == NULL ? self->now.count != 0
                                                  : (int32_t)reads_children(&self->now,
                                                                            node->element)));
    if (node == NULL) {
        if (IS("ToolkitName"))
            WRAP("s", put_text(&value, "Foundation UI"));
        if (IS("Version") || IS("ToolkitVersion"))
            WRAP("s", put_text(&value, "1.0"));
        if (IS("AtspiVersion"))
            WRAP("s", put_text(&value, "2.1"));
        if (IS("Id"))
            WRAP("i", put_number(&value, own->number));
        return false;
    }
    if (IS("NActions"))
        WRAP("i", put_number(&value, reads_can_press(node)));
    if (IS("MinimumValue"))
        WRAP("d", put_real(&value, node->low));
    if (IS("MaximumValue"))
        WRAP("d", put_real(&value, node->high));
    if (IS("MinimumIncrement"))
        WRAP("d", put_real(&value, node->reads == READS_SLIDER));
    if (IS("CurrentValue"))
        WRAP("d", put_real(&value, node->now));
    if (IS("Text"))
        WRAP("s", put_text(&value, ""));
    if (IS("CharacterCount"))
        WRAP("i", put_number(&value, letters_of(node->value, SDL_strlen(node->value))));
    if (IS("CaretOffset"))
        WRAP("i", put_number(&value, self->now.field == node->element
                                         ? letters_of(node->value, self->now.caret)
                                         : 0));
    if (node->reads == READS_TABLE) {
        int32_t rows = 0, columns = 0;
        reads_size(&self->now, node, &rows, &columns);
        if (IS("NRows") || IS("NColumns"))
            WRAP("i", put_number(&value, IS("NRows") ? rows : columns));
        if (IS("NSelectedRows") || IS("NSelectedColumns"))
            WRAP("i", put_number(&value, IS("NSelectedRows")
                                             ? (int32_t)chosen_rows(&self->now, node, NULL, 0)
                                             : 0));
        if (IS("Caption") || IS("Summary"))
            WRAP("(so)", put_node(own, &value, NULL));
    }
    if (is_cell(node)) {
        const reads_spot spot = reads_spot_of(&self->now, node);
        if (IS("ColumnSpan") || IS("RowSpan"))
            WRAP("i", put_number(&value, 1));
        if (IS("Position"))
            WRAP("(ii)", put_pair(&value, spot.row, spot.column));
        if (IS("Table"))
            WRAP("(so)", put_node(own, &value, spot.table));
    }
    return false;
#undef WRAP
}

static void place_of(const reader* self, const reads_node* node, uint32_t space, int32_t place[4]) {
    int x = 0, y = 0;
    /* Wayland tells no window where it is, and then the numbers are those in the window. */
    if (space == 0)
        SDL_GetWindowPosition(self->window, &x, &y);
    if (space == 2 && node->element != 0) {
        const reads_node* parent = reads_find(&self->now, node->parent);
        if (parent != NULL) {
            x = -(int)parent->x;
            y = -(int)parent->y;
        }
    }
    place[0] = (int32_t)node->x + x;
    place[1] = (int32_t)node->y + y;
    place[2] = (int32_t)node->width;
    place[3] = (int32_t)node->height;
}

static void ask(const reader* self, enum reader_ask kind, float x, float y, const char* text) {
    reader_ask((reader*)self, kind, x, y, text);
}

static void put_range(DBusMessageIter* to, const reads_node* node, size_t from, size_t end) {
    char* words = piece_of(node->value, from, end);
    put_text(to, words);
    put_number(to, letters_of(node->value, from));
    put_number(to, letters_of(node->value, end));
    SDL_free(words);
}

static bool answer_text(const reader* self, const reads_node* node, const char* member,
                        DBusMessageIter* from, DBusMessageIter* to) {
    const reads_tree* tree = &self->now;
    const bool here = tree->field == node->element;
    const size_t size = SDL_strlen(node->value);
    const size_t low = here ? SDL_min(tree->caret, tree->anchor) : 0;
    const size_t high = here ? SDL_max(tree->caret, tree->anchor) : 0;
    int32_t first = 0, second = 0, third = 0;
    uint32_t kind = 0;
#define CALLED(name) (SDL_strcmp(member, name) == 0)
    if (CALLED("GetText")) {
        take(from, 'i', &first);
        take(from, 'i', &second);
        const size_t start = bytes_of(node->value, SDL_max(first, 0));
        char* words = piece_of(node->value, start, second < 0 ? size : bytes_of(node->value, second));
        put_text(to, words);
        SDL_free(words);
        return true;
    }
    if (CALLED("SetCaretOffset") || CALLED("SetSelection") || CALLED("AddSelection")) {
        if (CALLED("SetSelection"))
            take(from, 'i', &third);
        take(from, 'i', &first);
        if (!take(from, 'i', &second))
            second = first;
        /* The offsets are for the field that has the keyboard. */
        if (!here)
            ask(self, READER_FOCUS, (float)node->element, 0, NULL);
        ask(self, READER_CHOOSE, (float)bytes_of(node->value, second),
            (float)bytes_of(node->value, first), NULL);
        put_bool(to, true);
        return true;
    }
    if (CALLED("RemoveSelection")) {
        if (here)
            ask(self, READER_CHOOSE, (float)tree->caret, (float)tree->caret, NULL);
        put_bool(to, here);
        return true;
    }
    if (CALLED("GetNSelections")) {
        put_number(to, low != high);
        return true;
    }
    if (CALLED("GetSelection")) {
        put_number(to, letters_of(node->value, low));
        put_number(to, letters_of(node->value, high));
        return true;
    }
    if (CALLED("GetStringAtOffset") || CALLED("GetTextAtOffset") || CALLED("GetTextBeforeOffset") ||
        CALLED("GetTextAfterOffset")) {
        take(from, 'i', &first);
        take(from, 'u', &kind);
        /* The older calls count letters, words, words, sentences, sentences, lines and lines. */
        static const uint32_t older[] = {0, 1, 1, 4, 4, 3, 3};
        if (!CALLED("GetStringAtOffset"))
            kind = kind < SDL_arraysize(older) ? older[kind] : 3;
        size_t start = 0, end = 0;
        const size_t at = bytes_of(node->value, SDL_max(first, 0));
        reads_part(tree, node, at, unit_of(kind), &start, &end);
        if (CALLED("GetTextBeforeOffset")) {
            if (start == 0)
                end = 0;
            else
                reads_part(tree, node, start - 1, unit_of(kind), &start, &end);
        }
        if (CALLED("GetTextAfterOffset")) {
            if (end >= size)
                start = end = size;
            else
                reads_part(tree, node, end, unit_of(kind), &start, &end);
        }
        put_range(to, node, start, end);
        return true;
    }
    if (CALLED("GetCharacterAtOffset")) {
        take(from, 'i', &first);
        const char* at = node->value + bytes_of(node->value, SDL_max(first, 0));
        put_number(to, (int32_t)SDL_StepUTF8(&at, NULL));
        return true;
    }
    if (CALLED("GetDefaultAttributes") || CALLED("GetDefaultAttributeSet")) {
        put_pairs(to, NULL, 0);
        return true;
    }
    if (CALLED("GetAttributes") || CALLED("GetAttributeRun")) {
        put_pairs(to, NULL, 0);
        put_number(to, 0);
        put_number(to, letters_of(node->value, size));
        return true;
    }
    if (CALLED("GetAttributeValue")) {
        put_text(to, "");
        return true;
    }
    if (CALLED("GetCharacterExtents") || CALLED("GetRangeExtents")) {
        int32_t place[4];
        take(from, 'i', &first);
        if (CALLED("GetRangeExtents"))
            take(from, 'i', &second);
        take(from, 'u', &kind);
        place_of(self, node, kind, place);
        for (size_t at = 0; at < 4; at++)
            put_number(to, place[at]);
        return true;
    }
    if (CALLED("GetOffsetAtPoint")) {
        put_number(to, -1);
        return true;
    }
    if (CALLED("ScrollSubstringTo") || CALLED("ScrollSubstringToPoint")) {
        put_bool(to, false);
        return true;
    }
    return false;
}

static bool answer_editable(const reader* self, const reads_node* node, const char* member,
                            DBusMessageIter* from, DBusMessageIter* to) {
    const char* words = "";
    int32_t first = 0, second = 0;
    char* fresh = NULL;
    if (CALLED("SetTextContents")) {
        take(from, 's', &words);
        fresh = SDL_strdup(words);
    } else if (CALLED("InsertText") || CALLED("DeleteText")) {
        const bool inserts = CALLED("InsertText");
        take(from, 'i', &first);
        if (inserts)
            take(from, 's', &words);
        else
            take(from, 'i', &second);
        const size_t at = bytes_of(node->value, SDL_max(first, 0));
        const size_t end = inserts ? at : SDL_max(at, bytes_of(node->value, SDL_max(second, 0)));
        SDL_asprintf(&fresh, "%.*s%s%s", (int)at, node->value, words, node->value + end);
    } else {
        return false;
    }
    if (fresh != NULL)
        ask(self, READER_VALUE, (float)node->element, 0, fresh);
    put_bool(to, fresh != NULL);
    SDL_free(fresh);
    return true;
}

static bool answer_component(const reader* self, const reads_node* node, const char* member,
                             DBusMessageIter* from, DBusMessageIter* to) {
    const linux_reader* own = self->system;
    int32_t place[4], x = 0, y = 0;
    uint32_t space = 1;
    if (CALLED("GetExtents") || CALLED("GetPosition")) {
        take(from, 'u', &space);
        place_of(self, node, space, place);
        const bool whole = CALLED("GetExtents");
        DBusMessageIter pair;
        if (whole)
            bus.message_iter_open_container(to, 'r', NULL, &pair);
        for (size_t at = 0; at < (whole ? 4u : 2u); at++)
            put_number(whole ? &pair : to, place[at]);
        if (whole)
            bus.message_iter_close_container(to, &pair);
        return true;
    }
    if (CALLED("GetSize")) {
        put_number(to, (int32_t)node->width);
        put_number(to, (int32_t)node->height);
        return true;
    }
    if (CALLED("Contains") || CALLED("GetAccessibleAtPoint")) {
        int left = 0, top = 0;
        take(from, 'i', &x);
        take(from, 'i', &y);
        take(from, 'u', &space);
        if (space == 0)
            SDL_GetWindowPosition(self->window, &left, &top);
        const float at_x = (float)(x - left), at_y = (float)(y - top);
        if (CALLED("Contains"))
            put_bool(to, at_x >= node->x && at_y >= node->y && at_x < node->x + node->width &&
                             at_y < node->y + node->height);
        else
            put_node(own, to, reads_at(&self->now, at_x, at_y));
        return true;
    }
    if (CALLED("GetLayer")) {
        put_count(to, node->element == 0 ? 7 : 3);
        return true;
    }
    if (CALLED("GetMDIZOrder")) {
        const int16_t order = 0;
        put(to, 'n', &order);
        return true;
    }
    if (CALLED("GetAlpha")) {
        put_real(to, 1);
        return true;
    }
    if (CALLED("GrabFocus") || CALLED("ScrollTo")) {
        const bool can = (node->flags & READS_ACTIVE) != 0;
        if (can)
            ask(self, READER_FOCUS, (float)node->element, 0, NULL);
        put_bool(to, can);
        return true;
    }
    return false;
}

static const char* action_of(const reads_node* node) {
    switch (node->reads) {
    case READS_SWITCH:
    case READS_CHECK:
        return "toggle";
    case READS_RADIO:
    case READS_TAB:
    case READS_LIST_ITEM:
    case READS_ROW:
        return "select";
    case READS_TREE_ITEM:
        return reads_opens(node) ? "toggle" : "click";
    default:
        return "click";
    }
}

static bool answer_action(const reader* self, const reads_node* node, const char* member,
                          DBusMessageIter* from, DBusMessageIter* to) {
    int32_t index = 0;
    if (CALLED("GetActions")) {
        DBusMessageIter list, one;
        bus.message_iter_open_container(to, 'a', "(sss)", &list);
        bus.message_iter_open_container(&list, 'r', NULL, &one);
        put_text(&one, action_of(node));
        put_text(&one, "");
        put_text(&one, "");
        bus.message_iter_close_container(&list, &one);
        bus.message_iter_close_container(to, &list);
        return true;
    }
    take(from, 'i', &index);
    if (CALLED("GetName") || CALLED("GetLocalizedName")) {
        put_text(to, index == 0 ? action_of(node) : "");
        return true;
    }
    if (CALLED("GetDescription") || CALLED("GetKeyBinding")) {
        put_text(to, "");
        return true;
    }
    if (CALLED("DoAction")) {
        if (index == 0)
            ask(self, READER_PRESS, (float)node->element, 0, NULL);
        put_bool(to, index == 0);
        return true;
    }
    return false;
}

static bool answer_table(const reader* self, const reads_node* node, const char* member,
                         DBusMessageIter* from, DBusMessageIter* to) {
    const linux_reader* own = self->system;
    const reads_tree* tree = &self->now;
    int32_t rows = 0, columns = 0, row = 0, column = 0;
    reads_size(tree, node, &rows, &columns);
    take(from, 'i', &row);
    /* The number of a cell counts all those before it, drawn or not. */
    const bool by_number = SDL_strstr(member, "AtIndex") != NULL;
    if (by_number && columns > 0) {
        column = row < 0 ? -1 : row % columns;
        row = row < 0 ? -1 : row / columns;
    } else {
        take(from, 'i', &column);
    }
    const reads_node* line = reads_in(tree, node, row, -1);
    const bool on = line != NULL && reads_line(line) && reads_chosen(line);
    if (CALLED("GetAccessibleAt")) {
        put_node(own, to, column < 0 ? NULL : reads_in(tree, node, row, column));
        return true;
    }
    if (CALLED("GetIndexAt")) {
        const bool there = row >= 0 && row < rows && column >= 0 && column < columns;
        put_number(to, there ? row * columns + column : -1);
        return true;
    }
    if (CALLED("GetRowAtIndex") || CALLED("GetColumnAtIndex")) {
        put_number(to, CALLED("GetRowAtIndex") ? row : column);
        return true;
    }
    if (CALLED("GetRowDescription") || CALLED("GetColumnDescription")) {
        const reads_node* head = CALLED("GetRowDescription") ? NULL : reads_in(tree, node, 0, row);
        put_text(to, head == NULL ? "" : head->name);
        return true;
    }
    if (CALLED("GetRowExtentAt") || CALLED("GetColumnExtentAt")) {
        put_number(to, 1);
        return true;
    }
    if (CALLED("GetRowHeader") || CALLED("GetColumnHeader")) {
        put_node(own, to, CALLED("GetRowHeader") || row < 0 ? NULL : reads_in(tree, node, 0, row));
        return true;
    }
    if (CALLED("GetSelectedRows") || CALLED("GetSelectedColumns")) {
        int32_t chosen[64];
        const size_t count =
            CALLED("GetSelectedRows") ? chosen_rows(tree, node, chosen, SDL_arraysize(chosen)) : 0;
        DBusMessageIter list;
        bus.message_iter_open_container(to, 'a', "i", &list);
        for (size_t at = 0; at < SDL_min(count, SDL_arraysize(chosen)); at++)
            put_number(&list, chosen[at]);
        bus.message_iter_close_container(to, &list);
        return true;
    }
    if (CALLED("IsRowSelected") || CALLED("IsSelected") || CALLED("IsColumnSelected")) {
        put_bool(to, on && !CALLED("IsColumnSelected"));
        return true;
    }
    if (CALLED("AddRowSelection")) {
        const bool can = line != NULL && reads_line(line);
        if (can && !on)
            ask(self, READER_PRESS, (float)line->element, 0, NULL);
        put_bool(to, can);
        return true;
    }
    if (CALLED("AddColumnSelection") || CALLED("RemoveRowSelection") ||
        CALLED("RemoveColumnSelection")) {
        put_bool(to, false);
        return true;
    }
    if (CALLED("GetRowColumnExtentsAtIndex")) {
        const bool there = row >= 0 && row < rows && columns > 0;
        put_bool(to, there);
        put_number(to, row);
        put_number(to, column);
        put_number(to, 1);
        put_number(to, 1);
        put_bool(to, on);
        return true;
    }
    return false;
}

static bool answer_cell(const reader* self, const reads_node* node, const char* member,
                        DBusMessageIter* to) {
    const reads_spot spot = reads_spot_of(&self->now, node);
    if (CALLED("GetRowColumnSpan")) {
        put_bool(to, spot.table != NULL);
        put_number(to, spot.row);
        put_number(to, spot.column);
        put_number(to, 1);
        put_number(to, 1);
        return true;
    }
    if (CALLED("GetRowHeaderCells") || CALLED("GetColumnHeaderCells")) {
        const reads_node* head = CALLED("GetRowHeaderCells") || spot.table == NULL || spot.row == 0
                                     ? NULL
                                     : reads_in(&self->now, spot.table, 0, spot.column);
        DBusMessageIter list;
        bus.message_iter_open_container(to, 'a', "(so)", &list);
        if (head != NULL)
            put_node(self->system, &list, head);
        bus.message_iter_close_container(to, &list);
        return true;
    }
    return false;
}

static bool answer_accessible(const reader* self, const reads_node* node, const char* member,
                              DBusMessageIter* from, DBusMessageIter* to) {
    const linux_reader* own = self->system;
    const reads_tree* tree = &self->now;
    DBusMessageIter list;
    int32_t index = 0;
    uint32_t number = 75;
    const char* role = node == NULL ? "application" : role_name(node, &number);
    if (CALLED("GetChildAtIndex")) {
        take(from, 'i', &index);
        const reads_node* child =
            index < 0 ? NULL
                      : node == NULL ? (index == 0 ? reads_find(tree, 0) : NULL)
                                     : reads_child(tree, node->element, (size_t)index);
        put_node(own, to, child);
        return true;
    }
    if (CALLED("GetChildren")) {
        bus.message_iter_open_container(to, 'a', "(so)", &list);
        const size_t count = node == NULL ? 1 : reads_children(tree, node->element);
        for (size_t at = 0; at < count; at++) {
            const reads_node* child =
                node == NULL ? reads_find(tree, 0) : reads_child(tree, node->element, at);
            if (child != NULL)
                put_node(own, &list, child);
        }
        bus.message_iter_close_container(to, &list);
        return true;
    }
    if (CALLED("GetIndexInParent")) {
        put_number(to, node == NULL || node->element == 0 ? 0 : (int32_t)reads_index(tree, node));
        return true;
    }
    if (CALLED("GetRelationSet")) {
        bus.message_iter_open_container(to, 'a', "(ua(so))", &list);
        bus.message_iter_close_container(to, &list);
        return true;
    }
    if (CALLED("GetRole")) {
        put_count(to, number);
        return true;
    }
    if (CALLED("GetRoleName") || CALLED("GetLocalizedRoleName")) {
        put_text(to, role);
        return true;
    }
    if (CALLED("GetState")) {
        put_states(to, node == NULL ? (Uint64)1 << 8 | (Uint64)1 << 24 : state_of(self, node));
        return true;
    }
    if (CALLED("GetAttributes")) {
        char at[16], of[16], level[16];
        const char* pairs[14];
        size_t count = 0;
        pairs[count++] = "toolkit";
        pairs[count++] = "Foundation UI";
        if (node != NULL && node->of > 0 && node->at > 0) {
            SDL_snprintf(at, sizeof at, "%d", (int)node->at);
            SDL_snprintf(of, sizeof of, "%d", (int)node->of);
            pairs[count++] = "posinset";
            pairs[count++] = at;
            pairs[count++] = "setsize";
            pairs[count++] = of;
        }
        if (node != NULL && node->reads == READS_SWITCH) {
            pairs[count++] = "xml-roles";
            pairs[count++] = "switch";
        }
        if (node != NULL && node->reads == READS_HEADING) {
            pairs[count++] = "level";
            pairs[count++] = "3";
        }
        if (node != NULL && node->reads == READS_TREE_ITEM) {
            SDL_snprintf(level, sizeof level, "%d", (int)node->low);
            pairs[count++] = "level";
            pairs[count++] = level;
        }
        if (node != NULL && node->reads == READS_STATUS) {
            pairs[count++] = "live";
            pairs[count++] = "polite";
        }
        put_pairs(to, pairs, count);
        return true;
    }
    if (CALLED("GetApplication")) {
        put_object(to, own->name, ROOT);
        return true;
    }
    if (CALLED("GetInterfaces")) {
        const char* names[8];
        const size_t count = interfaces_of(node, names);
        bus.message_iter_open_container(to, 'a', "s", &list);
        for (size_t at = 0; at < count; at++)
            put_text(&list, names[at]);
        bus.message_iter_close_container(to, &list);
        return true;
    }
    return false;
}

static bool set_property(const reader* self, const reads_node* node, const char* property,
                         DBusMessageIter* from) {
    linux_reader* own = self->system;
    DBusMessageIter value;
    if (bus.message_iter_get_arg_type(from) != 'v')
        return false;
    bus.message_iter_recurse(from, &value);
    if (node == NULL && IS("Id"))
        return take(&value, 'i', &own->number);
    double number = 0;
    if (node == NULL || node->reads != READS_SLIDER || !IS("CurrentValue") ||
        !take(&value, 'd', &number))
        return false;
    char words[16];
    SDL_snprintf(words, sizeof words, "%d", (int)SDL_clamp(number, node->low, node->high));
    ask(self, READER_VALUE, (float)node->element, 0, words);
    return true;
}

static bool answer_properties(const reader* self, const reads_node* node, const char* member,
                              DBusMessageIter* from, DBusMessageIter* to) {
    const char *interface = "", *property = "";
    take(from, 's', &interface);
    if (CALLED("GetAll")) {
        DBusMessageIter list, entry;
        bus.message_iter_open_container(to, 'a', "{sv}", &list);
        for (const char* const* name = names_of(interface); *name != NULL; name++) {
            bus.message_iter_open_container(&list, 'e', NULL, &entry);
            put_text(&entry, *name);
            put_property(self, node, *name, &entry);
            bus.message_iter_close_container(&list, &entry);
        }
        bus.message_iter_close_container(to, &list);
        return true;
    }
    take(from, 's', &property);
    if (CALLED("Get"))
        return put_property(self, node, property, to);
    return CALLED("Set") && set_property(self, node, property, from);
}
#undef IS

/* Answers a call. The lock is held. */
static void answer(const reader* self, DBusMessage* message) {
    const linux_reader* own = self->system;
    const char* path = bus.message_get_path(message);
    const char* interface = bus.message_get_interface(message);
    const char* member = bus.message_get_member(message);
    const reads_node* node = NULL;
    bool there = path != NULL && SDL_strncmp(path, PATH, sizeof PATH - 1) == 0, done = false;
    if (there && SDL_strcmp(path, ROOT) != 0) {
        const char* name = path + sizeof PATH - 1;
        node = reads_find(&self->now, SDL_strcmp(name, "window") == 0 ? 0 : SDL_atoi(name));
        there = node != NULL;
    }
    DBusMessage* reply = bus.message_new_method_return(message);
    DBusMessageIter from, to;
    bus.message_iter_init(message, &from);
    bus.message_iter_init_append(reply, &to);
    if (interface == NULL)
        interface = A11Y "Accessible";
    if (there && SDL_strcmp(interface, "org.freedesktop.DBus.Properties") == 0)
        done = answer_properties(self, node, member, &from, &to);
    else if (there && SDL_strcmp(interface, A11Y "Accessible") == 0)
        done = answer_accessible(self, node, member, &from, &to);
    else if (SDL_strcmp(interface, A11Y "Cache") == 0 && CALLED("GetItems")) {
        /* A client that finds nothing here asks each object. */
        DBusMessageIter list;
        bus.message_iter_open_container(&to, 'a', "((so)(so)(so)iiassusau)", &list);
        bus.message_iter_close_container(&to, &list);
        done = true;
    } else if (node != NULL && SDL_strcmp(interface, A11Y "Component") == 0)
        done = answer_component(self, node, member, &from, &to);
    else if (node != NULL && reads_can_press(node) && SDL_strcmp(interface, A11Y "Action") == 0)
        done = answer_action(self, node, member, &from, &to);
    else if (node != NULL && reads_writes(node->reads) &&
             SDL_strcmp(interface, A11Y "Text") == 0)
        done = answer_text(self, node, member, &from, &to);
    else if (node != NULL && reads_writes(node->reads) &&
             SDL_strcmp(interface, A11Y "EditableText") == 0)
        done = answer_editable(self, node, member, &from, &to);
    else if (node != NULL && node->reads == READS_TABLE &&
             SDL_strcmp(interface, A11Y "Table") == 0)
        done = answer_table(self, node, member, &from, &to);
    else if (node != NULL && is_cell(node) && SDL_strcmp(interface, A11Y "TableCell") == 0)
        done = answer_cell(self, node, member, &to);
    else if (there && node == NULL && SDL_strcmp(interface, A11Y "Application") == 0 &&
             CALLED("GetLocale")) {
        put_text(&to, "");
        done = true;
    } else if (SDL_strcmp(interface, "org.freedesktop.DBus.Peer") == 0 && CALLED("Ping")) {
        done = true;
    }
    if (!done) {
        bus.message_unref(reply);
        reply = bus.message_new_error(message,
                                      there ? "org.freedesktop.DBus.Error.UnknownMethod"
                                            : "org.freedesktop.DBus.Error.UnknownObject",
                                      "The window has nothing with this name.");
    }
    if (reply != NULL && !bus.message_get_no_reply(message))
        bus.connection_send(own->link, reply, NULL);
    if (reply != NULL)
        bus.message_unref(reply);
}
#undef CALLED

static void send_note(const linux_reader* own, const note* one) {
    char path[64];
    node_path(one->element, path);
    DBusMessage* message = bus.message_new_signal(path, one->interface, one->member);
    if (message == NULL)
        return;
    DBusMessageIter to, value, list;
    bus.message_iter_init_append(message, &to);
    put_text(&to, one->detail);
    put_number(&to, one->first);
    put_number(&to, one->second);
    if (one->has_child) {
        char child[64];
        node_path(one->number, child);
        bus.message_iter_open_container(&to, 'v', "(so)", &value);
        put_object(&value, own->name, child);
    } else if (one->text != NULL) {
        bus.message_iter_open_container(&to, 'v', "s", &value);
        put_text(&value, one->text);
    } else {
        bus.message_iter_open_container(&to, 'v', "i", &value);
        put_number(&value, one->number);
    }
    bus.message_iter_close_container(&to, &value);
    bus.message_iter_open_container(&to, 'a', "{sv}", &list);
    bus.message_iter_close_container(&to, &list);
    bus.connection_send(own->link, message, NULL);
    bus.message_unref(message);
}

static void wake(linux_reader* own) {
    const char one = 0;
    /* A full pipe wakes the thread too. */
    if (write(own->wake[1], &one, 1) < 0)
        return;
}

/* Keeps something for the thread to send. The lock is held. */
static void tell(linux_reader* own, note one) {
    note* kept = SDL_malloc(sizeof *kept);
    if (kept == NULL) {
        SDL_free(one.text);
        return;
    }
    *kept = one;
    kept->next = NULL;
    if (own->last == NULL)
        own->first = kept;
    else
        own->last->next = kept;
    own->last = kept;
}

static void tell_state(linux_reader* own, int32_t element, const char* state, bool on) {
    tell(own, (note){.element = element,
                     .interface = A11Y "Event.Object",
                     .member = "StateChanged",
                     .detail = state,
                     .first = on});
}

/* The part of a text that is not the same in another one. */
static void tell_text(linux_reader* own, const reads_node* before, const reads_node* now) {
    const char *a = before->value, *b = now->value;
    size_t from = 0, end_a = SDL_strlen(a), end_b = SDL_strlen(b);
    while (a[from] != 0 && a[from] == b[from])
        from++;
    while (from > 0 && ((a[from] & 0xC0) == 0x80 || (b[from] & 0xC0) == 0x80))
        from--;
    while (end_a > from && end_b > from && a[end_a - 1] == b[end_b - 1]) {
        end_a--;
        end_b--;
    }
    while ((a[end_a] & 0xC0) == 0x80 || (b[end_b] & 0xC0) == 0x80) {
        end_a += a[end_a] != 0;
        end_b += b[end_b] != 0;
    }
    const struct {
        const char *text, *detail;
        size_t end;
    } sides[] = {{a, "delete", end_a}, {b, "insert", end_b}};
    for (size_t side = 0; side < 2; side++) {
        if (sides[side].end <= from)
            continue;
        char* words = piece_of(sides[side].text, from, sides[side].end);
        tell(own, (note){.element = now->element,
                         .interface = A11Y "Event.Object",
                         .member = "TextChanged",
                         .detail = sides[side].detail,
                         .first = letters_of(b, from),
                         .second = words == NULL ? 0 : letters_of(words, SDL_strlen(words)),
                         .text = words == NULL ? SDL_strdup("") : words});
    }
}

static void tell_children(linux_reader* own, const reads_tree* tree, const reads_tree* other,
                          const char* detail) {
    for (size_t at = 0; at < tree->count; at++) {
        const reads_node* node = &tree->nodes[at];
        /* What is in something that came or went goes with it. */
        if (node->element == 0 || reads_find(other, node->element) != NULL ||
            reads_find(other, node->parent) == NULL)
            continue;
        tell(own, (note){.element = node->parent,
                         .interface = A11Y "Event.Object",
                         .member = "ChildrenChanged",
                         .detail = detail,
                         .first = (int32_t)reads_index(tree, node),
                         .number = node->element,
                         .has_child = true});
    }
}

void reader_system_changed(reader* self, const reads_tree* before) {
    linux_reader* own = self->system;
    const reads_tree* now = &self->now;
    const int32_t field = now->field;
    SDL_LockMutex(self->lock);
    tell_children(own, before, now, "remove");
    tell_children(own, now, before, "add");
    for (size_t at = 0; at < now->count; at++) {
        const reads_node* node = &now->nodes[at];
        const reads_node* old = reads_find(before, node->element);
        const bool speaks = node->reads == READS_STATUS && node->name[0] != 0 && before->count != 0;
        if (speaks && (old == NULL || SDL_strcmp(old->name, node->name) != 0))
            tell(own, (note){.element = node->element,
                             .interface = A11Y "Event.Object",
                             .member = "Announcement",
                             .detail = "",
                             .first = 1,
                             .text = SDL_strdup(node->name)});
        const uint32_t changed = old == NULL ? node->flags & READS_FOCUSED : old->flags ^ node->flags;
        const bool on = (node->flags & READS_ON) != 0;
        if (old != NULL && SDL_strcmp(old->name, node->name) != 0)
            tell(own, (note){.element = node->element,
                             .interface = A11Y "Event.Object",
                             .member = "PropertyChange",
                             .detail = "accessible-name",
                             .text = SDL_strdup(node->name)});
        if (old != NULL && has_value(node) && old->now != node->now)
            tell(own, (note){.element = node->element,
                             .interface = A11Y "Event.Object",
                             .member = "PropertyChange",
                             .detail = "accessible-value",
                             .number = node->now});
        if (old != NULL && reads_writes(node->reads) && SDL_strcmp(old->value, node->value) != 0)
            tell_text(own, old, node);
        if ((changed & READS_ON) != 0) {
            if (reads_opens(node))
                tell_state(own, node->element, "expanded", on);
            else if (node->reads == READS_TAB || reads_line(node))
                tell_state(own, node->element, "selected", on);
            else
                tell_state(own, node->element, "checked", on);
        }
        if (old != NULL && node->reads == READS_TREE_ITEM && old->now != node->now)
            tell_state(own, node->element, "selected", reads_chosen(node));
        if ((changed & READS_WRONG) != 0)
            tell_state(own, node->element, "invalid-entry", (node->flags & READS_WRONG) != 0);
        if ((changed & READS_FOCUSED) != 0)
            tell_state(own, node->element, "focused", (node->flags & READS_FOCUSED) != 0);
    }
    if (field != 0 && field == before->field) {
        const reads_node* node = reads_find(now, field);
        const bool chose = before->caret != before->anchor || now->caret != now->anchor;
        const bool moved = before->caret != now->caret, turned = before->anchor != now->anchor;
        if (node != NULL && moved)
            tell(own, (note){.element = field,
                             .interface = A11Y "Event.Object",
                             .member = "TextCaretMoved",
                             .detail = "",
                             .first = letters_of(node->value, now->caret)});
        if (node != NULL && chose && (moved || turned))
            tell(own, (note){.element = field,
                             .interface = A11Y "Event.Object",
                             .member = "TextSelectionChanged",
                             .detail = ""});
    }
    const bool tells = own->first != NULL;
    SDL_UnlockMutex(self->lock);
    if (tells)
        wake(own);
}

void reader_system_active(reader* self, bool active) {
    linux_reader* own = self->system;
    SDL_LockMutex(self->lock);
    if (SDL_GetAtomicInt(&own->listens) != 0) {
        tell(own, (note){.interface = A11Y "Event.Window",
                         .member = active ? "Activate" : "Deactivate",
                         .detail = "",
                         .text = SDL_strdup(self->title)});
        tell_state(own, 0, "active", active);
    }
    SDL_UnlockMutex(self->lock);
    wake(own);
}

/* Reads a property of the bus, and returns its answer. */
static DBusMessage* property_of(DBusConnection* link, const char* interface, const char* property) {
    DBusMessage* call = bus.message_new_method_call("org.a11y.Bus", "/org/a11y/bus",
                                                    "org.freedesktop.DBus.Properties", "Get");
    if (call == NULL)
        return NULL;
    DBusMessageIter to;
    bus.message_iter_init_append(call, &to);
    put_text(&to, interface);
    put_text(&to, property);
    DBusMessage* reply = bus.connection_send_with_reply_and_block(link, call, 5000, NULL);
    bus.message_unref(call);
    return reply;
}

static bool wanted(DBusConnection* link) {
    DBusMessage* reply = property_of(link, "org.a11y.Status", "IsEnabled");
    DBusMessageIter from, value;
    dbus_bool on = 0;
    if (reply == NULL)
        return false;
    if (bus.message_iter_init(reply, &from) && bus.message_iter_get_arg_type(&from) == 'v') {
        bus.message_iter_recurse(&from, &value);
        take(&value, 'b', &on);
    }
    bus.message_unref(reply);
    return on != 0;
}

/* Goes on the bus of the screen readers, and tells the registry about the program. */
static bool join(reader* self) {
    linux_reader* own = self->system;
    DBusMessageIter from, to, pair;
    char* address = NULL;
    const char *words = NULL, *path = NULL;
    const char* given = SDL_getenv("AT_SPI_BUS_ADDRESS");
    if (given != NULL && given[0] != 0) {
        address = SDL_strdup(given);
    } else {
        DBusMessage* call = bus.message_new_method_call("org.a11y.Bus", "/org/a11y/bus",
                                                        "org.a11y.Bus", "GetAddress");
        DBusMessage* reply =
            call == NULL ? NULL
                         : bus.connection_send_with_reply_and_block(own->session, call, 5000, NULL);
        if (call != NULL)
            bus.message_unref(call);
        if (reply == NULL)
            return false;
        if (bus.message_iter_init(reply, &from) && take(&from, 's', &words))
            address = SDL_strdup(words);
        bus.message_unref(reply);
    }
    if (address == NULL)
        return false;
    own->link = bus.connection_open_private(address, NULL);
    SDL_free(address);
    if (own->link == NULL)
        return false;
    bus.connection_set_exit_on_disconnect(own->link, 0);
    if (!bus.bus_register(own->link, NULL))
        return false;
    SDL_strlcpy(own->name, bus.bus_get_unique_name(own->link), sizeof own->name);
    DBusMessage* call = bus.message_new_method_call(A11Y "Registry", ROOT, A11Y "Socket", "Embed");
    if (call == NULL)
        return false;
    bus.message_iter_init_append(call, &to);
    put_object(&to, own->name, ROOT);
    /* The registry can ask for the name of the program before it answers, and that waits until then. */
    DBusMessage* reply = bus.connection_send_with_reply_and_block(own->link, call, 5000, NULL);
    bus.message_unref(call);
    if (reply == NULL)
        return false;
    if (bus.message_iter_init(reply, &from) && bus.message_iter_get_arg_type(&from) == 'r') {
        bus.message_iter_recurse(&from, &pair);
        if (take(&pair, 's', &words) && take(&pair, 'o', &path)) {
            SDL_strlcpy(own->desktop, words, sizeof own->desktop);
            SDL_strlcpy(own->desktop_path, path, sizeof own->desktop_path);
        }
    }
    bus.message_unref(reply);
    return true;
}

static void part(DBusConnection** link) {
    if (*link == NULL)
        return;
    bus.connection_close(*link);
    bus.connection_unref(*link);
    *link = NULL;
}

static void drop_notes(linux_reader* own) {
    while (own->first != NULL) {
        note* one = own->first;
        own->first = one->next;
        SDL_free(one->text);
        SDL_free(one);
    }
    own->last = NULL;
}

/* Joins or leaves the bus when a screen reader starts or ends. */
static void follow(reader* self) {
    linux_reader* own = self->system;
    const bool on = wanted(own->session);
    if (on == (own->link != NULL))
        return;
    if (on && join(self)) {
        SDL_SetAtomicInt(&own->listens, 1);
        reader_ask(self, READER_CAME, 0, 0, NULL);
        SDL_LockMutex(self->lock);
        if (self->active) {
            tell(own, (note){.interface = A11Y "Event.Window",
                             .member = "Activate",
                             .detail = "",
                             .text = SDL_strdup(self->title)});
        }
        SDL_UnlockMutex(self->lock);
        return;
    }
    SDL_SetAtomicInt(&own->listens, 0);
    part(&own->link);
}

static int SDLCALL work(void* data) {
    reader* self = data;
    linux_reader* own = self->system;
    own->session = bus.bus_get_private(BUS_SESSION, NULL);
    if (own->session == NULL)
        return 0;
    bus.connection_set_exit_on_disconnect(own->session, 0);
    bus.bus_add_match(own->session,
                      "type='signal',interface='org.freedesktop.DBus.Properties',"
                      "member='PropertiesChanged',path='/org/a11y/bus'",
                      NULL);
    follow(self);
    while (SDL_GetAtomicInt(&own->stops) == 0) {
        struct pollfd places[3] = {{.fd = own->wake[0], .events = POLLIN},
                                   {.fd = -1, .events = POLLIN},
                                   {.fd = -1, .events = POLLIN}};
        DBusMessage* message = NULL;
        bool changed = false;
        /* Everything that has come is answered before the thread waits again. */
        bus.connection_read_write(own->session, 0);
        while ((message = bus.connection_pop_message(own->session)) != NULL) {
            changed = changed || bus.message_get_type(message) == SIGNAL;
            bus.message_unref(message);
        }
        if (!bus.connection_get_is_connected(own->session))
            break;
        if (changed)
            follow(self);
        if (own->link != NULL) {
            bus.connection_read_write(own->link, 0);
            while ((message = bus.connection_pop_message(own->link)) != NULL) {
                if (bus.message_get_type(message) == CALL) {
                    SDL_LockMutex(self->lock);
                    answer(self, message);
                    SDL_UnlockMutex(self->lock);
                }
                bus.message_unref(message);
            }
            SDL_LockMutex(self->lock);
            for (const note* one = own->first; one != NULL; one = one->next)
                send_note(own, one);
            drop_notes(own);
            SDL_UnlockMutex(self->lock);
            bus.connection_flush(own->link);
            if (!bus.connection_get_is_connected(own->link)) {
                SDL_SetAtomicInt(&own->listens, 0);
                part(&own->link);
            } else {
                bus.connection_get_unix_fd(own->link, &places[2].fd);
            }
        }
        bus.connection_get_unix_fd(own->session, &places[1].fd);
        poll(places, 3, -1);
        char room[64];
        while (read(own->wake[0], room, sizeof room) > 0) {
        }
    }
    SDL_SetAtomicInt(&own->listens, 0);
    part(&own->link);
    part(&own->session);
    return 0;
}

void* reader_system_open(reader* self) {
    if (SDL_getenv("DBUS_SESSION_BUS_ADDRESS") == NULL && SDL_getenv("XDG_RUNTIME_DIR") == NULL)
        return NULL;
    if (!bus_load())
        return NULL;
    linux_reader* own = SDL_calloc(1, sizeof *own);
    if (own == NULL)
        return NULL;
    if (pipe(own->wake) != 0) {
        SDL_free(own);
        return NULL;
    }
    for (size_t side = 0; side < 2; side++) {
        fcntl(own->wake[side], F_SETFL, O_NONBLOCK);
        fcntl(own->wake[side], F_SETFD, FD_CLOEXEC);
    }
    self->system = own;
    own->thread = SDL_CreateThread(work, "screen reader", self);
    if (own->thread == NULL) {
        reader_system_close(self);
        return NULL;
    }
    return own;
}

void reader_system_close(reader* self) {
    linux_reader* own = self->system;
    if (own->thread != NULL) {
        SDL_SetAtomicInt(&own->stops, 1);
        wake(own);
        SDL_WaitThread(own->thread, NULL);
    }
    close(own->wake[0]);
    close(own->wake[1]);
    drop_notes(own);
    SDL_free(own);
    self->system = NULL;
}

bool reader_system_listens(reader* self) {
    linux_reader* own = self->system;
    return SDL_GetAtomicInt(&own->listens) != 0;
}

#endif
