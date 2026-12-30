/* The components of a window as a screen reader knows them, for the system of each platform. */
#include "reader.h"

static void tree_clear(reads_tree* tree) {
    for (size_t at = 0; at < tree->count; at++) {
        SDL_free(tree->nodes[at].name);
        SDL_free(tree->nodes[at].value);
        SDL_free(tree->nodes[at].help);
    }
    tree->count = 0;
    for (size_t unit = 0; unit < SDL_arraysize(tree->ends); unit++)
        tree->ends[unit].count = 0;
    tree->field = 0;
    tree->caret = 0;
    tree->anchor = 0;
}

static void tree_free(reads_tree* tree) {
    tree_clear(tree);
    SDL_free(tree->nodes);
    for (size_t unit = 0; unit < SDL_arraysize(tree->ends); unit++)
        SDL_free(tree->ends[unit].items);
    SDL_zerop(tree);
}

static bool grow(void** items, size_t* room, size_t count, size_t size) {
    if (count < *room)
        return true;
    const size_t more = *room * 2 + 32;
    void* larger = SDL_realloc(*items, more * size);
    if (larger == NULL)
        return false;
    *items = larger;
    *room = more;
    return true;
}

reader* reader_open(SDL_Window* window, const char* title) {
    reader* self = SDL_calloc(1, sizeof *self);
    if (self == NULL)
        return NULL;
    self->window = window;
    self->title = SDL_strdup(title);
    self->lock = SDL_CreateMutex();
    self->asks = SDL_RegisterEvents(1);
    if (self->title == NULL || self->lock == NULL || self->asks == 0) {
        reader_close(self);
        return NULL;
    }
    self->system = reader_system_open(self);
    return self;
}

void reader_close(reader* self) {
    if (self == NULL)
        return;
    if (self->system != NULL)
        reader_system_close(self);
    tree_free(&self->now);
    tree_free(&self->next);
    SDL_DestroyMutex(self->lock);
    SDL_free(self->title);
    SDL_free(self);
}

bool reader_listens(reader* self) {
    return self != NULL && self->system != NULL && reader_system_listens(self);
}

void reader_begin(reader* self) {
    tree_clear(&self->next);
}

void reader_add(reader* self, const reads_node* node, const char* name, size_t name_size,
                const char* value, size_t value_size) {
    reads_tree* tree = &self->next;
    if (!grow((void**)&tree->nodes, &tree->room, tree->count, sizeof *tree->nodes))
        return;
    reads_node added = *node;
    added.name = SDL_strndup(name, name_size);
    added.value = SDL_strndup(value, value_size);
    added.help = NULL;
    if (added.name == NULL || added.value == NULL) {
        SDL_free(added.name);
        SDL_free(added.value);
        return;
    }
    tree->nodes[tree->count++] = added;
}

void reader_help(reader* self, const char* help, size_t size) {
    reads_tree* tree = &self->next;
    if (tree->count == 0)
        return;
    reads_node* last = &tree->nodes[tree->count - 1];
    SDL_free(last->help);
    last->help = SDL_strndup(help, size);
}

void reader_break(reader* self, enum reads_unit unit, size_t end) {
    reads_tree* tree = &self->next;
    if (unit > UNIT_LINE || !grow((void**)&tree->ends[unit].items, &tree->ends[unit].room,
                                  tree->ends[unit].count, sizeof end))
        return;
    tree->ends[unit].items[tree->ends[unit].count++] = end;
}

void reader_end(reader* self, int32_t field, size_t caret, size_t anchor) {
    self->next.field = field;
    self->next.caret = caret;
    self->next.anchor = anchor;
    SDL_LockMutex(self->lock);
    reads_tree before = self->now;
    self->now = self->next;
    self->next = before;
    SDL_UnlockMutex(self->lock);
    reader_system_changed(self, &self->next);
}

void reader_active(reader* self, bool active) {
    if (self == NULL || self->active == active)
        return;
    self->active = active;
    if (self->system != NULL)
        reader_system_active(self, active);
}

void reader_ask(reader* self, enum reader_ask kind, float x, float y, const char* text) {
    SDL_Event event = {0};
    float* place = SDL_malloc(2 * sizeof *place);
    if (place == NULL)
        return;
    place[0] = x;
    place[1] = y;
    event.type = self->asks;
    event.user.code = (Sint32)kind;
    event.user.data1 = place;
    event.user.data2 = text == NULL ? NULL : SDL_strdup(text);
    if (!SDL_PushEvent(&event)) {
        SDL_free(place);
        SDL_free(event.user.data2);
    }
}

const reads_node* reads_find(const reads_tree* tree, int32_t element) {
    for (size_t at = 0; at < tree->count; at++)
        if (tree->nodes[at].element == element)
            return &tree->nodes[at];
    return NULL;
}

/* The window is in no other node, and its number is 0 like that of its children's parent. */
static bool within(const reads_node* node, int32_t element) {
    return node->parent == element && node->element != 0;
}

size_t reads_children(const reads_tree* tree, int32_t element) {
    size_t count = 0;
    for (size_t at = 0; at < tree->count; at++)
        count += within(&tree->nodes[at], element);
    return count;
}

const reads_node* reads_child(const reads_tree* tree, int32_t element, size_t index) {
    for (size_t at = 0; at < tree->count; at++)
        if (within(&tree->nodes[at], element) && index-- == 0)
            return &tree->nodes[at];
    return NULL;
}

size_t reads_index(const reads_tree* tree, const reads_node* node) {
    size_t index = 0;
    for (const reads_node* one = tree->nodes; one < node; one++)
        index += within(one, node->parent);
    return index;
}

/* The last node that has a point, because it is in the others and over them. */
const reads_node* reads_at(const reads_tree* tree, float x, float y) {
    const reads_node* found = NULL;
    for (size_t at = 0; at < tree->count; at++) {
        const reads_node* one = &tree->nodes[at];
        if (x >= one->x && y >= one->y && x < one->x + one->width && y < one->y + one->height)
            found = one;
    }
    return found;
}

bool reads_shows(const reads_tree* tree, const reads_node* node) {
    const reads_node* window = reads_find(tree, 0);
    return node == window ||
           (window != NULL && node->height > 0 && node->x < window->width && node->x + node->width > 0 &&
            node->y < window->height && node->y + node->height > 0);
}

bool reads_writes(enum reads reads) {
    return reads == READS_FIELD || reads == READS_WRITING;
}

/* Sliders and fields take a value, and what is not active takes nothing. */
bool reads_can_press(const reads_node* node) {
    return (node->flags & READS_ACTIVE) != 0 && !reads_writes(node->reads) &&
           !reads_lines(node) && (node->reads != READS_ROW || node->high != 0) &&
           node->reads != READS_SLIDER;
}

bool reads_line(const reads_node* node) {
    if (node->reads == READS_ROW)
        return node->high != 0 && node->at > 0;
    return node->reads == READS_LIST_ITEM || (node->reads == READS_TREE_ITEM && node->now != 0);
}

/* The line of a tree is on when it is open, and says in its number whether it is chosen. */
bool reads_chosen(const reads_node* node) {
    if (node->reads == READS_TREE_ITEM)
        return node->now == 2;
    return (node->flags & READS_ON) != 0;
}

bool reads_lines(const reads_node* node) {
    return node->reads == READS_LIST || node->reads == READS_TREE || node->reads == READS_TABLE;
}

bool reads_opens(const reads_node* node) {
    return node->reads == READS_MENU_BUTTON || (node->reads == READS_TREE_ITEM && node->high != 0);
}

/* The first row of a table has the heads, and those of a long table say where they are. */
static int32_t row_of(const reads_tree* tree, const reads_node* node) {
    return node->of > 0 ? node->at : (int32_t)reads_index(tree, node);
}

reads_spot reads_spot_of(const reads_tree* tree, const reads_node* node) {
    reads_spot spot = {0};
    const reads_node* row = node;
    if (node->reads == READS_HEAD || node->reads == READS_CELL)
        row = reads_find(tree, node->parent);
    if (row == NULL || row->reads != READS_ROW)
        return spot;
    const reads_node* table = reads_find(tree, row->parent);
    if (table == NULL || table->reads != READS_TABLE)
        return spot;
    spot.table = table;
    spot.row = row_of(tree, row);
    spot.column = row == node ? 0 : (int32_t)reads_index(tree, node);
    return spot;
}

void reads_size(const reads_tree* tree, const reads_node* table, int32_t* rows, int32_t* columns) {
    const reads_node* first = reads_child(tree, table->element, 0);
    *rows = table->of > 0 ? table->of + 1 : (int32_t)reads_children(tree, table->element);
    *columns = first == NULL ? 0 : (int32_t)reads_children(tree, first->element);
}

const reads_node* reads_in(const reads_tree* tree, const reads_node* table, int32_t row,
                           int32_t column) {
    if (row < 0 || column < -1)
        return NULL;
    for (size_t at = 0; at < tree->count; at++) {
        const reads_node* one = &tree->nodes[at];
        if (one->parent == table->element && one->reads == READS_ROW && row_of(tree, one) == row)
            return column < 0 ? one : reads_child(tree, one->element, (size_t)column);
    }
    return NULL;
}

static bool inside_letter(const char* text, size_t at) {
    return (text[at] & 0xC0) == 0x80;
}

void reads_part(const reads_tree* tree, const reads_node* node, size_t at, enum reads_unit unit,
                size_t* from, size_t* to) {
    const char* text = node->value;
    const size_t size = SDL_strlen(text);
    at = SDL_min(at, size);
    *from = 0;
    *to = size;
    if (unit == UNIT_ALL)
        return;
    if (unit <= UNIT_LINE && tree->field == node->element && tree->ends[unit].count != 0) {
        for (size_t one = 0; one < tree->ends[unit].count; one++) {
            *to = SDL_min(tree->ends[unit].items[one], size);
            if (at < *to || one + 1 == tree->ends[unit].count)
                return;
            *from = *to;
        }
    }
    /* A field without the keyboard gives only its text. */
    *from = *to = at;
    if (unit == UNIT_CHARACTER) {
        *to += at < size;
        while (inside_letter(text, *to))
            *to += 1;
        return;
    }
    const char* stops = unit == UNIT_WORD ? " \n\t" : "\n";
    while (*from > 0 && SDL_strchr(stops, text[*from - 1]) == NULL)
        *from -= 1;
    while (*to < size && SDL_strchr(stops, text[*to]) == NULL)
        *to += 1;
    *to += *to < size;
}

size_t reads_step(const reads_tree* tree, const reads_node* node, size_t at, enum reads_unit unit,
                  bool back) {
    size_t from = 0, to = 0;
    if (back && at == 0)
        return 0;
    if (back) {
        at -= 1;
        while (at > 0 && inside_letter(node->value, at))
            at -= 1;
    }
    reads_part(tree, node, at, unit, &from, &to);
    return back ? from : to;
}

size_t reads_wide(const char* text, size_t bytes) {
    size_t units = 0;
    /* A letter of four bytes has two units. */
    for (size_t at = 0; at < bytes && text[at] != 0; at++)
        units += !inside_letter(text, at) + ((text[at] & 0xF8) == 0xF0);
    return units;
}

size_t reads_narrow(const char* text, size_t units) {
    size_t at = 0;
    while (text[at] != 0) {
        const size_t wide = (text[at] & 0xF8) == 0xF0 ? 2 : 1;
        if (units < wide)
            break;
        units -= wide;
        do
            at++;
        while (inside_letter(text, at));
    }
    return at;
}
