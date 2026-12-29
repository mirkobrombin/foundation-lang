#ifndef FOUNDATION_WINDOW_READER_H
#define FOUNDATION_WINDOW_READER_H

#include <SDL3/SDL.h>

/* What a window tells the screen reader of its system. The numbers are those of ui.Reads. */
enum reads {
    READS_WINDOW,
    READS_GROUP,
    READS_HEADING,
    READS_TEXT,
    READS_STATUS,
    READS_BUTTON,
    READS_MENU_BUTTON,
    READS_SWITCH,
    READS_CHECK,
    READS_SLIDER,
    READS_FIELD,
    READS_WRITING,
    READS_CHOICES,
    READS_RADIO,
    READS_TABS,
    READS_TAB,
    READS_PAGE,
    READS_MENU,
    READS_COMMAND,
    READS_DIALOG,
    READS_PROGRESS,
    READS_TABLE,
    READS_ROW,
    READS_HEAD,
    READS_CELL,
    READS_ITEM,
    READS_TOGGLE,
    READS_COUNT,
};

enum reads_flag { READS_ACTIVE = 1, READS_FOCUSED = 2, READS_ON = 4, READS_WRONG = 8 };

typedef struct reads_node {
    int32_t element, parent;
    enum reads reads;
    uint32_t flags;
    char *name, *value;
    /* The place in the window. */
    float x, y, width, height;
    int32_t low, high, now;
    /* Its place in its group from 1, and how many are there. */
    int32_t at, of;
} reads_node;

typedef struct reads_tree {
    reads_node* nodes;
    size_t count, room;
    /* The field that somebody writes in, or 0, with the caret and the other end of the selection in
       bytes, and where its characters, its words and its lines end. */
    int32_t field;
    size_t caret, anchor;
    struct {
        size_t* items;
        size_t count, room;
    } ends[3];
} reads_tree;

/* The parts of a text that a screen reader reads one by one. The program gives the ends of the first
   three for the field that somebody writes in. */
enum reads_unit { UNIT_CHARACTER, UNIT_WORD, UNIT_LINE, UNIT_BLOCK, UNIT_ALL };

typedef struct reader {
    SDL_Window* window;
    char* title;
    /* The system asks for the tree in its own thread, so both use it with the lock. */
    SDL_Mutex* lock;
    reads_tree now, next;
    bool active;
    /* The events that a screen reader sends to the program. */
    Uint32 asks;
    void* system;
} reader;

/* What a screen reader asks for, with the numbers of foundation_window_next. */
enum reader_ask { READER_PRESS = 19, READER_FOCUS = 20, READER_VALUE = 21, READER_CHOOSE = 22, READER_CAME = 23 };

reader* reader_open(SDL_Window* window, const char* title);
void reader_close(reader* self);
/* Whether a screen reader wants to know anything. Without one a window does no work for it. */
bool reader_listens(reader* self);
void reader_begin(reader* self);
void reader_add(reader* self, const reads_node* node, const char* name, size_t name_size,
                const char* value, size_t value_size);
void reader_break(reader* self, enum reads_unit unit, size_t end);
void reader_end(reader* self, int32_t field, size_t caret, size_t anchor);
void reader_active(reader* self, bool active);
void reader_ask(reader* self, enum reader_ask kind, float x, float y, const char* text);

const reads_node* reads_find(const reads_tree* tree, int32_t element);
size_t reads_children(const reads_tree* tree, int32_t element);
const reads_node* reads_child(const reads_tree* tree, int32_t element, size_t index);
size_t reads_index(const reads_tree* tree, const reads_node* node);
const reads_node* reads_at(const reads_tree* tree, float x, float y);
bool reads_writes(enum reads reads);
bool reads_can_press(const reads_node* node);
/* The part of the text of a field around a place, and the next or the last place where one begins. */
void reads_part(const reads_tree* tree, const reads_node* node, size_t at, enum reads_unit unit,
                size_t* from, size_t* to);
size_t reads_step(const reads_tree* tree, const reads_node* node, size_t at, enum reads_unit unit,
                  bool back);
/* Windows and macOS count the text in units of 16 bits. */
size_t reads_wide(const char* text, size_t bytes);
size_t reads_narrow(const char* text, size_t units);

/* One of these for each system, in reader_linux.c, reader_windows.c and reader_macos.c. */
void* reader_system_open(reader* self);
void reader_system_close(reader* self);
bool reader_system_listens(reader* self);
/* The tree has changed from before to self->now. This is in the thread of the window, without the
   lock, because a screen reader can ask for more while it hears what changed. */
void reader_system_changed(reader* self, const reads_tree* before);
void reader_system_active(reader* self, bool active);

#endif
