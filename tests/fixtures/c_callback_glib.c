#include <gio/gio.h>
#include <stdint.h>

struct callback_signal {
    void (*invoke)(void *, void *, void *);
    void *data;
    void (*destroy)(void *);
};

static int32_t calls;
static int32_t drops;

void callback_glib_record_call(void) {
    calls++;
}

void callback_glib_record_drop(void) {
    drops++;
}

int32_t callback_glib_read_calls(void) {
    return calls;
}

int32_t callback_glib_read_drops(void) {
    return drops;
}

int32_t callback_use_borrowed(int32_t (*callback)(void *), void *data) {
    return callback(data);
}

static void signal_invoke(GObject *object, GParamSpec *property, gpointer context) {
    struct callback_signal *signal = context;
    signal->invoke(object, property, signal->data);
}

static void signal_destroy(gpointer context, GClosure *closure) {
    (void)closure;
    struct callback_signal *signal = context;
    signal->destroy(signal->data);
    signal->data = NULL;
}

int32_t callback_check_signal(void (*invoke)(void *, void *, void *), void *data,
                              void (*destroy)(void *)) {
    struct callback_signal signal = {invoke, data, destroy};
    GSimpleAction *action = g_simple_action_new("callback-probe", NULL);
    const gulong handler = g_signal_connect_data(action, "notify::enabled", G_CALLBACK(signal_invoke),
                                                  &signal, signal_destroy, 0);
    g_simple_action_set_enabled(action, FALSE);
    g_signal_handler_disconnect(action, handler);
    g_simple_action_set_enabled(action, TRUE);
    g_object_unref(action);
    return signal.data == NULL;
}

void callback_begin_async(GAsyncReadyCallback callback, void *data) {
    GTask *task = g_task_new(NULL, NULL, callback, data);
    g_task_return_boolean(task, TRUE);
    g_object_unref(task);
}
