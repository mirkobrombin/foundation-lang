/* VoiceOver and the other clients of macOS, through the accessibility of AppKit: the view of the window
   has one object for each component. The objects are made with the functions of Objective-C that
   AppKit has already brought, and only when a client asks the view for the first time. */
#include "reader.h"

#if defined(__APPLE__)

typedef struct objc_object* id;
typedef struct objc_class* class;
typedef struct objc_selector* selector;
typedef void (*method)(void);
typedef struct {
    double x, y;
} point;
typedef struct {
    double x, y, width, height;
} place;
typedef struct {
    unsigned long at, count;
} span;
typedef signed char boolean;

#define OBJC_CALLS(X)                                                                              \
    X(void, objc_msgSend, (void))                                                                  \
    X(selector, sel_registerName, (const char*))                                                   \
    X(class, objc_getClass, (const char*))                                                         \
    X(class, objc_allocateClassPair, (class, const char*, size_t))                                 \
    X(void, objc_registerClassPair, (class))                                                       \
    X(boolean, class_addMethod, (class, selector, method, const char*))                            \
    X(class, object_getClass, (id))                                                                \
    X(class, object_setClass, (id, class))                                                         \
    X(void*, objc_autoreleasePoolPush, (void))                                                     \
    X(void, objc_autoreleasePoolPop, (void*))                                                      \
    X(void, NSAccessibilityPostNotification, (id, id))                                             \
    X(void, NSAccessibilityPostNotificationWithUserInfo, (id, id, id))

static struct {
#define X(result, name, arguments) result(*name) arguments;
    OBJC_CALLS(X)
#undef X
} calls;

static bool calls_load(void) {
    static bool asked, found;
    if (asked)
        return found;
    asked = true;
    SDL_SharedObject* kit = SDL_LoadObject("/System/Library/Frameworks/AppKit.framework/AppKit");
    SDL_SharedObject* objc = SDL_LoadObject("/usr/lib/libobjc.A.dylib");
    if (kit == NULL || objc == NULL)
        return false;
    found = true;
#define X(result, name, arguments)                                                                 \
    calls.name = (result(*) arguments)SDL_LoadFunction(#name[0] == 'N' ? kit : objc, #name);       \
    found = found && calls.name != NULL;
    OBJC_CALLS(X)
#undef X
    return found;
}

/* A message has the types of its method, because the calls of the processor depend on them. */
#define SEND(result, ...) ((result(*)(id, __VA_ARGS__))calls.objc_msgSend)
#define NAMED(name) calls.sel_registerName(name)

static id text_new(const char* text, size_t size) {
    id made = SEND(id, selector)((id)calls.objc_getClass("NSString"), NAMED("alloc"));
    made = SEND(id, selector, const void*, unsigned long, unsigned long)(
        made, NAMED("initWithBytes:length:encoding:"), text, size, 4);
    return SEND(id, selector)(made, NAMED("autorelease"));
}

static id words(const char* text) {
    return text_new(text, SDL_strlen(text));
}

static id number_new(double value) {
    return SEND(id, selector, double)((id)calls.objc_getClass("NSNumber"),
                                      NAMED("numberWithDouble:"), value);
}

static id bool_new(bool on) {
    return SEND(id, selector, boolean)((id)calls.objc_getClass("NSNumber"),
                                       NAMED("numberWithBool:"), on);
}

static id list_new(void) {
    return SEND(id, selector)((id)calls.objc_getClass("NSMutableArray"), NAMED("array"));
}

static void list_add(id list, id one) {
    SEND(void, selector, id)(list, NAMED("addObject:"), one);
}

typedef struct mac_reader {
    id window, view;
    class before;
    bool listens;
    /* The object of each component, as long as it is there. */
    struct mac_element {
        id object;
        int32_t number;
    }* elements;
    size_t count, room;
} mac_reader;

/* Everything here is in the thread of the window. An object that lives longer than its component, or
   than its window, finds nothing. */
static reader* readers[16];

static reader* reader_of(id object, int32_t* number) {
    for (size_t one = 0; one < SDL_arraysize(readers); one++) {
        const mac_reader* own = readers[one] == NULL ? NULL : readers[one]->system;
        if (own != NULL && own->view == object) {
            *number = 0;
            return readers[one];
        }
        for (size_t at = 0; own != NULL && at < own->count; at++)
            if (own->elements[at].object == object) {
                *number = own->elements[at].number;
                return readers[one];
            }
    }
    return NULL;
}

static const reads_node* node_of(id object, reader** window) {
    int32_t number = 0;
    *window = reader_of(object, &number);
    return *window == NULL ? NULL : reads_find(&(*window)->now, number);
}

#define NODE                                                                                       \
    reader* window = NULL;                                                                         \
    const reads_node* node = node_of(self, &window);                                               \
    (void)name

static id object_of(reader* window, int32_t number) {
    mac_reader* own = window->system;
    if (number == 0)
        return own->view;
    for (size_t at = 0; at < own->count; at++)
        if (own->elements[at].number == number)
            return own->elements[at].object;
    if (own->count == own->room) {
        const size_t more = own->room * 2 + 32;
        struct mac_element* larger = SDL_realloc(own->elements, more * sizeof *larger);
        if (larger == NULL)
            return NULL;
        own->elements = larger;
        own->room = more;
    }
    const id made =
        SEND(id, selector)((id)calls.objc_getClass("FoundationReaderElement"), NAMED("new"));
    if (made != NULL)
        own->elements[own->count++] = (struct mac_element){made, number};
    return made;
}

static const char* role_of(const reads_node* node) {
    static const char* const roles[READS_COUNT] = {
        [READS_WINDOW] = "AXGroup",       [READS_GROUP] = "AXGroup",
        [READS_HEADING] = "AXHeading",    [READS_TEXT] = "AXStaticText",
        [READS_STATUS] = "AXStaticText",  [READS_BUTTON] = "AXButton",
        [READS_MENU_BUTTON] = "AXPopUpButton", [READS_SWITCH] = "AXCheckBox",
        [READS_CHECK] = "AXCheckBox",     [READS_SLIDER] = "AXSlider",
        [READS_FIELD] = "AXTextField",    [READS_WRITING] = "AXTextArea",
        [READS_CHOICES] = "AXRadioGroup", [READS_RADIO] = "AXRadioButton",
        [READS_TABS] = "AXTabGroup",      [READS_TAB] = "AXRadioButton",
        [READS_PAGE] = "AXGroup",         [READS_MENU] = "AXMenu",
        [READS_COMMAND] = "AXMenuItem",   [READS_DIALOG] = "AXGroup",
        [READS_PROGRESS] = "AXProgressIndicator", [READS_TABLE] = "AXTable",
        [READS_ROW] = "AXRow",            [READS_HEAD] = "AXCell",
        [READS_CELL] = "AXCell",          [READS_ITEM] = "AXButton",
        [READS_TOGGLE] = "AXCheckBox",    [READS_LIST] = "AXList",
        [READS_LIST_ITEM] = "AXStaticText", [READS_TREE] = "AXOutline",
        [READS_TREE_ITEM] = "AXRow",
    };
    return roles[node->reads];
}

static const char* part_of(const reads_node* node) {
    switch (node->reads) {
    case READS_SWITCH:
        return "AXSwitch";
    case READS_TOGGLE:
        return "AXToggle";
    case READS_TAB:
        return "AXTabButton";
    case READS_DIALOG:
        return "AXApplicationDialog";
    case READS_STATUS:
        return "AXApplicationStatus";
    case READS_ROW:
        return "AXTableRow";
    case READS_TREE_ITEM:
        return "AXOutlineRow";
    default:
        return NULL;
    }
}

static bool is_text(const reads_node* node) {
    return node->reads == READS_TEXT || node->reads == READS_STATUS || node->reads == READS_CELL ||
           node->reads == READS_LIST_ITEM;
}

static bool has_state(const reads_node* node) {
    return node->reads == READS_SWITCH || node->reads == READS_CHECK ||
           node->reads == READS_TOGGLE || node->reads == READS_RADIO || node->reads == READS_TAB;
}

static bool has_number(const reads_node* node) {
    return node->reads == READS_SLIDER || node->reads == READS_PROGRESS;
}

static boolean element_is(id self, selector name) {
    NODE;
    return node != NULL;
}

static boolean element_enabled(id self, selector name) {
    (void)self;
    (void)name;
    return true;
}

static id element_role(id self, selector name) {
    NODE;
    return words(node == NULL ? "AXUnknown" : role_of(node));
}

static id element_part(id self, selector name) {
    NODE;
    const char* part = node == NULL ? NULL : part_of(node);
    return part == NULL ? NULL : words(part);
}

static id element_label(id self, selector name) {
    NODE;
    /* A text is its own value, and a second name would be read twice. */
    return node == NULL || is_text(node) ? NULL : words(node->name);
}

static id element_help(id self, selector name) {
    NODE;
    return node == NULL || node->help == NULL ? NULL : words(node->help);
}

static id element_value(id self, selector name) {
    NODE;
    if (node == NULL)
        return NULL;
    if (reads_writes(node->reads))
        return words(node->value);
    if (node->reads == READS_LIST_ITEM && node->value[0] != 0) {
        char* both = NULL;
        SDL_asprintf(&both, "%s, %s", node->name, node->value);
        const id value = words(both == NULL ? node->name : both);
        SDL_free(both);
        return value;
    }
    if (is_text(node))
        return words(node->name);
    if (has_state(node))
        return bool_new((node->flags & READS_ON) != 0);
    if (has_number(node))
        return number_new(node->now);
    if (node->reads == READS_HEADING)
        return number_new(3);
    return node->value[0] == 0 ? NULL : words(node->value);
}

static id element_low(id self, selector name) {
    NODE;
    return node == NULL || !has_number(node) ? NULL : number_new(node->low);
}

static id element_high(id self, selector name) {
    NODE;
    return node == NULL || !has_number(node) ? NULL : number_new(node->high);
}

static void ask(reader* window, const reads_node* node, enum reader_ask kind, const char* text) {
    if (node != NULL && (node->flags & READS_ACTIVE) != 0)
        reader_ask(window, kind, (float)node->element, 0, text);
}

static void element_write(id self, selector name, id value) {
    NODE;
    if (value == NULL || node == NULL)
        return;
    /* A number and a text both say what they are in words. */
    const id text = SEND(id, selector)(value, NAMED("description"));
    const char* bytes = SEND(const char*, selector)(text, NAMED("UTF8String"));
    if (bytes != NULL)
        ask(window, node, READER_VALUE, bytes);
}

static boolean element_press(id self, selector name) {
    NODE;
    if (node == NULL || !reads_can_press(node))
        return false;
    ask(window, node, READER_PRESS, NULL);
    return true;
}

static boolean element_step(id self, int by) {
    reader* window = NULL;
    const reads_node* node = node_of(self, &window);
    char text[16];
    if (node == NULL || node->reads != READS_SLIDER)
        return false;
    SDL_snprintf(text, sizeof text, "%d", (int)SDL_clamp(node->now + by, node->low, node->high));
    ask(window, node, READER_VALUE, text);
    return true;
}

static boolean element_more(id self, selector name) {
    (void)name;
    return element_step(self, 1);
}

static boolean element_less(id self, selector name) {
    (void)name;
    return element_step(self, -1);
}

static boolean element_focused(id self, selector name) {
    NODE;
    return node != NULL && (node->flags & READS_FOCUSED) != 0;
}

static void element_focus(id self, selector name, boolean on) {
    NODE;
    if (on)
        ask(window, node, READER_FOCUS, NULL);
}

static boolean element_expanded(id self, selector name) {
    NODE;
    return node != NULL && reads_opens(node) && (node->flags & READS_ON) != 0;
}

static boolean element_chosen_line(id self, selector name) {
    NODE;
    return node != NULL && reads_line(node) && reads_chosen(node);
}

/* A line of a tree is at least at the first level, and that is 0 here. */
static long element_level(id self, selector name) {
    NODE;
    return node == NULL || node->reads != READS_TREE_ITEM ? 0 : node->low - 1;
}

/* The place among all the lines, also those that are not drawn. */
static long element_index(id self, selector name) {
    NODE;
    if (node == NULL)
        return 0;
    if (node->reads == READS_ROW)
        return reads_spot_of(&window->now, node).row;
    return node->at > 0 ? node->at - 1 : 0;
}

static long table_size(id self, bool rows) {
    reader* window = NULL;
    const reads_node* node = node_of(self, &window);
    int32_t down = 0, across = 0;
    if (node == NULL)
        return 0;
    if (node->reads != READS_TABLE)
        return rows ? node->of : 1;
    reads_size(&window->now, node, &down, &across);
    return rows ? down : across;
}

static long element_rows_count(id self, selector name) {
    (void)name;
    return table_size(self, true);
}

static long element_columns_count(id self, selector name) {
    (void)name;
    return table_size(self, false);
}

static span element_row_part(id self, selector name) {
    NODE;
    return (span){node == NULL ? 0 : (unsigned long)reads_spot_of(&window->now, node).row, 1};
}

static span element_column_part(id self, selector name) {
    NODE;
    return (span){node == NULL ? 0 : (unsigned long)reads_spot_of(&window->now, node).column, 1};
}

static boolean element_modal(id self, selector name) {
    NODE;
    return node != NULL && node->reads == READS_DIALOG;
}

/* The place on the screen, where up is more. */
static place element_place(id self, selector name) {
    NODE;
    int width = 0, height = 0;
    if (node == NULL)
        return (place){0, 0, 0, 0};
    const mac_reader* own = window->system;
    SDL_GetWindowSize(window->window, &width, &height);
    const point corner = SEND(point, selector, point)(
        own->window, NAMED("convertPointToScreen:"),
        (point){node->x, (double)height - node->y - node->height});
    return (place){corner.x, corner.y, node->width, node->height};
}

static id children_of(reader* window, int32_t number) {
    id list = list_new();
    const size_t count = reads_children(&window->now, number);
    for (size_t at = 0; at < count; at++) {
        const id one = object_of(window, reads_child(&window->now, number, at)->element);
        if (one != NULL)
            list_add(list, one);
    }
    return list;
}

static id element_children(id self, selector name) {
    NODE;
    return node == NULL ? list_new() : children_of(window, node->element);
}

/* The lines of a table or a tree that are drawn, or only those that are chosen. */
static id lines_of(id self, bool chosen) {
    reader* window = NULL;
    const reads_node* node = node_of(self, &window);
    id list = list_new();
    for (size_t at = 0; node != NULL && at < window->now.count; at++) {
        const reads_node* one = &window->now.nodes[at];
        const bool line = one->reads == READS_ROW || one->reads == READS_TREE_ITEM ||
                          one->reads == READS_LIST_ITEM;
        if (one->parent != node->element || !line ||
            (chosen && !(reads_line(one) && reads_chosen(one))))
            continue;
        const id object = object_of(window, one->element);
        if (object != NULL)
            list_add(list, object);
    }
    return list;
}

static id element_rows(id self, selector name) {
    (void)name;
    return lines_of(self, false);
}

static id element_chosen_rows(id self, selector name) {
    (void)name;
    return lines_of(self, true);
}

static id element_heads(id self, selector name) {
    NODE;
    const reads_spot spot = {0};
    const reads_spot at = node == NULL ? spot : reads_spot_of(&window->now, node);
    const reads_node* head =
        at.table == NULL || at.row == 0 ? NULL : reads_in(&window->now, at.table, 0, at.column);
    id list = list_new();
    if (node != NULL && node->reads == READS_TABLE) {
        const reads_node* row = reads_in(&window->now, node, 0, -1);
        return row == NULL ? list : children_of(window, row->element);
    }
    const id object = head == NULL ? NULL : object_of(window, head->element);
    if (object != NULL)
        list_add(list, object);
    return list;
}

static id element_cell(id self, selector name, long column, long row) {
    NODE;
    const reads_node* cell = node == NULL || node->reads != READS_TABLE || column < 0
                                 ? NULL
                                 : reads_in(&window->now, node, (int32_t)row, (int32_t)column);
    return cell == NULL ? NULL : object_of(window, cell->element);
}

static id element_parent(id self, selector name) {
    NODE;
    return node == NULL ? NULL : object_of(window, node->parent);
}

static id element_window(id self, selector name) {
    NODE;
    return node == NULL ? NULL : ((mac_reader*)window->system)->window;
}

/* The text of a field, in units of 16 bits. */
static size_t units_of(const reads_node* node) {
    return reads_wide(node->value, SDL_strlen(node->value));
}

static id piece(const reads_node* node, span part) {
    const size_t from = reads_narrow(node->value, part.at);
    return text_new(node->value + from, reads_narrow(node->value, part.at + part.count) - from);
}

static span chosen(const reader* window, const reads_node* node) {
    const reads_tree* tree = &window->now;
    if (node == NULL || tree->field != node->element)
        return (span){0, 0};
    const size_t from = reads_wide(node->value, SDL_min(tree->caret, tree->anchor));
    const size_t to = reads_wide(node->value, SDL_max(tree->caret, tree->anchor));
    return (span){from, to - from};
}

static long element_letters(id self, selector name) {
    NODE;
    return node == NULL ? 0 : (long)units_of(node);
}

static id element_chosen_text(id self, selector name) {
    NODE;
    return node == NULL ? NULL : piece(node, chosen(window, node));
}

static span element_chosen(id self, selector name) {
    NODE;
    return chosen(window, node);
}

static void element_choose(id self, selector name, span part) {
    NODE;
    if (node == NULL || !reads_writes(node->reads))
        return;
    if (window->now.field != node->element)
        ask(window, node, READER_FOCUS, NULL);
    reader_ask(window, READER_CHOOSE, (float)reads_narrow(node->value, part.at + part.count),
               (float)reads_narrow(node->value, part.at), NULL);
}

static span element_visible(id self, selector name) {
    NODE;
    return (span){0, node == NULL ? 0 : units_of(node)};
}

static id element_piece(id self, selector name, span part) {
    NODE;
    return node == NULL ? NULL : piece(node, part);
}

static place element_piece_place(id self, selector name, span part) {
    (void)part;
    return element_place(self, name);
}

/* The line of a place, or the part of a line. */
static span line_at(const reader* window, const reads_node* node, long wanted, size_t place,
                    long* line) {
    const size_t size = SDL_strlen(node->value);
    size_t from = 0, to = 0;
    for (*line = 0;; *line += 1) {
        reads_part(&window->now, node, from, UNIT_LINE, &from, &to);
        if (*line == wanted || (wanted < 0 && place < to) || to >= size || to == from)
            break;
        from = to;
    }
    const size_t start = reads_wide(node->value, from);
    return (span){start, reads_wide(node->value, to) - start};
}

static long element_line(id self, selector name, long at) {
    NODE;
    long line = 0;
    if (node != NULL)
        line_at(window, node, -1, reads_narrow(node->value, at < 0 ? 0 : (size_t)at), &line);
    return line;
}

static long element_caret_line(id self, selector name) {
    const span part = element_chosen(self, name);
    return element_line(self, name, (long)part.at);
}

static span element_line_part(id self, selector name, long wanted) {
    NODE;
    long line = 0;
    return node == NULL || wanted < 0 ? (span){0, 0} : line_at(window, node, wanted, 0, &line);
}

static span element_letter_part(id self, selector name, long at) {
    NODE;
    size_t from = 0, to = 0;
    if (node == NULL || at < 0)
        return (span){0, 0};
    reads_part(&window->now, node, reads_narrow(node->value, (size_t)at), UNIT_CHARACTER, &from, &to);
    const size_t start = reads_wide(node->value, from);
    return (span){start, reads_wide(node->value, to) - start};
}

/* Whether a client can use a method, so that a text has no button to press. */
static boolean element_allows(id self, selector name, selector wanted) {
    static const struct {
        const char* name;
        int kind;
    } methods[] = {
        {"accessibilityPerformPress", 0},
        {"accessibilityPerformIncrement", 1},
        {"accessibilityPerformDecrement", 1},
        {"setAccessibilityValue:", 2},
        {"setAccessibilityFocused:", 3},
        {"setAccessibilitySelectedTextRange:", 4},
        {"accessibilitySelectedTextRange", 4},
        {"accessibilitySelectedText", 4},
        {"accessibilityNumberOfCharacters", 4},
        {"accessibilityVisibleCharacterRange", 4},
        {"accessibilityInsertionPointLineNumber", 4},
        {"accessibilityStringForRange:", 4},
        {"accessibilityFrameForRange:", 4},
        {"accessibilityLineForIndex:", 4},
        {"accessibilityRangeForLine:", 4},
        {"accessibilityRangeForIndex:", 4},
        {"accessibilityMinValue", 5},
        {"accessibilityMaxValue", 5},
        {"isAccessibilityExpanded", 6},
        {"isAccessibilityDisclosed", 6},
        {"accessibilityDisclosureLevel", 7},
        {"accessibilityIndex", 8},
        {"isAccessibilitySelected", 9},
        {"accessibilityRows", 10},
        {"accessibilityVisibleRows", 10},
        {"accessibilitySelectedRows", 10},
        {"accessibilityRowCount", 10},
        {"accessibilityColumnCount", 10},
        {"accessibilityCellForColumn:row:", 11},
        {"accessibilityColumnHeaderUIElements", 12},
        {"accessibilityRowIndexRange", 13},
        {"accessibilityColumnIndexRange", 13},
    };
    NODE;
    if (node == NULL)
        return false;
    const bool writes = reads_writes(node->reads), slides = node->reads == READS_SLIDER;
    const bool cell = node->reads == READS_CELL || node->reads == READS_HEAD;
    const bool can[] = {reads_can_press(node), slides, slides || writes,
                        (node->flags & READS_ACTIVE) != 0, writes, has_number(node),
                        reads_opens(node), node->reads == READS_TREE_ITEM,
                        node->reads == READS_TREE_ITEM || node->reads == READS_ROW,
                        reads_line(node), reads_lines(node), node->reads == READS_TABLE,
                        node->reads == READS_TABLE || cell, cell};
    for (size_t at = 0; at < SDL_arraysize(methods); at++)
        if (wanted == NAMED(methods[at].name))
            return can[methods[at].kind];
    return SEND(boolean, selector, selector)((id)calls.object_getClass(self),
                                             NAMED("instancesRespondToSelector:"), wanted);
}

/* A client asks the view for the first time. */
static reader* came(id self) {
    int32_t number = 0;
    reader* window = reader_of(self, &number);
    mac_reader* own = window == NULL ? NULL : window->system;
    if (own != NULL && !own->listens) {
        own->listens = true;
        reader_ask(window, READER_CAME, 0, 0, NULL);
    }
    return window;
}

static id view_children(id self, selector name) {
    (void)name;
    reader* window = came(self);
    return window == NULL ? list_new() : children_of(window, 0);
}

static id focused_of(reader* window) {
    for (size_t at = 0; at < window->now.count; at++)
        if ((window->now.nodes[at].flags & READS_FOCUSED) != 0)
            return object_of(window, window->now.nodes[at].element);
    return NULL;
}

static id view_focused(id self, selector name) {
    (void)name;
    reader* window = came(self);
    const id found = window == NULL ? NULL : focused_of(window);
    return found == NULL ? self : found;
}

static id view_at(id self, selector name, point at) {
    (void)name;
    reader* window = came(self);
    int height = 0;
    if (window == NULL)
        return self;
    const mac_reader* own = window->system;
    const point inside =
        SEND(point, selector, point)(own->window, NAMED("convertPointFromScreen:"), at);
    SDL_GetWindowSize(window->window, NULL, &height);
    const reads_node* node =
        reads_at(&window->now, (float)inside.x, (float)(height - inside.y));
    const id found = node == NULL ? NULL : object_of(window, node->element);
    return found == NULL ? self : found;
}

static boolean view_is(id self, selector name) {
    (void)self;
    (void)name;
    return true;
}

static id view_role(id self, selector name) {
    (void)self;
    (void)name;
    return words("AXGroup");
}

struct mac_method {
    const char* name;
    method call;
    const char* types;
};

#define RECT "{CGRect={CGPoint=dd}{CGSize=dd}}"
#define RANGE "{_NSRange=QQ}"
static void methods_add(class to, const struct mac_method* methods, size_t count) {
    for (size_t at = 0; at < count; at++)
        calls.class_addMethod(to, NAMED(methods[at].name), methods[at].call, methods[at].types);
}

static void element_class(void) {
    static const struct mac_method methods[] = {
        {"isAccessibilityElement", (method)element_is, "c@:"},
        {"isAccessibilityEnabled", (method)element_enabled, "c@:"},
        {"accessibilityRole", (method)element_role, "@@:"},
        {"accessibilitySubrole", (method)element_part, "@@:"},
        {"accessibilityLabel", (method)element_label, "@@:"},
        {"accessibilityHelp", (method)element_help, "@@:"},
        {"accessibilityValue", (method)element_value, "@@:"},
        {"setAccessibilityValue:", (method)element_write, "v@:@"},
        {"accessibilityMinValue", (method)element_low, "@@:"},
        {"accessibilityMaxValue", (method)element_high, "@@:"},
        {"accessibilityPerformPress", (method)element_press, "c@:"},
        {"accessibilityPerformIncrement", (method)element_more, "c@:"},
        {"accessibilityPerformDecrement", (method)element_less, "c@:"},
        {"isAccessibilityFocused", (method)element_focused, "c@:"},
        {"setAccessibilityFocused:", (method)element_focus, "v@:c"},
        {"isAccessibilityExpanded", (method)element_expanded, "c@:"},
        {"isAccessibilityModal", (method)element_modal, "c@:"},
        {"isAccessibilityDisclosed", (method)element_expanded, "c@:"},
        {"accessibilityDisclosureLevel", (method)element_level, "q@:"},
        {"accessibilityIndex", (method)element_index, "q@:"},
        {"isAccessibilitySelected", (method)element_chosen_line, "c@:"},
        {"accessibilityRows", (method)element_rows, "@@:"},
        {"accessibilityVisibleRows", (method)element_rows, "@@:"},
        {"accessibilitySelectedRows", (method)element_chosen_rows, "@@:"},
        {"accessibilityRowCount", (method)element_rows_count, "q@:"},
        {"accessibilityColumnCount", (method)element_columns_count, "q@:"},
        {"accessibilityCellForColumn:row:", (method)element_cell, "@@:qq"},
        {"accessibilityColumnHeaderUIElements", (method)element_heads, "@@:"},
        {"accessibilityRowIndexRange", (method)element_row_part, RANGE "@:"},
        {"accessibilityColumnIndexRange", (method)element_column_part, RANGE "@:"},
        {"accessibilityFrame", (method)element_place, RECT "@:"},
        {"accessibilityChildren", (method)element_children, "@@:"},
        {"accessibilityParent", (method)element_parent, "@@:"},
        {"accessibilityWindow", (method)element_window, "@@:"},
        {"accessibilityTopLevelUIElement", (method)element_window, "@@:"},
        {"accessibilityNumberOfCharacters", (method)element_letters, "q@:"},
        {"accessibilitySelectedText", (method)element_chosen_text, "@@:"},
        {"accessibilitySelectedTextRange", (method)element_chosen, RANGE "@:"},
        {"setAccessibilitySelectedTextRange:", (method)element_choose, "v@:" RANGE},
        {"accessibilityVisibleCharacterRange", (method)element_visible, RANGE "@:"},
        {"accessibilityInsertionPointLineNumber", (method)element_caret_line, "q@:"},
        {"accessibilityStringForRange:", (method)element_piece, "@@:" RANGE},
        {"accessibilityFrameForRange:", (method)element_piece_place, RECT "@:" RANGE},
        {"accessibilityLineForIndex:", (method)element_line, "q@:q"},
        {"accessibilityRangeForLine:", (method)element_line_part, RANGE "@:q"},
        {"accessibilityRangeForIndex:", (method)element_letter_part, RANGE "@:q"},
        {"isAccessibilitySelectorAllowed:", (method)element_allows, "c@::"},
    };
    if (calls.objc_getClass("FoundationReaderElement") != NULL)
        return;
    class made = calls.objc_allocateClassPair(calls.objc_getClass("NSAccessibilityElement"),
                                              "FoundationReaderElement", 0);
    if (made == NULL)
        return;
    methods_add(made, methods, SDL_arraysize(methods));
    calls.objc_registerClassPair(made);
}

/* The view of SDL becomes one of a class that has only these methods more. */
static class view_class(id view) {
    static const struct mac_method methods[] = {
        {"isAccessibilityElement", (method)view_is, "c@:"},
        {"accessibilityRole", (method)view_role, "@@:"},
        {"accessibilityChildren", (method)view_children, "@@:"},
        {"accessibilityFocusedUIElement", (method)view_focused, "@@:"},
        {"accessibilityHitTest:", (method)view_at, "@@:{CGPoint=dd}"},
    };
    class made = calls.objc_getClass("FoundationReaderView");
    if (made != NULL)
        return made;
    made = calls.objc_allocateClassPair(calls.object_getClass(view), "FoundationReaderView", 0);
    if (made == NULL)
        return NULL;
    methods_add(made, methods, SDL_arraysize(methods));
    calls.objc_registerClassPair(made);
    return made;
}

static void tell(id object, const char* what) {
    if (object != NULL)
        calls.NSAccessibilityPostNotification(object, words(what));
}

/* Says a text that the user did not go to. */
static void announce(id window, const char* text) {
    const id info =
        SEND(id, selector)((id)calls.objc_getClass("NSMutableDictionary"), NAMED("dictionary"));
    SEND(void, selector, id, id)(info, NAMED("setObject:forKey:"), words(text),
                                 words("AXAnnouncementKey"));
    SEND(void, selector, id, id)(info, NAMED("setObject:forKey:"), number_new(50),
                                 words("AXPriorityKey"));
    calls.NSAccessibilityPostNotificationWithUserInfo(window, words("AXAnnouncementRequested"),
                                                      info);
}

/* Frees the objects of what is gone. */
static void drop(mac_reader* own, const reads_tree* now) {
    size_t kept = 0;
    for (size_t at = 0; at < own->count; at++) {
        const struct mac_element one = own->elements[at];
        if (now != NULL && reads_find(now, one.number) != NULL) {
            own->elements[kept++] = one;
            continue;
        }
        tell(one.object, "AXUIElementDestroyed");
        SEND(void, selector)(one.object, NAMED("release"));
    }
    own->count = kept;
}

void reader_system_changed(reader* self, const reads_tree* before) {
    mac_reader* own = self->system;
    const reads_tree* now = &self->now;
    void* pool = calls.objc_autoreleasePoolPush();
    bool other = before->count != now->count;
    int32_t here = 0, there = 0;
    for (size_t at = 0; at < before->count; at++)
        if ((before->nodes[at].flags & READS_FOCUSED) != 0)
            there = before->nodes[at].element;
    drop(own, now);
    for (size_t at = 0; at < now->count; at++) {
        const reads_node* node = &now->nodes[at];
        const reads_node* old = reads_find(before, node->element);
        if ((node->flags & READS_FOCUSED) != 0)
            here = node->element;
        other = other || old == NULL;
        const bool named = old == NULL || SDL_strcmp(old->name, node->name) != 0;
        if (named && node->reads == READS_STATUS && node->name[0] != 0 && before->count != 0)
            announce(own->window, node->name);
        if (old == NULL)
            continue;
        if (named && !is_text(node))
            tell(object_of(self, node->element), "AXTitleChanged");
        if (((old->flags ^ node->flags) & READS_ON) != 0 && node->reads == READS_TREE_ITEM)
            tell(object_of(self, node->element),
                 (node->flags & READS_ON) != 0 ? "AXRowExpanded" : "AXRowCollapsed");
        if (reads_line(node) && reads_chosen(old) != reads_chosen(node))
            tell(object_of(self, node->parent), "AXSelectedRowsChanged");
        if ((has_number(node) && old->now != node->now) || SDL_strcmp(old->value, node->value) != 0 ||
            (has_state(node) && ((old->flags ^ node->flags) & READS_ON) != 0))
            tell(object_of(self, node->element), "AXValueChanged");
    }
    if (other)
        tell(own->view, "AXLayoutChanged");
    if (here != there)
        tell(here == 0 ? own->view : object_of(self, here), "AXFocusedUIElementChanged");
    if (now->field != 0 &&
        (now->field != before->field || now->caret != before->caret || now->anchor != before->anchor))
        tell(object_of(self, now->field), "AXSelectedTextChanged");
    calls.objc_autoreleasePoolPop(pool);
}

void reader_system_active(reader* self, bool active) {
    /* AppKit tells about its windows. */
    (void)self;
    (void)active;
}

void* reader_system_open(reader* self) {
    const id window = SDL_GetPointerProperty(SDL_GetWindowProperties(self->window),
                                             SDL_PROP_WINDOW_COCOA_WINDOW_POINTER, NULL);
    size_t free = 0;
    while (free < SDL_arraysize(readers) && readers[free] != NULL)
        free++;
    if (window == NULL || free == SDL_arraysize(readers) || !calls_load())
        return NULL;
    mac_reader* own = SDL_calloc(1, sizeof *own);
    if (own == NULL)
        return NULL;
    own->window = window;
    own->view = SEND(id, selector)(window, NAMED("contentView"));
    element_class();
    const class made = own->view == NULL ? NULL : view_class(own->view);
    if (made == NULL) {
        SDL_free(own);
        return NULL;
    }
    readers[free] = self;
    self->system = own;
    own->before = calls.object_setClass(own->view, made);
    return own;
}

void reader_system_close(reader* self) {
    mac_reader* own = self->system;
    void* pool = calls.objc_autoreleasePoolPush();
    calls.object_setClass(own->view, own->before);
    drop(own, NULL);
    calls.objc_autoreleasePoolPop(pool);
    for (size_t at = 0; at < SDL_arraysize(readers); at++)
        if (readers[at] == self)
            readers[at] = NULL;
    SDL_free(own->elements);
    SDL_free(own);
    self->system = NULL;
}

bool reader_system_listens(reader* self) {
    return ((mac_reader*)self->system)->listens;
}

#endif

typedef int reader_macos;
