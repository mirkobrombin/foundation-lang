/* Screen readers of Windows, as Narrator and NVDA, through UI Automation: the window answers their
   first question with an object, and that gives the others. The libraries are looked for when the
   program runs, and a window that nobody asks does no work. */
#include "reader.h"

#if defined(_WIN32)

#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include <ole2.h>
#include <oleauto.h>
#include <uiautomation.h>

#include <stddef.h>


#define SYSTEM_CALLS(X)                                                                            \
    X(user, BOOL, ClientToScreen, (HWND, POINT*))                                                  \
    X(user, BOOL, ScreenToClient, (HWND, POINT*))                                                  \
    X(user, HANDLE, GetPropW, (HWND, const WCHAR*))                                                \
    X(user, BOOL, SetPropW, (HWND, const WCHAR*, HANDLE))                                          \
    X(user, HANDLE, RemovePropW, (HWND, const WCHAR*))                                             \
    X(user, LRESULT, CallWindowProcW, (WNDPROC, HWND, UINT, WPARAM, LPARAM))                       \
    X(user, LRESULT, DefWindowProcW, (HWND, UINT, WPARAM, LPARAM))                                 \
    X(user, LONG_PTR, SetWindowLongPtrW, (HWND, int, LONG_PTR))                                    \
    X(text, BSTR, SysAllocStringLen, (const OLECHAR*, UINT))                                       \
    X(text, void, SysFreeString, (BSTR))                                                           \
    X(text, SAFEARRAY*, SafeArrayCreateVector, (VARTYPE, LONG, ULONG))                             \
    X(text, HRESULT, SafeArrayPutElement, (SAFEARRAY*, LONG*, void*))                              \
    X(core, LRESULT, UiaReturnRawElementProvider,                                                  \
      (HWND, WPARAM, LPARAM, IRawElementProviderSimple*))                                          \
    X(core, HRESULT, UiaHostProviderFromHwnd, (HWND, IRawElementProviderSimple**))                 \
    X(core, HRESULT, UiaGetReservedNotSupportedValue, (IUnknown**))                                \
    X(core, BOOL, UiaClientsAreListening, (void))                                                  \
    X(core, HRESULT, UiaRaiseAutomationEvent, (IRawElementProviderSimple*, EVENTID))               \
    X(core, HRESULT, UiaRaiseAutomationPropertyChangedEvent,                                       \
      (IRawElementProviderSimple*, PROPERTYID, VARIANT, VARIANT))                                  \
    X(core, HRESULT, UiaRaiseStructureChangedEvent,                                                \
      (IRawElementProviderSimple*, enum StructureChangeType, int*, int))

static struct {
#define X(library, result, name, arguments) result(WINAPI* name) arguments;
    SYSTEM_CALLS(X)
#undef X
} calls;

static bool calls_load(void) {
    static bool asked, found;
    if (asked)
        return found;
    asked = true;
    SDL_SharedObject* user = SDL_LoadObject("user32.dll");
    SDL_SharedObject* text = SDL_LoadObject("oleaut32.dll");
    SDL_SharedObject* core = SDL_LoadObject("uiautomationcore.dll");
    if (user == NULL || text == NULL || core == NULL)
        return false;
    found = true;
#define X(library, result, name, arguments)                                                        \
    calls.name = (result(WINAPI*) arguments)SDL_LoadFunction(library, #name);                      \
    found = found && calls.name != NULL;
    SYSTEM_CALLS(X)
#undef X
    return found;
}

/* The names of the interfaces, as the SDK of Windows gives them. */
#define NAME(name, a, b, c, ...) static const GUID name = {a, b, c, {__VA_ARGS__}}
NAME(id_unknown, 0x00000000, 0x0000, 0x0000, 0xc0, 0, 0, 0, 0, 0, 0, 0x46);
NAME(id_simple, 0xd6dd68d1, 0x86fd, 0x4332, 0x86, 0x66, 0x9a, 0xbe, 0xde, 0xa2, 0xd2, 0x4c);
NAME(id_fragment, 0xf7063da8, 0x8359, 0x439c, 0x92, 0x97, 0xbb, 0xc5, 0x29, 0x9a, 0x7d, 0x87);
NAME(id_root, 0x620ce2a5, 0xab8f, 0x40a9, 0x86, 0xcb, 0xde, 0x3c, 0x75, 0x59, 0x9b, 0x58);
NAME(id_invoke, 0x54fcb24b, 0xe18e, 0x47a2, 0xb4, 0xd3, 0xec, 0xcb, 0xe7, 0x75, 0x99, 0xa2);
NAME(id_toggle, 0x56d00bd0, 0xc4f4, 0x433c, 0xa8, 0x36, 0x1a, 0x52, 0xa5, 0x7e, 0x08, 0x92);
NAME(id_range_value, 0x36dc7aef, 0x33e6, 0x4691, 0xaf, 0xe1, 0x2b, 0xe7, 0x27, 0x4b, 0x3d, 0x33);
NAME(id_value, 0xc7935180, 0x6fb3, 0x4201, 0xb1, 0x74, 0x7d, 0xf7, 0x3a, 0xdb, 0xf6, 0x4a);
NAME(id_item, 0x2acad808, 0xb2d4, 0x452d, 0xa4, 0x07, 0x91, 0xff, 0x1a, 0xd1, 0x67, 0xb2);
NAME(id_selection, 0xfb8b03af, 0x3bdf, 0x48d4, 0xbd, 0x36, 0x1a, 0x65, 0x79, 0x3b, 0xe1, 0x68);
NAME(id_expand, 0xd847d3a5, 0xcab0, 0x4a98, 0x8c, 0x32, 0xec, 0xb4, 0x5c, 0x59, 0xad, 0x24);
NAME(id_grid, 0xb17d6187, 0x0907, 0x464b, 0xa1, 0x68, 0x0e, 0xf1, 0x7a, 0x15, 0x72, 0xb1);
NAME(id_table, 0x9c860395, 0x97b3, 0x490a, 0xb5, 0x2a, 0x85, 0x8c, 0xc2, 0x2a, 0xf1, 0x66);
NAME(id_grid_item, 0xd02541f1, 0xfb81, 0x4d64, 0xae, 0x32, 0xf5, 0x20, 0xf8, 0xa6, 0xdb, 0xd1);
NAME(id_table_item, 0xb9734fa6, 0x771f, 0x4d78, 0x9c, 0x90, 0x25, 0x17, 0x99, 0x93, 0x49, 0xcd);
NAME(id_text, 0x3589c92c, 0x63f3, 0x4367, 0x99, 0xbb, 0xad, 0xa6, 0x53, 0xb7, 0x7c, 0xf2);
NAME(id_text_range, 0x5347ad7b, 0xc355, 0x46f8, 0xaf, 0xf5, 0x90, 0x90, 0x33, 0x58, 0x2f, 0x63);

/* What the objects share. They can live longer than the window. */
typedef struct windows_reader {
    LONG count;
    SDL_Mutex* lock;
    /* NULL when the window is gone. */
    reader* reader;
    HWND window;
    WNDPROC before;
    SDL_AtomicInt listens;
} windows_reader;

/* One component. A client gets a new object each time, and knows by its number that it is the same. */
typedef struct element {
    IRawElementProviderSimple simple;
    IRawElementProviderFragment fragment;
    IRawElementProviderFragmentRoot root;
    IInvokeProvider invoke;
    IToggleProvider toggle;
    IRangeValueProvider range;
    IValueProvider value;
    ISelectionItemProvider item;
    ISelectionProvider selection;
    IExpandCollapseProvider expand;
    ITextProvider text;
    IGridProvider grid;
    ITableProvider table;
    IGridItemProvider cell;
    ITableItemProvider under;
    LONG count;
    windows_reader* own;
    int32_t number;
} element;

/* A part of the text of a field, in bytes. */
typedef struct text_part {
    ITextRangeProvider base;
    LONG count;
    windows_reader* own;
    int32_t number;
    size_t from, to;
} text_part;

static void own_leave(windows_reader* own) {
    if (InterlockedDecrement(&own->count) != 0)
        return;
    SDL_DestroyMutex(own->lock);
    SDL_free(own);
}

/* Locks the tree. Returns the component, or NULL and no lock when it is gone. */
static const reads_node* enter(windows_reader* own, int32_t number) {
    static const reads_node empty = {.reads = READS_WINDOW, .name = (char*)"", .value = (char*)""};
    SDL_LockMutex(own->lock);
    if (own->reader != NULL) {
        SDL_LockMutex(own->reader->lock);
        const reads_node* node = reads_find(&own->reader->now, number);
        /* The window is there before its components. */
        if (node == NULL && number == 0)
            node = &empty;
        if (node != NULL)
            return node;
        SDL_UnlockMutex(own->reader->lock);
    }
    SDL_UnlockMutex(own->lock);
    return NULL;
}

static HRESULT leave(windows_reader* own, HRESULT result) {
    SDL_UnlockMutex(own->reader->lock);
    SDL_UnlockMutex(own->lock);
    return result;
}

#define GONE ((HRESULT)UIA_E_ELEMENTNOTAVAILABLE)

static element* element_new(windows_reader* own, int32_t number);
static HRESULT text_new(windows_reader* own, int32_t number, size_t from, size_t to,
                        ITextRangeProvider** result);

/* The memory of a BSTR belongs to who asked. */
static BSTR words_new(const char* text, size_t bytes) {
    const size_t units = reads_wide(text, bytes);
    char* wide = SDL_iconv_string("UTF-16LE", "UTF-8", text, bytes);
    BSTR words = calls.SysAllocStringLen((const OLECHAR*)(const void*)wide,
                                         wide == NULL ? 0 : (UINT)units);
    SDL_free(wide);
    return words;
}

static char* words_from(const WCHAR* wide) {
    size_t units = 0;
    while (wide != NULL && wide[units] != 0)
        units++;
    return SDL_iconv_string("UTF-8", "UTF-16LE", (const char*)(const void*)wide,
                            units * sizeof *wide);
}

/* The states of a component. */
static bool is_on(const reads_node* node) {
    return (node->flags & READS_ON) != 0;
}

static bool has_toggle(const reads_node* node) {
    return node->reads == READS_SWITCH || node->reads == READS_CHECK || node->reads == READS_TOGGLE;
}

static bool has_range(const reads_node* node) {
    return node->reads == READS_SLIDER || node->reads == READS_PROGRESS;
}

static bool is_choice(const reads_node* node) {
    return node->reads == READS_RADIO || node->reads == READS_TAB || reads_line(node);
}

static bool has_choices(const reads_node* node) {
    return node->reads == READS_CHOICES || node->reads == READS_TABS || reads_lines(node);
}

static bool is_cell(const reads_node* node) {
    return node->reads == READS_CELL || node->reads == READS_HEAD;
}

static bool can_invoke(const reads_node* node) {
    return reads_can_press(node) && !has_toggle(node) && !is_choice(node) &&
           !reads_opens(node);
}

/* Every interface of an object has the count of the object. */
static HRESULT element_query(element* self, REFIID id, void** result);
static ULONG element_keep(element* self) {
    return (ULONG)InterlockedIncrement(&self->count);
}

static ULONG element_leave(element* self) {
    const LONG left = InterlockedDecrement(&self->count);
    if (left == 0) {
        own_leave(self->own);
        SDL_free(self);
    }
    return (ULONG)left;
}

#define SELF(type, member) ((type*)(void*)((char*)This - offsetof(type, member)))
#define UNKNOWN(Interface, member)                                                                 \
    static HRESULT STDMETHODCALLTYPE member##_query(Interface* This, REFIID id, void** result) {   \
        return element_query(SELF(element, member), id, result);                                   \
    }                                                                                              \
    static ULONG STDMETHODCALLTYPE member##_keep(Interface* This) {                                \
        return element_keep(SELF(element, member));                                                \
    }                                                                                              \
    static ULONG STDMETHODCALLTYPE member##_leave(Interface* This) {                               \
        return element_leave(SELF(element, member));                                               \
    }
UNKNOWN(IRawElementProviderSimple, simple)
UNKNOWN(IRawElementProviderFragment, fragment)
UNKNOWN(IRawElementProviderFragmentRoot, root)
UNKNOWN(IInvokeProvider, invoke)
UNKNOWN(IToggleProvider, toggle)
UNKNOWN(IRangeValueProvider, range)
UNKNOWN(IValueProvider, value)
UNKNOWN(ISelectionItemProvider, item)
UNKNOWN(ISelectionProvider, selection)
UNKNOWN(IExpandCollapseProvider, expand)
UNKNOWN(ITextProvider, text)
UNKNOWN(IGridProvider, grid)
UNKNOWN(ITableProvider, table)
UNKNOWN(IGridItemProvider, cell)
UNKNOWN(ITableItemProvider, under)

/* Asks the program for something that only an active component does. */
static HRESULT ask(element* self, enum reader_ask kind, const char* words) {
    const reads_node* node = enter(self->own, self->number);
    if (node == NULL)
        return GONE;
    const bool active = (node->flags & READS_ACTIVE) != 0;
    if (active)
        reader_ask(self->own->reader, kind, (float)self->number, 0, words);
    return leave(self->own, active ? S_OK : (HRESULT)UIA_E_ELEMENTNOTENABLED);
}

static HRESULT STDMETHODCALLTYPE simple_options(IRawElementProviderSimple* This,
                                                enum ProviderOptions* result) {
    (void)This;
    *result = ProviderOptions_ServerSideProvider;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE simple_pattern(IRawElementProviderSimple* This, PATTERNID pattern,
                                                IUnknown** result) {
    element* self = SELF(element, simple);
    const reads_node* node = enter(self->own, self->number);
    *result = NULL;
    if (node == NULL)
        return GONE;
    void* found = NULL;
    if (pattern == UIA_InvokePatternId && can_invoke(node))
        found = &self->invoke;
    if (pattern == UIA_TogglePatternId && has_toggle(node))
        found = &self->toggle;
    if (pattern == UIA_RangeValuePatternId && has_range(node))
        found = &self->range;
    if (pattern == UIA_ValuePatternId && reads_writes(node->reads))
        found = &self->value;
    if (pattern == UIA_SelectionItemPatternId && is_choice(node))
        found = &self->item;
    if (pattern == UIA_SelectionPatternId && has_choices(node))
        found = &self->selection;
    if (pattern == UIA_ExpandCollapsePatternId && (reads_opens(node) || node->reads == READS_TREE_ITEM))
        found = &self->expand;
    if (pattern == UIA_TextPatternId && reads_writes(node->reads))
        found = &self->text;
    if (pattern == UIA_GridPatternId && node->reads == READS_TABLE)
        found = &self->grid;
    if (pattern == UIA_TablePatternId && node->reads == READS_TABLE)
        found = &self->table;
    if (pattern == UIA_GridItemPatternId && is_cell(node))
        found = &self->cell;
    if (pattern == UIA_TableItemPatternId && is_cell(node))
        found = &self->under;
    if (found != NULL)
        element_keep(self);
    *result = found;
    return leave(self->own, S_OK);
}

static LONG control_of(const reads_node* node) {
    static const LONG controls[READS_COUNT] = {
        [READS_WINDOW] = UIA_WindowControlTypeId,
        [READS_GROUP] = UIA_GroupControlTypeId,
        [READS_HEADING] = UIA_TextControlTypeId,
        [READS_TEXT] = UIA_TextControlTypeId,
        [READS_STATUS] = UIA_TextControlTypeId,
        [READS_BUTTON] = UIA_ButtonControlTypeId,
        [READS_MENU_BUTTON] = UIA_ButtonControlTypeId,
        [READS_SWITCH] = UIA_ButtonControlTypeId,
        [READS_CHECK] = UIA_CheckBoxControlTypeId,
        [READS_SLIDER] = UIA_SliderControlTypeId,
        [READS_FIELD] = UIA_EditControlTypeId,
        [READS_WRITING] = UIA_EditControlTypeId,
        [READS_CHOICES] = UIA_GroupControlTypeId,
        [READS_RADIO] = UIA_RadioButtonControlTypeId,
        [READS_TABS] = UIA_TabControlTypeId,
        [READS_TAB] = UIA_TabItemControlTypeId,
        [READS_PAGE] = UIA_PaneControlTypeId,
        [READS_MENU] = UIA_MenuControlTypeId,
        [READS_COMMAND] = UIA_MenuItemControlTypeId,
        [READS_DIALOG] = UIA_WindowControlTypeId,
        [READS_PROGRESS] = UIA_ProgressBarControlTypeId,
        [READS_TABLE] = UIA_TableControlTypeId,
        [READS_ROW] = UIA_DataItemControlTypeId,
        [READS_HEAD] = UIA_HeaderItemControlTypeId,
        [READS_CELL] = UIA_DataItemControlTypeId,
        [READS_ITEM] = UIA_ButtonControlTypeId,
        [READS_TOGGLE] = UIA_ButtonControlTypeId,
        [READS_LIST] = UIA_ListControlTypeId,
        [READS_LIST_ITEM] = UIA_ListItemControlTypeId,
        [READS_TREE] = UIA_TreeControlTypeId,
        [READS_TREE_ITEM] = UIA_TreeItemControlTypeId,
    };
    return controls[node->reads];
}

static VARIANT variant_number(LONG number) {
    VARIANT value = {0};
    V_VT(&value) = VT_I4;
    V_I4(&value) = number;
    return value;
}

static VARIANT variant_bool(bool on) {
    VARIANT value = {0};
    V_VT(&value) = VT_BOOL;
    V_BOOL(&value) = on ? VARIANT_TRUE : VARIANT_FALSE;
    return value;
}

static VARIANT variant_words(const char* text) {
    VARIANT value = {0};
    V_VT(&value) = VT_BSTR;
    V_BSTR(&value) = words_new(text, SDL_strlen(text));
    return value;
}

static HRESULT STDMETHODCALLTYPE simple_property(IRawElementProviderSimple* This, PROPERTYID name,
                                                 VARIANT* result) {
    /* These are newer than the headers of some SDKs. */
    enum { LEVEL = 30154, HEADING_LEVEL = 30173, IS_DIALOG = 30174, HEADING_LEVEL_3 = 80053 };
    element* self = SELF(element, simple);
    const reads_node* node = enter(self->own, self->number);
    SDL_zerop(result);
    if (node == NULL)
        return GONE;
    const bool status = node->reads == READS_STATUS;
    char number[16];
    switch (name) {
    case UIA_ControlTypePropertyId:
        *result = variant_number(control_of(node));
        break;
    case UIA_NamePropertyId:
        *result = variant_words(node->element == 0 ? self->own->reader->title : node->name);
        break;
    case UIA_HelpTextPropertyId:
        *result = variant_words(node->help == NULL ? "" : node->help);
        break;
    case UIA_AutomationIdPropertyId:
        SDL_snprintf(number, sizeof number, "%d", (int)node->element);
        *result = variant_words(number);
        break;
    case UIA_FrameworkIdPropertyId:
        *result = variant_words("Foundation UI");
        break;
    case UIA_ItemStatusPropertyId:
        if ((node->reads == READS_ITEM || node->reads == READS_LIST_ITEM ||
             node->reads == READS_TREE_ITEM) &&
            node->value[0] != 0)
            *result = variant_words(node->value);
        break;
    case UIA_IsControlElementPropertyId:
    case UIA_IsContentElementPropertyId:
    case UIA_IsEnabledPropertyId:
        *result = variant_bool(true);
        break;
    case UIA_IsOffscreenPropertyId:
        /* The rows of a list over and under those in sight have no height. */
        *result = variant_bool(node->height <= 0 && node->element != 0);
        break;
    case UIA_IsKeyboardFocusablePropertyId:
        *result = variant_bool((node->flags & READS_ACTIVE) != 0);
        break;
    case UIA_HasKeyboardFocusPropertyId:
        *result = variant_bool((node->flags & READS_FOCUSED) != 0 && self->own->reader->active);
        break;
    case UIA_IsDataValidForFormPropertyId:
        *result = variant_bool((node->flags & READS_WRONG) == 0);
        break;
    case UIA_LiveSettingPropertyId:
        *result = variant_number(status ? 1 : 0);
        break;
    case LEVEL:
        if (node->reads == READS_TREE_ITEM)
            *result = variant_number(node->low);
        break;
    case UIA_PositionInSetPropertyId:
        if (node->of > 0 && node->at > 0)
            *result = variant_number(node->at);
        break;
    case UIA_SizeOfSetPropertyId:
        if (node->of > 0 && node->at > 0)
            *result = variant_number(node->of);
        break;
    case HEADING_LEVEL:
        if (node->reads == READS_HEADING)
            *result = variant_number(HEADING_LEVEL_3);
        break;
    case IS_DIALOG:
        *result = variant_bool(node->reads == READS_DIALOG);
        break;
    default:
        break;
    }
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE simple_host(IRawElementProviderSimple* This,
                                             IRawElementProviderSimple** result) {
    element* self = SELF(element, simple);
    *result = NULL;
    return self->number == 0 ? calls.UiaHostProviderFromHwnd(self->own->window, result) : S_OK;
}

static HRESULT fragment_give(windows_reader* own, const reads_node* node,
                             IRawElementProviderFragment** result) {
    element* made = node == NULL ? NULL : element_new(own, node->element);
    *result = made == NULL ? NULL : &made->fragment;
    return node != NULL && made == NULL ? E_OUTOFMEMORY : S_OK;
}

static HRESULT STDMETHODCALLTYPE fragment_navigate(IRawElementProviderFragment* This,
                                                   enum NavigateDirection way,
                                                   IRawElementProviderFragment** result) {
    element* self = SELF(element, fragment);
    const reads_node *node = enter(self->own, self->number), *found = NULL;
    *result = NULL;
    if (node == NULL)
        return GONE;
    const reads_tree* tree = &self->own->reader->now;
    const size_t inside = reads_children(tree, node->element);
    if (way == NavigateDirection_FirstChild)
        found = reads_child(tree, node->element, 0);
    else if (way == NavigateDirection_LastChild)
        found = inside == 0 ? NULL : reads_child(tree, node->element, inside - 1);
    else if (node->element != 0 && way == NavigateDirection_Parent)
        found = reads_find(tree, node->parent);
    else if (node->element != 0) {
        const size_t index = reads_index(tree, node);
        if (way == NavigateDirection_NextSibling)
            found = reads_child(tree, node->parent, index + 1);
        else if (index != 0)
            found = reads_child(tree, node->parent, index - 1);
    }
    return leave(self->own, fragment_give(self->own, found, result));
}

static HRESULT STDMETHODCALLTYPE fragment_id(IRawElementProviderFragment* This,
                                             SAFEARRAY** result) {
    element* self = SELF(element, fragment);
    int parts[] = {UiaAppendRuntimeId, self->number};
    *result = NULL;
    /* The window has the number that the system gives it. */
    if (self->number == 0)
        return S_OK;
    *result = calls.SafeArrayCreateVector(VT_I4, 0, 2);
    if (*result == NULL)
        return E_OUTOFMEMORY;
    for (LONG at = 0; at < 2; at++)
        calls.SafeArrayPutElement(*result, &at, &parts[at]);
    return S_OK;
}

static struct UiaRect place_of(const windows_reader* own, const reads_node* node) {
    POINT corner = {(LONG)node->x, (LONG)node->y};
    calls.ClientToScreen(own->window, &corner);
    return (struct UiaRect){corner.x, corner.y, node->width, node->height};
}

static HRESULT STDMETHODCALLTYPE fragment_place(IRawElementProviderFragment* This,
                                                struct UiaRect* result) {
    element* self = SELF(element, fragment);
    const reads_node* node = enter(self->own, self->number);
    SDL_zerop(result);
    if (node == NULL)
        return GONE;
    *result = place_of(self->own, node);
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE fragment_roots(IRawElementProviderFragment* This,
                                                SAFEARRAY** result) {
    (void)This;
    *result = NULL;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE fragment_focus(IRawElementProviderFragment* This) {
    element* self = SELF(element, fragment);
    return self->number == 0 ? S_OK : ask(self, READER_FOCUS, NULL);
}

static HRESULT STDMETHODCALLTYPE fragment_root(IRawElementProviderFragment* This,
                                               IRawElementProviderFragmentRoot** result) {
    element* made = element_new(SELF(element, fragment)->own, 0);
    *result = made == NULL ? NULL : &made->root;
    return made == NULL ? E_OUTOFMEMORY : S_OK;
}

static HRESULT STDMETHODCALLTYPE root_at(IRawElementProviderFragmentRoot* This, double x, double y,
                                         IRawElementProviderFragment** result) {
    element* self = SELF(element, root);
    *result = NULL;
    if (enter(self->own, 0) == NULL)
        return GONE;
    POINT corner = {0, 0};
    calls.ClientToScreen(self->own->window, &corner);
    const reads_node* found = reads_at(&self->own->reader->now, (float)(x - corner.x),
                                       (float)(y - corner.y));
    return leave(self->own, fragment_give(self->own, found, result));
}

static const reads_node* focused_of(const reads_tree* tree) {
    for (size_t at = 0; at < tree->count; at++)
        if ((tree->nodes[at].flags & READS_FOCUSED) != 0)
            return &tree->nodes[at];
    return NULL;
}

static HRESULT STDMETHODCALLTYPE root_focus(IRawElementProviderFragmentRoot* This,
                                            IRawElementProviderFragment** result) {
    element* self = SELF(element, root);
    *result = NULL;
    if (enter(self->own, 0) == NULL)
        return GONE;
    return leave(self->own,
                 fragment_give(self->own, focused_of(&self->own->reader->now), result));
}

static HRESULT STDMETHODCALLTYPE invoke_do(IInvokeProvider* This) {
    return ask(SELF(element, invoke), READER_PRESS, NULL);
}

static HRESULT STDMETHODCALLTYPE toggle_do(IToggleProvider* This) {
    return ask(SELF(element, toggle), READER_PRESS, NULL);
}

static HRESULT STDMETHODCALLTYPE toggle_state(IToggleProvider* This, enum ToggleState* result) {
    element* self = SELF(element, toggle);
    const reads_node* node = enter(self->own, self->number);
    if (node == NULL)
        return GONE;
    *result = is_on(node) ? ToggleState_On : ToggleState_Off;
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE range_set(IRangeValueProvider* This, double number) {
    char words[24];
    SDL_snprintf(words, sizeof words, "%.0f", number);
    return ask(SELF(element, range), READER_VALUE, words);
}

/* What a number of a component is, for the methods that give one. */
enum range_part { RANGE_NOW, RANGE_HIGH, RANGE_LOW, RANGE_LARGE, RANGE_SMALL };

static HRESULT range_get(IRangeValueProvider* This, enum range_part part, double* result) {
    element* self = SELF(element, range);
    const reads_node* node = enter(self->own, self->number);
    if (node == NULL)
        return GONE;
    const bool moves = node->reads == READS_SLIDER;
    const double parts[] = {node->now, node->high, node->low, moves ? 10 : 0, moves ? 1 : 0};
    *result = parts[part];
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE range_now(IRangeValueProvider* This, double* result) {
    return range_get(This, RANGE_NOW, result);
}

static HRESULT STDMETHODCALLTYPE range_fixed(IRangeValueProvider* This, BOOL* result) {
    element* self = SELF(element, range);
    const reads_node* node = enter(self->own, self->number);
    if (node == NULL)
        return GONE;
    *result = node->reads != READS_SLIDER || (node->flags & READS_ACTIVE) == 0;
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE range_high(IRangeValueProvider* This, double* result) {
    return range_get(This, RANGE_HIGH, result);
}

static HRESULT STDMETHODCALLTYPE range_low(IRangeValueProvider* This, double* result) {
    return range_get(This, RANGE_LOW, result);
}

static HRESULT STDMETHODCALLTYPE range_large(IRangeValueProvider* This, double* result) {
    return range_get(This, RANGE_LARGE, result);
}

static HRESULT STDMETHODCALLTYPE range_small(IRangeValueProvider* This, double* result) {
    return range_get(This, RANGE_SMALL, result);
}

static HRESULT STDMETHODCALLTYPE value_set(IValueProvider* This, const WCHAR* wide) {
    char* words = words_from(wide);
    const HRESULT result = ask(SELF(element, value), READER_VALUE, words == NULL ? "" : words);
    SDL_free(words);
    return result;
}

static HRESULT STDMETHODCALLTYPE value_get(IValueProvider* This, BSTR* result) {
    element* self = SELF(element, value);
    const reads_node* node = enter(self->own, self->number);
    *result = NULL;
    if (node == NULL)
        return GONE;
    *result = words_new(node->value, SDL_strlen(node->value));
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE value_fixed(IValueProvider* This, BOOL* result) {
    (void)This;
    *result = FALSE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE item_choose(ISelectionItemProvider* This) {
    return ask(SELF(element, item), READER_PRESS, NULL);
}

/* One of a group is always chosen, and only one. */
static HRESULT STDMETHODCALLTYPE item_no(ISelectionItemProvider* This) {
    (void)This;
    return (HRESULT)UIA_E_INVALIDOPERATION;
}

static HRESULT STDMETHODCALLTYPE item_chosen(ISelectionItemProvider* This, BOOL* result) {
    element* self = SELF(element, item);
    const reads_node* node = enter(self->own, self->number);
    if (node == NULL)
        return GONE;
    *result = reads_chosen(node);
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE item_group(ISelectionItemProvider* This,
                                            IRawElementProviderSimple** result) {
    element* self = SELF(element, item);
    const reads_node* node = enter(self->own, self->number);
    *result = NULL;
    if (node == NULL)
        return GONE;
    element* made = element_new(self->own, node->parent);
    if (made != NULL)
        *result = &made->simple;
    return leave(self->own, made == NULL ? E_OUTOFMEMORY : S_OK);
}

/* Puts one object in an array of objects. */
static HRESULT array_of(IUnknown* one, SAFEARRAY** result) {
    LONG at = 0;
    *result = calls.SafeArrayCreateVector(VT_UNKNOWN, 0, one == NULL ? 0 : 1);
    if (*result != NULL && one != NULL)
        calls.SafeArrayPutElement(*result, &at, one);
    if (one != NULL)
        IUnknown_Release(one);
    return *result == NULL ? E_OUTOFMEMORY : S_OK;
}

static HRESULT STDMETHODCALLTYPE selection_get(ISelectionProvider* This, SAFEARRAY** result) {
    element* self = SELF(element, selection);
    *result = NULL;
    if (enter(self->own, self->number) == NULL)
        return GONE;
    const reads_tree* tree = &self->own->reader->now;
    element* made = NULL;
    for (size_t at = 0; at < tree->count && made == NULL; at++)
        if (tree->nodes[at].parent == self->number && is_choice(&tree->nodes[at]) &&
            reads_chosen(&tree->nodes[at]))
            made = element_new(self->own, tree->nodes[at].element);
    return leave(self->own,
                 array_of(made == NULL ? NULL : (IUnknown*)(void*)&made->simple, result));
}

static HRESULT STDMETHODCALLTYPE selection_many(ISelectionProvider* This, BOOL* result) {
    (void)This;
    *result = FALSE;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE selection_needed(ISelectionProvider* This, BOOL* result) {
    element* self = SELF(element, selection);
    const reads_node* node = enter(self->own, self->number);
    if (node == NULL)
        return GONE;
    /* A list can have no line that is chosen. */
    *result = !reads_lines(node);
    return leave(self->own, S_OK);
}

static HRESULT simple_give(windows_reader* own, const reads_node* node,
                           IRawElementProviderSimple** result) {
    element* made = node == NULL ? NULL : element_new(own, node->element);
    *result = made == NULL ? NULL : &made->simple;
    return node != NULL && made == NULL ? E_OUTOFMEMORY : S_OK;
}

static HRESULT STDMETHODCALLTYPE grid_item(IGridProvider* This, int row, int column,
                                           IRawElementProviderSimple** result) {
    element* self = SELF(element, grid);
    const reads_node* node = enter(self->own, self->number);
    int32_t rows = 0, columns = 0;
    *result = NULL;
    if (node == NULL)
        return GONE;
    const reads_tree* tree = &self->own->reader->now;
    reads_size(tree, node, &rows, &columns);
    if (row < 0 || row >= rows || column < 0 || column >= columns)
        return leave(self->own, E_INVALIDARG);
    return leave(self->own,
                 simple_give(self->own, reads_in(tree, node, row, column), result));
}

static HRESULT grid_size(IGridProvider* This, bool rows, int* result) {
    element* self = SELF(element, grid);
    const reads_node* node = enter(self->own, self->number);
    int32_t down = 0, across = 0;
    if (node == NULL)
        return GONE;
    reads_size(&self->own->reader->now, node, &down, &across);
    *result = rows ? down : across;
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE grid_rows(IGridProvider* This, int* result) {
    return grid_size(This, true, result);
}

static HRESULT STDMETHODCALLTYPE grid_columns(IGridProvider* This, int* result) {
    return grid_size(This, false, result);
}

static HRESULT STDMETHODCALLTYPE table_no(ITableProvider* This, SAFEARRAY** result) {
    (void)This;
    return array_of(NULL, result);
}

static HRESULT STDMETHODCALLTYPE table_heads(ITableProvider* This, SAFEARRAY** result) {
    element* self = SELF(element, table);
    const reads_node* node = enter(self->own, self->number);
    int32_t rows = 0, columns = 0;
    *result = NULL;
    if (node == NULL)
        return GONE;
    const reads_tree* tree = &self->own->reader->now;
    reads_size(tree, node, &rows, &columns);
    *result = calls.SafeArrayCreateVector(VT_UNKNOWN, 0, (ULONG)columns);
    for (LONG at = 0; *result != NULL && at < columns; at++) {
        const reads_node* head = reads_in(tree, node, 0, at);
        element* made = head == NULL ? NULL : element_new(self->own, head->element);
        if (made == NULL)
            continue;
        calls.SafeArrayPutElement(*result, &at, &made->simple);
        element_leave(made);
    }
    return leave(self->own, *result == NULL ? E_OUTOFMEMORY : S_OK);
}

static HRESULT STDMETHODCALLTYPE table_way(ITableProvider* This, enum RowOrColumnMajor* result) {
    (void)This;
    *result = RowOrColumnMajor_RowMajor;
    return S_OK;
}

static HRESULT cell_spot(IGridItemProvider* This, bool row, int* result) {
    element* self = SELF(element, cell);
    const reads_node* node = enter(self->own, self->number);
    if (node == NULL)
        return GONE;
    const reads_spot spot = reads_spot_of(&self->own->reader->now, node);
    *result = row ? spot.row : spot.column;
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE cell_row(IGridItemProvider* This, int* result) {
    return cell_spot(This, true, result);
}

static HRESULT STDMETHODCALLTYPE cell_column(IGridItemProvider* This, int* result) {
    return cell_spot(This, false, result);
}

static HRESULT STDMETHODCALLTYPE cell_span(IGridItemProvider* This, int* result) {
    (void)This;
    *result = 1;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE cell_table(IGridItemProvider* This,
                                            IRawElementProviderSimple** result) {
    element* self = SELF(element, cell);
    const reads_node* node = enter(self->own, self->number);
    *result = NULL;
    if (node == NULL)
        return GONE;
    const reads_spot spot = reads_spot_of(&self->own->reader->now, node);
    return leave(self->own, simple_give(self->own, spot.table, result));
}

static HRESULT STDMETHODCALLTYPE under_no(ITableItemProvider* This, SAFEARRAY** result) {
    (void)This;
    return array_of(NULL, result);
}

static HRESULT STDMETHODCALLTYPE under_head(ITableItemProvider* This, SAFEARRAY** result) {
    element* self = SELF(element, under);
    const reads_node* node = enter(self->own, self->number);
    *result = NULL;
    if (node == NULL)
        return GONE;
    const reads_tree* tree = &self->own->reader->now;
    const reads_spot spot = reads_spot_of(tree, node);
    const reads_node* head =
        spot.table == NULL || spot.row == 0 ? NULL : reads_in(tree, spot.table, 0, spot.column);
    element* made = head == NULL ? NULL : element_new(self->own, head->element);
    return leave(self->own,
                 array_of(made == NULL ? NULL : (IUnknown*)(void*)&made->simple, result));
}

/* Presses the button of a menu, or the line of a tree, that is not as wanted. */
static HRESULT expand_to(IExpandCollapseProvider* This, bool open) {
    element* self = SELF(element, expand);
    const reads_node* node = enter(self->own, self->number);
    if (node == NULL)
        return GONE;
    const bool other = reads_opens(node) && is_on(node) != open;
    leave(self->own, S_OK);
    return other ? ask(self, READER_PRESS, NULL) : S_OK;
}

static HRESULT STDMETHODCALLTYPE expand_open(IExpandCollapseProvider* This) {
    return expand_to(This, true);
}

static HRESULT STDMETHODCALLTYPE expand_close(IExpandCollapseProvider* This) {
    return expand_to(This, false);
}

static HRESULT STDMETHODCALLTYPE expand_state(IExpandCollapseProvider* This,
                                              enum ExpandCollapseState* result) {
    element* self = SELF(element, expand);
    const reads_node* node = enter(self->own, self->number);
    if (node == NULL)
        return GONE;
    *result = is_on(node) ? ExpandCollapseState_Expanded : ExpandCollapseState_Collapsed;
    if (!reads_opens(node))
        *result = ExpandCollapseState_LeafNode;
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE text_selection(ITextProvider* This, SAFEARRAY** result) {
    element* self = SELF(element, text);
    ITextRangeProvider* part = NULL;
    *result = NULL;
    if (enter(self->own, self->number) == NULL)
        return GONE;
    const reads_tree* tree = &self->own->reader->now;
    /* Only the field with the keyboard has a caret. */
    if (tree->field == self->number)
        text_new(self->own, self->number, SDL_min(tree->caret, tree->anchor),
                 SDL_max(tree->caret, tree->anchor), &part);
    return leave(self->own, array_of((IUnknown*)(void*)part, result));
}

static HRESULT text_whole(element* self, ITextRangeProvider** result) {
    const reads_node* node = enter(self->own, self->number);
    *result = NULL;
    if (node == NULL)
        return GONE;
    return leave(self->own,
                 text_new(self->own, self->number, 0, SDL_strlen(node->value), result));
}

static HRESULT STDMETHODCALLTYPE text_visible(ITextProvider* This, SAFEARRAY** result) {
    ITextRangeProvider* part = NULL;
    *result = NULL;
    const HRESULT made = text_whole(SELF(element, text), &part);
    return FAILED(made) ? made : array_of((IUnknown*)(void*)part, result);
}

static HRESULT STDMETHODCALLTYPE text_child(ITextProvider* This, IRawElementProviderSimple* child,
                                            ITextRangeProvider** result) {
    (void)This;
    (void)child;
    *result = NULL;
    return E_INVALIDARG;
}

static HRESULT STDMETHODCALLTYPE text_point(ITextProvider* This, struct UiaPoint point,
                                            ITextRangeProvider** result) {
    element* self = SELF(element, text);
    (void)point;
    return text_new(self->own, self->number, 0, 0, result);
}

static HRESULT STDMETHODCALLTYPE text_all(ITextProvider* This, ITextRangeProvider** result) {
    return text_whole(SELF(element, text), result);
}

static HRESULT STDMETHODCALLTYPE text_choices(ITextProvider* This,
                                              enum SupportedTextSelection* result) {
    (void)This;
    *result = SupportedTextSelection_Single;
    return S_OK;
}

static IRawElementProviderSimpleVtbl simple_calls = {
    simple_query, simple_keep, simple_leave, simple_options, simple_pattern, simple_property, simple_host};
static IRawElementProviderFragmentVtbl fragment_calls = {
    fragment_query, fragment_keep, fragment_leave, fragment_navigate, fragment_id, fragment_place,
    fragment_roots, fragment_focus, fragment_root};
static IRawElementProviderFragmentRootVtbl root_calls = {root_query, root_keep, root_leave, root_at,
                                                         root_focus};
static IInvokeProviderVtbl invoke_calls = {invoke_query, invoke_keep, invoke_leave, invoke_do};
static IToggleProviderVtbl toggle_calls = {toggle_query, toggle_keep, toggle_leave, toggle_do,
                                           toggle_state};
static IRangeValueProviderVtbl range_calls = {
    range_query, range_keep, range_leave, range_set, range_now, range_fixed,
    range_high, range_low, range_large, range_small};
static IValueProviderVtbl value_calls = {value_query, value_keep, value_leave, value_set, value_get,
                                         value_fixed};
static ISelectionItemProviderVtbl item_calls = {item_query, item_keep, item_leave, item_choose,
                                                item_no, item_no, item_chosen, item_group};
static ISelectionProviderVtbl selection_calls = {selection_query, selection_keep, selection_leave,
                                                 selection_get, selection_many, selection_needed};
static IExpandCollapseProviderVtbl expand_calls = {expand_query, expand_keep, expand_leave,
                                                   expand_open, expand_close, expand_state};
static ITextProviderVtbl text_calls = {text_query, text_keep, text_leave, text_selection,
                                       text_visible, text_child, text_point, text_all, text_choices};

static IGridProviderVtbl grid_calls = {grid_query, grid_keep, grid_leave,
                                       grid_item,  grid_rows, grid_columns};
static ITableProviderVtbl table_calls = {table_query, table_keep,  table_leave,
                                         table_no,    table_heads, table_way};
static IGridItemProviderVtbl cell_calls = {cell_query,  cell_keep, cell_leave, cell_row,
                                           cell_column, cell_span, cell_span,  cell_table};
static ITableItemProviderVtbl under_calls = {under_query, under_keep, under_leave, under_no,
                                             under_head};

static element* element_new(windows_reader* own, int32_t number) {
    element* self = SDL_calloc(1, sizeof *self);
    if (self == NULL)
        return NULL;
    self->simple.lpVtbl = &simple_calls;
    self->fragment.lpVtbl = &fragment_calls;
    self->root.lpVtbl = &root_calls;
    self->invoke.lpVtbl = &invoke_calls;
    self->toggle.lpVtbl = &toggle_calls;
    self->range.lpVtbl = &range_calls;
    self->value.lpVtbl = &value_calls;
    self->item.lpVtbl = &item_calls;
    self->selection.lpVtbl = &selection_calls;
    self->expand.lpVtbl = &expand_calls;
    self->text.lpVtbl = &text_calls;
    self->grid.lpVtbl = &grid_calls;
    self->table.lpVtbl = &table_calls;
    self->cell.lpVtbl = &cell_calls;
    self->under.lpVtbl = &under_calls;
    self->count = 1;
    self->own = own;
    self->number = number;
    InterlockedIncrement(&own->count);
    return self;
}

static HRESULT element_query(element* self, REFIID id, void** result) {
    const struct {
        const GUID* id;
        void* found;
    } parts[] = {
        {&id_unknown, &self->simple},     {&id_simple, &self->simple},
        {&id_fragment, &self->fragment},  {&id_root, self->number == 0 ? &self->root : NULL},
        {&id_invoke, &self->invoke},      {&id_toggle, &self->toggle},
        {&id_range_value, &self->range},  {&id_value, &self->value},
        {&id_item, &self->item},          {&id_selection, &self->selection},
        {&id_expand, &self->expand},      {&id_text, &self->text},
        {&id_grid, &self->grid},          {&id_table, &self->table},
        {&id_grid_item, &self->cell},     {&id_table_item, &self->under},
    };
    *result = NULL;
    for (size_t at = 0; at < SDL_arraysize(parts); at++)
        if (IsEqualGUID(id, parts[at].id))
            *result = parts[at].found;
    if (*result == NULL)
        return E_NOINTERFACE;
    element_keep(self);
    return S_OK;
}

/* The parts of the text of a field. */
#define PART SELF(text_part, base)

static HRESULT STDMETHODCALLTYPE part_query(ITextRangeProvider* This, REFIID id, void** result) {
    const bool known = IsEqualGUID(id, &id_unknown) || IsEqualGUID(id, &id_text_range);
    *result = known ? This : NULL;
    if (known)
        InterlockedIncrement(&PART->count);
    return known ? S_OK : E_NOINTERFACE;
}

static ULONG STDMETHODCALLTYPE part_keep(ITextRangeProvider* This) {
    return (ULONG)InterlockedIncrement(&PART->count);
}

static ULONG STDMETHODCALLTYPE part_leave(ITextRangeProvider* This) {
    text_part* self = PART;
    const LONG left = InterlockedDecrement(&self->count);
    if (left == 0) {
        own_leave(self->own);
        SDL_free(self);
    }
    return (ULONG)left;
}

/* The text can be another one since the part was made. */
static const reads_node* part_enter(text_part* self) {
    const reads_node* node = enter(self->own, self->number);
    if (node == NULL)
        return NULL;
    const size_t size = SDL_strlen(node->value);
    self->to = SDL_min(self->to, size);
    self->from = SDL_min(self->from, self->to);
    return node;
}

static enum reads_unit unit_of(enum TextUnit unit) {
    static const enum reads_unit units[] = {UNIT_CHARACTER, UNIT_ALL, UNIT_WORD, UNIT_LINE,
                                            UNIT_BLOCK};
    return (size_t)unit < SDL_arraysize(units) ? units[unit] : UNIT_ALL;
}

static HRESULT STDMETHODCALLTYPE part_copy(ITextRangeProvider* This, ITextRangeProvider** result) {
    text_part* self = PART;
    return text_new(self->own, self->number, self->from, self->to, result);
}

static HRESULT STDMETHODCALLTYPE part_equal(ITextRangeProvider* This, ITextRangeProvider* other,
                                            BOOL* result) {
    const text_part *a = PART, *b = (const text_part*)(const void*)other;
    *result = a->own == b->own && a->number == b->number && a->from == b->from && a->to == b->to;
    return S_OK;
}

static size_t* end_of(text_part* self, enum TextPatternRangeEndpoint end) {
    return end == TextPatternRangeEndpoint_Start ? &self->from : &self->to;
}

static HRESULT STDMETHODCALLTYPE part_compare(ITextRangeProvider* This,
                                              enum TextPatternRangeEndpoint end,
                                              ITextRangeProvider* other,
                                              enum TextPatternRangeEndpoint other_end,
                                              int* result) {
    const size_t a = *end_of(PART, end), b = *end_of((text_part*)(void*)other, other_end);
    *result = (a > b) - (a < b);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE part_expand(ITextRangeProvider* This, enum TextUnit unit) {
    text_part* self = PART;
    const reads_node* node = part_enter(self);
    if (node == NULL)
        return GONE;
    reads_part(&self->own->reader->now, node, self->from, unit_of(unit), &self->from, &self->to);
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE part_attribute_find(ITextRangeProvider* This, TEXTATTRIBUTEID name,
                                                     VARIANT value, BOOL back,
                                                     ITextRangeProvider** result) {
    (void)This;
    (void)name;
    (void)value;
    (void)back;
    *result = NULL;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE part_find(ITextRangeProvider* This, BSTR wide, BOOL back,
                                           BOOL loose, ITextRangeProvider** result) {
    text_part* self = PART;
    const reads_node* node = part_enter(self);
    *result = NULL;
    if (node == NULL)
        return GONE;
    char* words = words_from(wide);
    const size_t size = words == NULL ? 0 : SDL_strlen(words);
    HRESULT made = S_OK;
    for (size_t step = 0; size != 0 && *result == NULL && self->from + step + size <= self->to; step++) {
        const size_t at = back ? self->to - size - step : self->from + step;
        const char* text = node->value + at;
        if (loose ? SDL_strncasecmp(text, words, size) == 0 : SDL_strncmp(text, words, size) == 0)
            made = text_new(self->own, self->number, at, at + size, result);
    }
    SDL_free(words);
    return leave(self->own, made);
}

static HRESULT STDMETHODCALLTYPE part_attribute(ITextRangeProvider* This, TEXTATTRIBUTEID name,
                                                VARIANT* result) {
    (void)This;
    SDL_zerop(result);
    /* Some SDKs have no name for it. */
    enum { IS_READ_ONLY = 40015 };
    if (name == IS_READ_ONLY) {
        *result = variant_bool(false);
        return S_OK;
    }
    V_VT(result) = VT_UNKNOWN;
    return calls.UiaGetReservedNotSupportedValue(&V_UNKNOWN(result));
}

/* The place of the field, which has the whole text. */
static HRESULT STDMETHODCALLTYPE part_places(ITextRangeProvider* This, SAFEARRAY** result) {
    text_part* self = PART;
    const reads_node* node = part_enter(self);
    *result = NULL;
    if (node == NULL)
        return GONE;
    const struct UiaRect place = place_of(self->own, node);
    double sides[] = {place.left, place.top, place.width, place.height};
    *result = calls.SafeArrayCreateVector(VT_R8, 0, self->from == self->to ? 0 : 4);
    for (LONG at = 0; *result != NULL && self->from != self->to && at < 4; at++)
        calls.SafeArrayPutElement(*result, &at, &sides[at]);
    return leave(self->own, *result == NULL ? E_OUTOFMEMORY : S_OK);
}

static HRESULT STDMETHODCALLTYPE part_element(ITextRangeProvider* This,
                                              IRawElementProviderSimple** result) {
    element* made = element_new(PART->own, PART->number);
    *result = made == NULL ? NULL : &made->simple;
    return made == NULL ? E_OUTOFMEMORY : S_OK;
}

static HRESULT STDMETHODCALLTYPE part_words(ITextRangeProvider* This, int most, BSTR* result) {
    text_part* self = PART;
    const reads_node* node = part_enter(self);
    *result = NULL;
    if (node == NULL)
        return GONE;
    const char* text = node->value + self->from;
    size_t size = self->to - self->from;
    if (most >= 0)
        size = SDL_min(size, reads_narrow(text, (size_t)most));
    *result = words_new(text, size);
    return leave(self->own, S_OK);
}

/* Moves a place by some units, and returns how many it could. */
static int move(const reads_tree* tree, const reads_node* node, size_t* place, enum reads_unit unit,
                int count) {
    int moved = 0;
    while (moved != count) {
        const size_t next = reads_step(tree, node, *place, unit, count < 0);
        if (next == *place)
            break;
        *place = next;
        moved += count < 0 ? -1 : 1;
    }
    return moved;
}

static HRESULT STDMETHODCALLTYPE part_move(ITextRangeProvider* This, enum TextUnit unit, int count,
                                           int* result) {
    text_part* self = PART;
    const reads_node* node = part_enter(self);
    *result = 0;
    if (node == NULL)
        return GONE;
    const reads_tree* tree = &self->own->reader->now;
    const enum reads_unit by = unit_of(unit);
    const bool caret = self->from == self->to;
    size_t from = 0, to = 0;
    reads_part(tree, node, self->from, by, &from, &to);
    size_t place = caret ? self->from : from;
    *result = move(tree, node, &place, by, count);
    /* A part of a text stays on a unit, and there is none after the end. */
    if (!caret && place == SDL_strlen(node->value) && *result > 0) {
        place = reads_step(tree, node, place, by, true);
        *result -= 1;
    }
    self->from = self->to = place;
    if (!caret)
        reads_part(tree, node, place, by, &self->from, &self->to);
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE part_move_end(ITextRangeProvider* This,
                                               enum TextPatternRangeEndpoint end,
                                               enum TextUnit unit, int count, int* result) {
    text_part* self = PART;
    const reads_node* node = part_enter(self);
    *result = 0;
    if (node == NULL)
        return GONE;
    size_t* place = end_of(self, end);
    *result = move(&self->own->reader->now, node, place, unit_of(unit), count);
    if (self->from > self->to)
        self->from = self->to = *place;
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE part_move_to(ITextRangeProvider* This,
                                              enum TextPatternRangeEndpoint end,
                                              ITextRangeProvider* other,
                                              enum TextPatternRangeEndpoint other_end) {
    text_part* self = PART;
    size_t* place = end_of(self, end);
    *place = *end_of((text_part*)(void*)other, other_end);
    if (self->from > self->to)
        self->from = self->to = *place;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE part_choose(ITextRangeProvider* This) {
    text_part* self = PART;
    if (part_enter(self) == NULL)
        return GONE;
    reader* window = self->own->reader;
    if (window->now.field != self->number)
        reader_ask(window, READER_FOCUS, (float)self->number, 0, NULL);
    reader_ask(window, READER_CHOOSE, (float)self->to, (float)self->from, NULL);
    return leave(self->own, S_OK);
}

static HRESULT STDMETHODCALLTYPE part_no(ITextRangeProvider* This) {
    (void)This;
    return (HRESULT)UIA_E_INVALIDOPERATION;
}

static HRESULT STDMETHODCALLTYPE part_scroll(ITextRangeProvider* This, BOOL top) {
    (void)This;
    (void)top;
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE part_children(ITextRangeProvider* This, SAFEARRAY** result) {
    (void)This;
    return array_of(NULL, result);
}

static ITextRangeProviderVtbl part_calls = {
    part_query,   part_keep,      part_leave,   part_copy,    part_equal,    part_compare,
    part_expand,  part_attribute_find, part_find, part_attribute, part_places, part_element,
    part_words,   part_move,      part_move_end, part_move_to, part_choose,  part_no,
    part_no,      part_scroll,    part_children};

static HRESULT text_new(windows_reader* own, int32_t number, size_t from, size_t to,
                        ITextRangeProvider** result) {
    text_part* self = SDL_calloc(1, sizeof *self);
    *result = NULL;
    if (self == NULL)
        return E_OUTOFMEMORY;
    self->base.lpVtbl = &part_calls;
    self->count = 1;
    self->own = own;
    self->number = number;
    self->from = from;
    self->to = to;
    InterlockedIncrement(&own->count);
    *result = &self->base;
    return S_OK;
}

static const WCHAR property[] = L"FoundationReader";

/* The window of SDL gets a question of UI Automation here, and every other message goes on. */
static LRESULT CALLBACK window_call(HWND window, UINT message, WPARAM first, LPARAM second) {
    windows_reader* own = (windows_reader*)calls.GetPropW(window, property);
    if (own == NULL)
        return calls.DefWindowProcW(window, message, first, second);
    if (message == WM_GETOBJECT && (LONG)second == UiaRootObjectId && own->reader != NULL) {
        if (SDL_SetAtomicInt(&own->listens, 1) == 0)
            reader_ask(own->reader, READER_CAME, 0, 0, NULL);
        element* root = element_new(own, 0);
        if (root != NULL) {
            const LRESULT result =
                calls.UiaReturnRawElementProvider(window, first, second, &root->simple);
            element_leave(root);
            return result;
        }
    }
    return calls.CallWindowProcW(own->before, window, message, first, second);
}

/* The change of a property. The names are made here, and freed after the event. */
static void tell(windows_reader* own, int32_t number, PROPERTYID name, VARIANT before, VARIANT now) {
    element* one = element_new(own, number);
    if (one == NULL)
        return;
    calls.UiaRaiseAutomationPropertyChangedEvent(&one->simple, name, before, now);
    element_leave(one);
}

static void tell_event(windows_reader* own, int32_t number, EVENTID event) {
    element* one = element_new(own, number);
    if (one == NULL)
        return;
    calls.UiaRaiseAutomationEvent(&one->simple, event);
    element_leave(one);
}

static void tell_words(windows_reader* own, int32_t number, PROPERTYID name, const char* now) {
    VARIANT value = variant_words(now);
    tell(own, number, name, (VARIANT){0}, value);
    calls.SysFreeString(V_BSTR(&value));
}

static bool same_children(const reads_tree* a, const reads_tree* b) {
    if (a->count != b->count)
        return false;
    for (size_t at = 0; at < a->count; at++)
        if (a->nodes[at].element != b->nodes[at].element ||
            a->nodes[at].parent != b->nodes[at].parent)
            return false;
    return true;
}

static void tell_node(windows_reader* own, const reads_node* old, const reads_node* node) {
    const uint32_t changed = old->flags ^ node->flags;
    const bool on = is_on(node), wrong = (node->flags & READS_WRONG) != 0;
    if (SDL_strcmp(old->name, node->name) != 0)
        tell_words(own, node->element, UIA_NamePropertyId, node->name);
    if (reads_writes(node->reads) && SDL_strcmp(old->value, node->value) != 0) {
        tell_words(own, node->element, UIA_ValueValuePropertyId, node->value);
        tell_event(own, node->element, UIA_Text_TextChangedEventId);
    }
    if (has_range(node) && old->now != node->now) {
        VARIANT before = {0}, now = {0};
        V_VT(&before) = V_VT(&now) = VT_R8;
        V_R8(&before) = old->now;
        V_R8(&now) = node->now;
        tell(own, node->element, UIA_RangeValueValuePropertyId, before, now);
    }
    if ((changed & READS_WRONG) != 0)
        tell(own, node->element, UIA_IsDataValidForFormPropertyId, variant_bool(wrong),
             variant_bool(!wrong));
    if (is_choice(node) && reads_chosen(old) != reads_chosen(node)) {
        const bool chosen = reads_chosen(node);
        tell(own, node->element, UIA_SelectionItemIsSelectedPropertyId, variant_bool(!chosen),
             variant_bool(chosen));
        if (chosen)
            tell_event(own, node->element, UIA_SelectionItem_ElementSelectedEventId);
    }
    if ((changed & READS_ON) == 0)
        return;
    if (has_toggle(node))
        tell(own, node->element, UIA_ToggleToggleStatePropertyId, variant_number(!on),
             variant_number(on));
    if (reads_opens(node))
        tell(own, node->element, UIA_ExpandCollapseExpandCollapseStatePropertyId,
             variant_number(!on), variant_number(on));
}

void reader_system_changed(reader* self, const reads_tree* before) {
    windows_reader* own = self->system;
    const reads_tree* now = &self->now;
    if (!calls.UiaClientsAreListening())
        return;
    if (!same_children(before, now)) {
        element* root = element_new(own, 0);
        if (root != NULL) {
            calls.UiaRaiseStructureChangedEvent(&root->simple, StructureChangeType_ChildrenInvalidated,
                                                NULL, 0);
            element_leave(root);
        }
    }
    for (size_t at = 0; at < now->count; at++) {
        const reads_node* node = &now->nodes[at];
        const reads_node* old = reads_find(before, node->element);
        const bool speaks = node->reads == READS_STATUS && node->name[0] != 0 && before->count != 0;
        if (old != NULL && old->reads == node->reads)
            tell_node(own, old, node);
        if (speaks && (old == NULL || SDL_strcmp(old->name, node->name) != 0))
            tell_event(own, node->element, UIA_LiveRegionChangedEventId);
    }
    const reads_node *here = focused_of(now), *there = focused_of(before);
    if (here != NULL && self->active && (there == NULL || there->element != here->element))
        tell_event(own, here->element, UIA_AutomationFocusChangedEventId);
    if (now->field != 0 &&
        (now->field != before->field || now->caret != before->caret || now->anchor != before->anchor))
        tell_event(own, now->field, UIA_Text_TextSelectionChangedEventId);
}

void reader_system_active(reader* self, bool active) {
    const reads_node* here = focused_of(&self->now);
    if (active && here != NULL && calls.UiaClientsAreListening())
        tell_event(self->system, here->element, UIA_AutomationFocusChangedEventId);
}

static WNDPROC window_calls(HWND window, WNDPROC with) {
    return (WNDPROC)calls.SetWindowLongPtrW(window, GWLP_WNDPROC, (LONG_PTR)with);
}

void* reader_system_open(reader* self) {
    HWND window = SDL_GetPointerProperty(SDL_GetWindowProperties(self->window),
                                         SDL_PROP_WINDOW_WIN32_HWND_POINTER, NULL);
    if (window == NULL || !calls_load())
        return NULL;
    windows_reader* own = SDL_calloc(1, sizeof *own);
    if (own == NULL)
        return NULL;
    own->count = 1;
    own->lock = SDL_CreateMutex();
    own->reader = self;
    own->window = window;
    self->system = own;
    if (own->lock == NULL || !calls.SetPropW(window, property, own)) {
        own_leave(own);
        self->system = NULL;
        return NULL;
    }
    own->before = window_calls(window, window_call);
    return own;
}

void reader_system_close(reader* self) {
    windows_reader* own = self->system;
    window_calls(own->window, own->before);
    calls.RemovePropW(own->window, property);
    /* The objects of the window are free from now on. */
    calls.UiaReturnRawElementProvider(own->window, 0, 0, NULL);
    SDL_LockMutex(own->lock);
    own->reader = NULL;
    SDL_UnlockMutex(own->lock);
    self->system = NULL;
    own_leave(own);
}

bool reader_system_listens(reader* self) {
    windows_reader* own = self->system;
    return SDL_GetAtomicInt(&own->listens) != 0;
}

#endif

typedef int reader_windows;
