#ifndef FOUNDATION_RUNTIME_H
#define FOUNDATION_RUNTIME_H

#include "foundation/runtime_core.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct fdn_task fdn_task;
typedef struct fdn_channel fdn_channel;
typedef struct fdn_blocking_job fdn_blocking_job;
typedef struct fdn_reactor_operation fdn_reactor_operation;

typedef enum fdn_task_poll {
    FDN_TASK_PENDING = 0,
    FDN_TASK_READY = 1,
} fdn_task_poll;

typedef fdn_task_poll (*fdn_task_poll_fn)(void *frame, bool cancellation_requested);
typedef void (*fdn_task_move_result_fn)(void *frame, void *result);
typedef void (*fdn_task_drop_frame_fn)(void *frame);
typedef void (*fdn_channel_drop_value_fn)(void *value);
typedef void (*fdn_blocking_work_fn)(void *context);
typedef void (*fdn_reactor_start_fn)(void *context,
                                     fdn_reactor_operation *operation);
typedef void (*fdn_reactor_cancel_fn)(void *context);

typedef enum fdn_channel_status {
    FDN_CHANNEL_PENDING = 0,
    FDN_CHANNEL_READY = 1,
    FDN_CHANNEL_CLOSED = 2,
    FDN_CHANNEL_CANCELLED = 3,
    FDN_CHANNEL_TIMEOUT = 4,
} fdn_channel_status;

typedef enum fdn_channel_select_kind {
    FDN_CHANNEL_SELECT_SEND = 1,
    FDN_CHANNEL_SELECT_RECEIVE = 2,
} fdn_channel_select_kind;

typedef struct fdn_channel_select_case {
    fdn_channel *channel;
    void *value;
    fdn_channel_select_kind kind;
} fdn_channel_select_case;

void *fdn_task_block(size_t size);
fdn_task *fdn_task_spawn_block(void *frame, fdn_task_poll_fn poll,
                               fdn_task_move_result_fn move_result,
                               fdn_task_drop_frame_fn drop_frame);
fdn_task *fdn_task_spawn(void *frame, fdn_task_poll_fn poll,
                         fdn_task_move_result_fn move_result,
                         fdn_task_drop_frame_fn drop_frame);
bool fdn_task_poll_wait(fdn_task **task, void *result);
bool fdn_task_place_enter(uintptr_t *place);
bool fdn_task_place_leave(uintptr_t *place);
void fdn_task_wait(fdn_task **task, void *result);
void fdn_task_drop(fdn_task **task);
bool fdn_task_cancellation_requested(const fdn_task *task);
bool fdn_task_cancellation_enter(bool requested);
void fdn_task_cancellation_leave(bool previous);
bool fdn_task_cancellation_current(void);
size_t fdn_task_live_count(void);
uint64_t foundation_runtime_supervisor_open(void);
void foundation_runtime_supervisor_adopt(uint64_t handle, fdn_task *task);
void foundation_runtime_supervisor_wait(uint64_t handle);
void foundation_runtime_supervisor_cancel(uint64_t handle);
fdn_task *foundation_runtime_supervisor_wait_task(uint64_t handle);
fdn_task *foundation_runtime_supervisor_cancel_task(uint64_t handle);
void foundation_runtime_supervisor_release(uint64_t handle);
uint64_t foundation_runtime_supervisor_live_count(void);
uint64_t foundation_runtime_pool_open(uint64_t workers);
void foundation_runtime_pool_submit(uint64_t handle, fdn_task *task);
void foundation_runtime_pool_wait(uint64_t handle);
void foundation_runtime_pool_cancel(uint64_t handle);
void foundation_runtime_pool_release(uint64_t handle);
uint64_t foundation_runtime_pool_live_count(void);
bool fdn_blocking_poll(fdn_blocking_job **job, void *context,
                       fdn_blocking_work_fn work);
/* For work of the runtime itself that goes on after a signal and never enters the program. The
   thread that waits does it when it could only sleep meanwhile. */
bool fdn_blocking_poll_own(fdn_blocking_job **job, void *context,
                           fdn_blocking_work_fn work);
size_t fdn_blocking_live_jobs(void);
bool fdn_reactor_poll(fdn_reactor_operation **operation, void *context,
                      fdn_reactor_start_fn start, fdn_reactor_cancel_fn cancel,
                      int32_t *status);
void fdn_reactor_complete(fdn_reactor_operation *operation, int32_t status);
size_t fdn_reactor_live_operations(void);

void fdn_channel_open(size_t value_size, size_t capacity,
                      fdn_channel_drop_value_fn drop_value, fdn_channel **sender,
                      fdn_channel **receiver);
fdn_channel *fdn_channel_clone_sender(fdn_channel *sender);
fdn_channel *fdn_channel_clone_receiver(fdn_channel *receiver);
void fdn_channel_drop_sender(fdn_channel **sender);
void fdn_channel_drop_receiver(fdn_channel **receiver);
fdn_channel_status fdn_channel_poll_send(fdn_channel *sender, void *value);
fdn_channel_status fdn_channel_poll_receive(fdn_channel *receiver, void *value);
fdn_channel_status fdn_channel_poll_select(
    void *context, const fdn_channel_select_case *cases, size_t count,
    uint64_t deadline_nanoseconds, size_t *selected);
uint64_t fdn_monotonic_nanoseconds(void);
void fdn_retry_wait(uint32_t retry_index);
size_t fdn_channel_live_count(void);
int32_t foundation_runtime_env_read(const fdn_string *name, fdn_string *value);
int32_t foundation_runtime_env_set(const fdn_string *name, const fdn_string *value);
void foundation_runtime_system_architecture(fdn_string *architecture);
int32_t foundation_runtime_system_info(fdn_string *hostname,
                                       fdn_string *architecture,
                                       uint64_t *logical_cpus);
int32_t foundation_runtime_guard_roles_open(uint64_t limit, uint64_t *result);
int32_t foundation_runtime_guard_roles_add(uint64_t handle, const fdn_string *role);
bool foundation_runtime_guard_roles_has(uint64_t handle, const fdn_string *role);
int32_t foundation_runtime_guard_roles_count(uint64_t handle, uint64_t *result);
int32_t foundation_runtime_guard_roles_at(uint64_t handle, uint64_t index,
                                          fdn_string *result);
void foundation_runtime_guard_roles_close(uint64_t *handle);
int32_t foundation_runtime_guard_relationships_open(uint64_t limit, uint64_t *result);
int32_t foundation_runtime_guard_relationships_add(uint64_t handle,
                                                   const fdn_string *identity,
                                                   const fdn_string *role);
int32_t foundation_runtime_guard_relationships_roles(uint64_t handle,
                                                     const fdn_string *identity,
                                                     uint64_t *result);
void foundation_runtime_guard_relationships_close(uint64_t *handle);
fdn_string foundation_runtime_format_f32(float value);
fdn_string foundation_runtime_format_f64(double value);
fdn_string foundation_runtime_format_f64_fixed(double value, uint32_t decimals);
fdn_string foundation_runtime_format_f64_general(double value, uint32_t digits);
fdn_string foundation_runtime_format_f64_shortest(double value);
int64_t foundation_runtime_f64_to_i64(double value);
double foundation_runtime_f64_from_i64(int64_t value);
double foundation_runtime_f64_from_u64(uint64_t value);
/* results must have space for eight values. */
int32_t foundation_runtime_parse_u64_records(const fdn_string *value, uint8_t separator,
                                             uint64_t *offset, uint64_t *results,
                                             size_t *count);
int32_t foundation_runtime_parse_f32(const fdn_string *value, float *result);
int32_t foundation_runtime_parse_f64(const fdn_string *value, double *result);
/* Reads the number at the start and returns how many bytes it takes, or zero. */
uint64_t foundation_runtime_parse_f64_prefix(const fdn_string *value, double *result);
uint64_t foundation_runtime_bytes_from_text(const fdn_string *value);
int32_t foundation_runtime_bytes_random(uint64_t length, uint64_t *result);
int32_t foundation_runtime_bytes_copy(uint64_t handle, uint64_t *result);
int32_t foundation_runtime_bytes_copy_sdk(uint64_t handle, uint64_t *result);
int32_t foundation_runtime_bytes_replace_copy(uint64_t *handle, uint64_t source_handle);
/* A result of 1 requests the regular copy path. Allocation failures use fdn_panic_allocation. */
int32_t foundation_runtime_bytes_try_copy_small(uint64_t handle, uint64_t *result);
/* The first byte of a value and how many there are, or a null pointer when it is closed. */
const uint8_t *foundation_runtime_bytes_view(uint64_t handle, uint64_t *length);
/* Takes over memory that the runtime allocated. */
uint64_t foundation_runtime_bytes_take_raw(uint8_t *source, uint64_t length, uint64_t room);
int32_t foundation_runtime_bytes_copy_from_raw(const uint8_t *source,
                                               uint64_t length,
                                               uint64_t *result);
int32_t foundation_runtime_bytes_copy_to_raw(uint64_t handle,
                                             uint8_t *destination,
                                             uint64_t capacity);
int32_t foundation_runtime_bytes_length(uint64_t handle, uint64_t *result);
int32_t foundation_runtime_bytes_at(uint64_t handle, uint64_t index, uint64_t *result);
int32_t foundation_runtime_bytes_to_text(uint64_t handle, fdn_string *result);
int32_t foundation_runtime_bytes_slice(uint64_t handle, uint64_t start, uint64_t end,
                                       uint64_t *result);
void foundation_runtime_bytes_close(uint64_t *handle);
int32_t foundation_runtime_bytes_builder_open(uint64_t limit, uint64_t *result);
int32_t foundation_runtime_bytes_builder_length(uint64_t handle, uint64_t *result);
int32_t foundation_runtime_bytes_builder_append_byte(uint64_t handle, uint64_t value);
int32_t foundation_runtime_bytes_builder_append(uint64_t handle, uint64_t value);
int32_t foundation_runtime_bytes_builder_append_text(uint64_t handle, const fdn_string *value);
int32_t foundation_runtime_bytes_builder_set_byte(uint64_t handle, uint64_t index,
                                                  uint64_t value);
int32_t foundation_runtime_bytes_builder_finish(uint64_t *handle, uint64_t *result);
void foundation_runtime_bytes_builder_close(uint64_t *handle);
int32_t foundation_runtime_base64url_encode(uint64_t handle, fdn_string *result);
int32_t foundation_runtime_base64url_decode(const fdn_string *value, uint64_t *result);
int32_t foundation_runtime_base64_encode(uint64_t handle, fdn_string *result);
int32_t foundation_runtime_base64_decode(const fdn_string *value, uint64_t *result);
int32_t foundation_runtime_base64_decode_sdk(const fdn_string *value, uint64_t *result);
int32_t foundation_runtime_base64_try_decode_small(const fdn_string *value, uint64_t *result);
int32_t foundation_runtime_hmac_sha256(uint64_t key_handle, uint64_t value_handle,
                                       uint64_t *result);
int32_t foundation_runtime_pbkdf2_sha256(uint64_t password_handle, uint64_t salt_handle,
                                        uint64_t iterations, uint64_t *result);
int32_t foundation_runtime_sha256_sum(uint64_t handle, uint8_t *result);
int32_t foundation_runtime_sha256_sum_sdk(uint64_t handle, uint8_t *result);
uint64_t foundation_runtime_sha256_open(void);
int32_t foundation_runtime_sha256_update_text(uint64_t handle,
                                              const fdn_string *value);
int32_t foundation_runtime_sha256_update_bytes(uint64_t handle,
                                               uint64_t value_handle);
int32_t foundation_runtime_sha256_finish(uint64_t *handle, uint64_t *result);
void foundation_runtime_sha256_close(uint64_t *handle);
bool foundation_runtime_bytes_constant_time_equal(uint64_t left_handle,
                                                  uint64_t right_handle);
typedef int32_t (*fdn_wamr_host_dispatch_fn)(void* context, const fdn_string* capability,
                                             const fdn_string* operation, const uint8_t* input,
                                             size_t input_length, uint8_t** response,
                                             size_t* response_length, uint8_t** error,
                                             size_t* error_length);
/* The callback owns input_handle. On success it transfers output_handle back. */
typedef int32_t (*fdn_wamr_capability_fn)(uint64_t context, const fdn_string* operation,
                                          uint64_t input_handle, uint64_t* output_handle);
bool foundation_runtime_wamr_wait_idle(void);
int32_t foundation_runtime_wamr_engine_open(const fdn_string* adapter_path, uint64_t* handle);
int32_t foundation_runtime_wamr_engine_close(uint64_t* handle);
int32_t foundation_runtime_wamr_module_open(uint64_t engine_handle, const fdn_string* path,
                                            uint64_t payload_limit, uint64_t* handle);
int32_t foundation_runtime_wamr_module_allow_read(uint64_t handle, const fdn_string* path);
int32_t foundation_runtime_wamr_module_allow_write(uint64_t handle, const fdn_string* path);
int32_t foundation_runtime_wamr_module_set_environment(uint64_t handle, const fdn_string* key,
                                                       const fdn_string* value);
int32_t foundation_runtime_wamr_module_add_argument(uint64_t handle, const fdn_string* value);
int32_t foundation_runtime_wamr_module_declare_capability(uint64_t handle, const fdn_string* name);
int32_t foundation_runtime_wamr_module_add_capability(uint64_t handle, const fdn_string* name,
                                                      uint64_t context,
                                                      fdn_wamr_capability_fn handler);
int32_t foundation_runtime_wamr_module_prepare(uint64_t handle);
int32_t foundation_runtime_wamr_module_prepare_timed(uint64_t handle, uint64_t timeout_nanoseconds);
int32_t foundation_runtime_wamr_module_metadata(uint64_t handle, uint64_t* output_handle);
int32_t foundation_runtime_wamr_module_metadata_timed(uint64_t handle, uint64_t timeout_nanoseconds,
                                                      uint64_t* output_handle);
int32_t foundation_runtime_wamr_module_start(uint64_t handle);
int32_t foundation_runtime_wamr_module_start_timed(uint64_t handle, uint64_t timeout_nanoseconds);
int32_t foundation_runtime_wamr_module_stop(uint64_t handle);
int32_t foundation_runtime_wamr_module_stop_timed(uint64_t handle, uint64_t timeout_nanoseconds);
int32_t foundation_runtime_wamr_module_cancel(uint64_t handle);
int32_t foundation_runtime_wamr_module_call(uint64_t handle, const fdn_string* method,
                                            uint64_t input_handle, uint64_t timeout_nanoseconds,
                                            uint64_t* output_handle);
int32_t foundation_runtime_wamr_module_close(uint64_t* handle);
int32_t foundation_runtime_aes256_gcm_encrypt(uint64_t key_handle,
                                              uint64_t value_handle,
                                              const fdn_string *associated_data,
                                              uint64_t *result);
int32_t foundation_runtime_aes256_gcm_decrypt(uint64_t key_handle,
                                              uint64_t value_handle,
                                              const fdn_string *associated_data,
                                              uint64_t *result);
uint64_t foundation_runtime_secret_memory_open(void);
uint64_t foundation_runtime_secret_memory_retain(uint64_t handle);
int32_t foundation_runtime_secret_memory_set(uint64_t handle,
                                             const fdn_string *key,
                                             uint64_t value_handle);
int32_t foundation_runtime_secret_memory_get(uint64_t handle,
                                             const fdn_string *key,
                                             uint64_t *result);
int32_t foundation_runtime_secret_memory_delete(uint64_t handle,
                                                const fdn_string *key);
void foundation_runtime_secret_memory_close(uint64_t *handle);
uint64_t foundation_runtime_time_unix_seconds(void);
uint64_t foundation_runtime_time_monotonic_nanoseconds(void);
int32_t foundation_runtime_time_format_utc(uint64_t unix_seconds, fdn_string *result);
int32_t foundation_runtime_time_parse_duration(const fdn_string *value, int64_t *result);
bool foundation_runtime_resiliency_finite(double value);
int32_t foundation_runtime_resiliency_retry_delay(
    int64_t initial_nanoseconds, int64_t max_nanoseconds, double factor,
    double jitter, uint64_t attempt, int64_t *result);
uint64_t foundation_runtime_bulkhead_open(uint64_t max_concurrent,
                                          uint64_t max_queue);
void foundation_runtime_bulkhead_retain(uint64_t handle);
void foundation_runtime_bulkhead_release(uint64_t handle);
void foundation_runtime_bulkhead_acquire(uint64_t handle,
                                         fdn_reactor_operation *operation);
void foundation_runtime_bulkhead_cancel(fdn_reactor_operation *operation);
void foundation_runtime_bulkhead_permit_release(uint64_t handle);
uint64_t foundation_runtime_bulkhead_live_handles(void);
uint64_t foundation_runtime_bulkhead_live_waiters(void);
void foundation_runtime_uuid_v4(uint64_t *high, uint64_t *low);
void foundation_runtime_uuid_v7(uint64_t *high, uint64_t *low);
uint64_t foundation_runtime_cancellation_open(void);
uint64_t foundation_runtime_cancellation_retain(uint64_t handle);
void foundation_runtime_cancellation_request(uint64_t handle);
bool foundation_runtime_cancellation_requested(uint64_t handle);
void foundation_runtime_cancellation_release(uint64_t handle);
uint64_t foundation_runtime_cancellation_live_states(void);
int32_t foundation_runtime_fs_open_lines(const fdn_string *path, uint64_t *handle);
int32_t foundation_runtime_fs_next_line(uint64_t handle, fdn_string *line);
int32_t foundation_runtime_fs_next_line_limited(uint64_t handle, uint64_t max_length,
                                                fdn_string *line);
int32_t foundation_runtime_fs_close(uint64_t handle);
int32_t foundation_runtime_fs_size(const fdn_string *path, uint64_t *size);
uint64_t foundation_runtime_fs_live_handles(void);
int32_t foundation_runtime_fs_open_directory(const fdn_string *path, uint64_t *handle);
int32_t foundation_runtime_fs_next_directory(uint64_t handle, fdn_string *name);
int32_t foundation_runtime_fs_close_directory(uint64_t handle);
int32_t foundation_runtime_fs_is_directory(const fdn_string *path, bool *result);
int32_t foundation_runtime_fs_modified(const fdn_string *path, uint64_t *unix_seconds);
int32_t foundation_runtime_fs_read_text_limited(const fdn_string *path, uint64_t max_length,
                                                fdn_string *result);
int32_t foundation_runtime_fs_read_private_text_limited(const fdn_string *path,
                                                        uint64_t max_length,
                                                        fdn_string *result);
int32_t foundation_runtime_fs_create_private_directory(const fdn_string *path);
int32_t foundation_runtime_fs_write_private_text_atomic(const fdn_string *path,
                                                        const fdn_string *value,
                                                        uint64_t max_length);
int32_t foundation_runtime_fs_delete_private_file(const fdn_string *path);
int32_t foundation_runtime_fs_read_text_sync_limited(const fdn_string *path,
                                                     uint64_t max_length,
                                                     fdn_string *result);
int32_t foundation_runtime_fs_read_bytes_sync_limited(const fdn_string *path,
                                                      uint64_t max_length,
                                                      uint64_t *result);
/* Reads into the room that data has. A longer file is not read, and length tells its size. */
int32_t foundation_runtime_fs_read_into_sync_limited(const fdn_string *path,
                                                     uint64_t max_length,
                                                     void *data, size_t room,
                                                     size_t *length);
/* The same for a part that starts at a position and ends with the file or after max_length bytes. */
int32_t foundation_runtime_fs_read_part_sync(const fdn_string *path, uint64_t start,
                                             uint64_t max_length, void *data, size_t room,
                                             size_t *length);
int32_t foundation_runtime_fs_write_text_atomic(const fdn_string *path,
                                                const fdn_string *value,
                                                uint64_t max_length);
int32_t foundation_runtime_fs_create_directory_tree(const fdn_string *path);
int32_t foundation_runtime_fs_exists(const fdn_string *path, bool *result);
int32_t foundation_runtime_fs_kind(const fdn_string *path, uint32_t *kind);
int32_t foundation_runtime_fs_read_link(const fdn_string *path,
                                        uint64_t max_length,
                                        fdn_string *target);
int32_t foundation_runtime_fs_canonicalize(const fdn_string *path,
                                           fdn_string *result);
int32_t foundation_runtime_fs_rename(const fdn_string *source,
                                     const fdn_string *destination);
int32_t foundation_runtime_fs_replace(const fdn_string *source,
                                      const fdn_string *destination);
int32_t foundation_runtime_fs_copy_file(const fdn_string *source,
                                        const fdn_string *destination);
int32_t foundation_runtime_fs_remove_file(const fdn_string *path);
int32_t foundation_runtime_fs_remove_empty_directory(const fdn_string *path);
int32_t foundation_runtime_fs_remove_tree(const fdn_string *path,
                                          uint64_t max_entries,
                                          uint64_t max_depth);
int32_t foundation_runtime_fs_create_temp_directory(const fdn_string *parent,
                                                    const fdn_string *prefix,
                                                    fdn_string *result);
int32_t foundation_runtime_fs_create_temp_file(const fdn_string *parent,
                                               const fdn_string *prefix,
                                               fdn_string *result);
int32_t foundation_runtime_fs_is_executable(const fdn_string *path,
                                            bool *result);
int32_t foundation_runtime_fs_set_executable(const fdn_string *path,
                                             bool executable);
int32_t foundation_runtime_io_write_stdout_text(const fdn_string *value);
int32_t foundation_runtime_io_write_stderr_text(const fdn_string *value);
int32_t foundation_runtime_io_write_stdout_bytes(uint64_t handle);
int32_t foundation_runtime_io_write_stderr_bytes(uint64_t handle);
int32_t foundation_runtime_io_read_stdin_line(fdn_string *result, bool *eof);
int32_t foundation_runtime_io_read_stdin_bytes(uint64_t limit, uint64_t *result);
uint64_t foundation_runtime_fs_live_directories(void);
int32_t foundation_runtime_fs_tree_open(const fdn_string *path,
                                        uint64_t max_entries,
                                        uint64_t max_path_length,
                                        uint64_t *handle);
int32_t foundation_runtime_fs_tree_open_identities(const fdn_string *path,
                                                   uint64_t max_entries,
                                                   uint64_t max_path_length,
                                                   uint64_t *handle);
bool foundation_runtime_fs_tree_current_identity(uint64_t handle, fdn_string *output);
int32_t foundation_runtime_fs_tree_next(uint64_t handle, fdn_string *path,
                                        uint32_t *kind, bool *executable,
                                        uint64_t *size);
int32_t foundation_runtime_fs_tree_next_metadata(
    uint64_t handle, fdn_string *path, uint32_t *kind, bool *executable,
    uint64_t *size, uint32_t *permissions, uint64_t *modified);
int32_t foundation_runtime_fs_tree_read(uint64_t handle,
                                        const fdn_string *relative_path,
                                        uint64_t max_length,
                                        uint64_t *bytes_handle);
int32_t foundation_runtime_fs_tree_read_symbolic_link(
    uint64_t handle, const fdn_string *relative_path, uint64_t max_length,
    fdn_string *target, bool *directory);
int32_t foundation_runtime_fs_tree_close(uint64_t *handle);
int32_t foundation_runtime_fs_root_open(const fdn_string *path,
                                        uint64_t *handle);
int32_t foundation_runtime_fs_root_create_directory(
    uint64_t handle, const fdn_string *relative_path);
int32_t foundation_runtime_fs_root_create_directory_entry(
    uint64_t handle, const fdn_string *relative_path,
    uint32_t permissions);
int32_t foundation_runtime_fs_root_write_file(
    uint64_t handle, const fdn_string *relative_path, uint64_t bytes_handle,
    uint32_t permissions);
int32_t foundation_runtime_fs_root_write_cache_file(
    uint64_t handle, const fdn_string *relative_path, uint64_t bytes_handle);
int32_t foundation_runtime_fs_root_create_symbolic_link(
    uint64_t handle, const fdn_string *relative_path,
    const fdn_string *target, bool directory);
int32_t foundation_runtime_fs_root_remove_file(
    uint64_t handle, const fdn_string *relative_path);
int32_t foundation_runtime_fs_root_remove_empty_directory(
    uint64_t handle, const fdn_string *relative_path);
int32_t foundation_runtime_fs_root_rename(
    uint64_t handle, const fdn_string *source,
    const fdn_string *destination);
int32_t foundation_runtime_fs_root_set_permissions(
    uint64_t handle, const fdn_string *relative_path, uint32_t permissions);
int32_t foundation_runtime_fs_root_set_modified(
    uint64_t handle, const fdn_string *relative_path, uint64_t modified);
int32_t foundation_runtime_fs_root_close(uint64_t *handle);
int32_t foundation_runtime_fs_file_open(const fdn_string *path,
                                        uint32_t mode,
                                        uint64_t *handle);
int32_t foundation_runtime_fs_root_file_open(uint64_t root_handle,
                                             const fdn_string *path,
                                             uint32_t mode,
                                             uint64_t *handle);
int32_t foundation_runtime_fs_file_read(uint64_t handle,
                                        uint64_t limit,
                                        uint64_t *bytes_handle);
int32_t foundation_runtime_fs_file_write(uint64_t handle,
                                         uint64_t bytes_handle);
int32_t foundation_runtime_fs_file_seek(uint64_t handle, uint64_t offset);
int32_t foundation_runtime_fs_file_resize(uint64_t handle, uint64_t size);
int32_t foundation_runtime_fs_file_size(uint64_t handle, uint64_t *size);
int32_t foundation_runtime_fs_file_sync(uint64_t handle);
int32_t foundation_runtime_fs_file_close(uint64_t *handle);
void foundation_runtime_fs_watch_start(const fdn_string* path, uint64_t interval_milliseconds,
                                       uint32_t* kind, fdn_string* event_path,
                                       fdn_reactor_operation* operation);
void foundation_runtime_fs_watch_cancel(fdn_reactor_operation* operation);
uint64_t foundation_runtime_fs_watch_live_jobs(void);
int32_t foundation_runtime_process_open(const fdn_string *program,
                                        uint64_t output_limit,
                                        bool inherit_environment,
                                        uint64_t *handle);
int32_t foundation_runtime_process_add_argument(uint64_t handle,
                                                const fdn_string *argument);
int32_t foundation_runtime_process_set_working_directory(
    uint64_t handle, const fdn_string *working_directory);
int32_t foundation_runtime_process_set_redirections(
    uint64_t handle, const fdn_string *input, const fdn_string *output,
    const fdn_string *error, bool append_output, bool append_error);
int32_t foundation_runtime_process_add_environment(uint64_t handle,
                                                   const fdn_string *entry);
void foundation_runtime_shell_record_status(int32_t status);
int32_t foundation_runtime_shell_status(void);
int32_t foundation_runtime_shell_take_status(void);
int32_t foundation_runtime_process_replace(uint64_t handle);
int32_t foundation_runtime_process_run_foreground(uint64_t handle, int32_t *exit_code);
int32_t foundation_runtime_process_run_redirected(
    uint64_t handle, const fdn_string *input, const fdn_string *output,
    const fdn_string *error, bool append, int32_t *exit_code);
uint64_t foundation_runtime_process_pipeline_open(uint64_t count);
void foundation_runtime_process_pipeline_set(uint64_t handle, uint64_t index, uint64_t process);
int32_t foundation_runtime_process_pipeline_run(uint64_t handle);
int32_t foundation_runtime_process_pipeline_exit(uint64_t handle, uint64_t index);
void foundation_runtime_process_pipeline_close(uint64_t handle);
int32_t foundation_runtime_process_run_pipe(uint64_t producer, uint64_t consumer,
                                            int32_t *producer_exit, int32_t *consumer_exit);
int32_t foundation_runtime_process_run(uint64_t handle, int32_t *exit_code,
                                       uint64_t *stdout_handle,
                                       uint64_t *stderr_handle);
int32_t foundation_runtime_process_stream_start(uint64_t process_handle,
                                                uint64_t *input,
                                                uint64_t *output,
                                                uint64_t *error,
                                                uint64_t *controller,
                                                uint64_t *waiter);
int32_t foundation_runtime_process_stream_read(uint64_t handle, uint64_t limit,
                                               uint64_t *result);
int32_t foundation_runtime_process_stream_read_line(uint64_t handle,
                                                    uint64_t limit,
                                                    uint64_t *result);
int32_t foundation_runtime_process_stream_write(uint64_t handle,
                                                uint64_t bytes_handle);
int32_t foundation_runtime_process_stream_wait(uint64_t handle,
                                               int32_t *exit_code);
void foundation_runtime_process_stream_abort(uint64_t handle);
void foundation_runtime_process_stream_close(uint64_t handle);
uint64_t foundation_runtime_process_stream_live_handles(void);
uint64_t foundation_runtime_process_current_id(void);
uint64_t foundation_runtime_process_peak_rss(void);
int32_t foundation_runtime_process_executable(fdn_string *result);
int32_t foundation_runtime_process_working_directory(fdn_string *result);
int32_t foundation_runtime_process_change_working_directory(const fdn_string *directory);
void foundation_runtime_process_close(uint64_t *handle);
uint64_t foundation_runtime_process_live_handles(void);
int32_t foundation_runtime_process_pty_start(uint64_t process_handle, uint16_t columns,
                                             uint16_t rows, uint64_t *reader,
                                             uint64_t *writer, uint64_t *controller,
                                             uint64_t *waiter);
int32_t foundation_runtime_process_pty_read(uint64_t handle, uint64_t limit,
                                            uint64_t *result);
int32_t foundation_runtime_process_pty_write(uint64_t handle,
                                             uint64_t bytes_handle);
int32_t foundation_runtime_process_pty_resize(uint64_t handle, uint16_t columns,
                                              uint16_t rows);
int32_t foundation_runtime_process_pty_wait(uint64_t handle,
                                            int32_t *exit_code);
void foundation_runtime_process_pty_abort(uint64_t handle);
void foundation_runtime_process_pty_reader_close(uint64_t handle);
void foundation_runtime_process_pty_writer_close(uint64_t handle);
void foundation_runtime_process_pty_controller_close(uint64_t handle);
void foundation_runtime_process_pty_waiter_close(uint64_t handle);
uint64_t foundation_runtime_process_pty_live_handles(void);
int32_t foundation_runtime_terminal_open(uint64_t *reader, uint64_t *controller,
                                         uint16_t *columns, uint16_t *rows);
int32_t foundation_runtime_terminal_read(uint64_t reader, uint64_t limit,
                                         uint32_t *kind, uint16_t *columns,
                                         uint16_t *rows, uint64_t *value);
int32_t foundation_runtime_terminal_read_edit(uint64_t reader, uint64_t limit,
                                              uint32_t *kind, uint16_t *columns,
                                              uint16_t *rows, uint64_t *value);
void foundation_runtime_terminal_abort(uint64_t controller);
void foundation_runtime_terminal_reader_close(uint64_t reader);
void foundation_runtime_terminal_controller_close(uint64_t controller);
uint64_t foundation_runtime_terminal_live_handles(void);
int32_t foundation_runtime_desktop_capture_open(uint64_t *handle,
                                                uint64_t *width,
                                                uint64_t *height);
int32_t foundation_runtime_desktop_capture_frame(uint64_t handle,
                                                 uint64_t *bytes_handle);
void foundation_runtime_desktop_capture_close(uint64_t *handle);
uint64_t foundation_runtime_desktop_capture_live_handles(void);
int32_t foundation_runtime_desktop_input_open(uint64_t *handle);
int32_t foundation_runtime_desktop_input_move(uint64_t handle,
                                              uint64_t x,
                                              uint64_t y);
int32_t foundation_runtime_desktop_input_button(uint64_t handle,
                                                uint64_t button,
                                                bool down);
int32_t foundation_runtime_desktop_input_key(uint64_t handle,
                                             uint64_t key,
                                             bool down);
int32_t foundation_runtime_desktop_input_scroll(uint64_t handle,
                                                int64_t delta);
void foundation_runtime_desktop_input_close(uint64_t *handle);
uint64_t foundation_runtime_desktop_input_live_handles(void);
int32_t foundation_runtime_net_resolve(const fdn_string *host, uint64_t port,
                                       uint64_t *addresses);
void foundation_runtime_net_addresses_close(uint64_t addresses);
int32_t foundation_runtime_net_listen(const fdn_string *address, uint64_t port,
                                      uint64_t backlog, uint64_t *listener,
                                      uint64_t *bound_port);
int32_t foundation_runtime_net_local_listen(const fdn_string *path,
                                            uint64_t backlog,
                                            uint64_t *listener);
int32_t foundation_runtime_net_local_dial(const fdn_string *path,
                                          uint64_t *connection);
int32_t foundation_runtime_net_listener_control(uint64_t listener, uint64_t* controller);
void foundation_runtime_net_listener_close(uint64_t listener);
void foundation_runtime_net_listener_controller_close(uint64_t controller);
void foundation_runtime_net_listener_controller_release(uint64_t controller);
void foundation_runtime_net_accept_start(uint64_t listener, uint64_t *connection,
                                         fdn_reactor_operation *operation);
void foundation_runtime_net_accept_cancel(fdn_reactor_operation *operation);
void foundation_runtime_net_connect_start(uint64_t addresses, uint64_t *connection,
                                          fdn_reactor_operation *operation);
void foundation_runtime_net_connect_until_start(
    uint64_t addresses, uint64_t deadline, uint64_t *connection,
    fdn_reactor_operation *operation);
void foundation_runtime_net_connect_cancel(fdn_reactor_operation *operation);
int32_t foundation_runtime_net_peer_address(uint64_t connection,
                                            fdn_string *address);
int32_t foundation_runtime_net_connection_take_socket(uint64_t connection,
                                                      uint64_t *socket);
int32_t foundation_runtime_net_split(uint64_t connection, uint64_t *reader,
                                     uint64_t *writer);
int32_t foundation_runtime_net_split_controlled(uint64_t connection,
                                                uint64_t *reader,
                                                uint64_t *writer,
                                                uint64_t *controller);
void foundation_runtime_net_connection_close(uint64_t connection);
void foundation_runtime_net_reader_close(uint64_t reader);
void foundation_runtime_net_writer_close(uint64_t writer);
void foundation_runtime_net_controller_close(uint64_t controller);
void foundation_runtime_net_controller_abort(uint64_t controller);
/* Reads lines with their breaks up to an empty one, at most `most` of them. */
void foundation_runtime_net_read_lines_until_start(uint64_t reader, uint64_t limit, uint64_t most,
                                                   uint64_t deadline, fdn_string *lines,
                                                   fdn_reactor_operation *operation);
void foundation_runtime_net_read_line_start(uint64_t reader, uint64_t limit,
                                            fdn_string *line,
                                            fdn_reactor_operation *operation);
void foundation_runtime_net_read_line_until_start(
    uint64_t reader, uint64_t limit, uint64_t deadline, fdn_string *line,
    fdn_reactor_operation *operation);
void foundation_runtime_net_read_line_cancel(fdn_reactor_operation *operation);
void foundation_runtime_net_read_exact_start(uint64_t reader, uint64_t length,
                                             fdn_string *text,
                                             fdn_reactor_operation *operation);
void foundation_runtime_net_read_exact_until_start(
    uint64_t reader, uint64_t length, uint64_t deadline, fdn_string *text,
    fdn_reactor_operation *operation);
void foundation_runtime_net_read_exact_cancel(fdn_reactor_operation *operation);
void foundation_runtime_net_read_exact_bytes_start(
    uint64_t reader, uint64_t length, uint64_t *bytes,
    fdn_reactor_operation *operation);
void foundation_runtime_net_read_exact_bytes_until_start(
    uint64_t reader, uint64_t length, uint64_t deadline, uint64_t *bytes,
    fdn_reactor_operation *operation);
void foundation_runtime_net_read_some_bytes_start(
    uint64_t reader, uint64_t limit, uint64_t *bytes,
    fdn_reactor_operation *operation);
void foundation_runtime_net_read_some_bytes_until_start(
    uint64_t reader, uint64_t limit, uint64_t deadline, uint64_t *bytes,
    fdn_reactor_operation *operation);
void foundation_runtime_net_read_some_bytes_cancel(
    fdn_reactor_operation *operation);
void foundation_runtime_net_write_all_start(uint64_t writer, const fdn_string *text,
                                            fdn_reactor_operation *operation);
void foundation_runtime_net_write_all_until_start(
    uint64_t writer, const fdn_string *text, uint64_t deadline,
    fdn_reactor_operation *operation);
void foundation_runtime_net_write_all_cancel(fdn_reactor_operation *operation);
uint64_t foundation_runtime_net_write_ready(uint64_t writer, const uint8_t *data, uint64_t length);
void foundation_runtime_net_write_all_bytes_start(
    uint64_t writer, uint64_t bytes, fdn_reactor_operation *operation);
void foundation_runtime_net_write_all_bytes_until_start(
    uint64_t writer, uint64_t bytes, uint64_t deadline,
    fdn_reactor_operation *operation);
int32_t foundation_runtime_net_datagram_open(const fdn_string *address,
                                             uint64_t port, bool reuse,
                                             uint64_t *handle,
                                             uint64_t *bound_port);
int32_t foundation_runtime_net_datagram_join_ipv4(uint64_t handle,
                                                  const fdn_string *group);
int32_t foundation_runtime_net_datagram_send(uint64_t handle,
                                             const fdn_string *host,
                                             uint64_t port,
                                             uint64_t bytes_handle);
int32_t foundation_runtime_net_datagram_receive(
    uint64_t handle, uint64_t limit, uint64_t deadline,
    uint64_t *bytes_handle, fdn_string *address, uint64_t *port);
void foundation_runtime_net_datagram_close(uint64_t *handle);
/* Takes the handle and gives three owners that may live on different threads, each closed once. One
   thread at a time uses each of them, and a receiver has one receive at a time. A failure leaves
   the handle with the caller. six tells whether the socket is one of IPv6. */
int32_t foundation_runtime_net_datagram_split_controlled(uint64_t *handle, uint64_t *sender,
                                                         uint64_t *receiver,
                                                         uint64_t *controller, bool *six);
/* The last of the sender and the receiver closes the socket. */
void foundation_runtime_net_datagram_sender_close(uint64_t sender);
void foundation_runtime_net_datagram_receiver_close(uint64_t receiver);
void foundation_runtime_net_datagram_controller_close(uint64_t controller);
/* Ends a receive that waits on any thread, and every later send and receive, as closed. It releases
   the controller. */
void foundation_runtime_net_datagram_controller_abort(uint64_t controller);
/* A peer is an address and a port in plain numbers. An address of IPv6 has its halves in high and
   low, one of IPv4 has all its bits in low. The functions refuse numbers that are no address. */
/* Gives the peer of a host in numbers, or the status of a failed lookup for any other host. */
int32_t foundation_runtime_net_peer_numeric(const fdn_string *host, uint64_t port, bool six,
                                            uint64_t *high, uint64_t *low);
/* Looks a host up, which may block the thread. */
int32_t foundation_runtime_net_peer_resolve(const fdn_string *host, uint64_t port, bool six,
                                            uint64_t *high, uint64_t *low, uint32_t *zone);
/* Replaces the text with the numeric address, which the caller drops. */
int32_t foundation_runtime_net_peer_text(uint64_t high, uint64_t low, uint32_t zone, bool six,
                                         fdn_string *address);
/* Sends at once or not at all, and reads the data during the call only. 14 means that the system
   has no room now. A failure leaves the sender open. */
int32_t foundation_runtime_net_datagram_send_ready(uint64_t sender, uint64_t high, uint64_t low,
                                                   uint64_t port, uint32_t zone, bool six,
                                                   const uint8_t *data, uint64_t length);
/* Gives one datagram of at most limit bytes, which the caller closes, and who sent it. The receiver
   and every place stay with the operation until it completes. */
void foundation_runtime_net_datagram_receive_until_start(
    uint64_t receiver, uint64_t limit, uint64_t deadline, uint64_t *bytes, uint64_t *high,
    uint64_t *low, uint64_t *port, uint32_t *zone, bool *six, fdn_reactor_operation *operation);
void foundation_runtime_net_datagram_receive_cancel(fdn_reactor_operation *operation);
int32_t foundation_runtime_net_local_addresses_open(bool include_loopback,
                                                    uint64_t *handle,
                                                    uint64_t *count);
int32_t foundation_runtime_net_local_address_at(uint64_t handle,
                                                uint64_t index,
                                                fdn_string *address);
void foundation_runtime_net_local_addresses_close(uint64_t *handle);
uint64_t foundation_runtime_net_live_addresses(void);
uint64_t foundation_runtime_net_live_listeners(void);
uint64_t foundation_runtime_net_live_connections(void);
uint64_t foundation_runtime_net_live_datagrams(void);
uint64_t foundation_runtime_net_live_local_addresses(void);
uint64_t foundation_runtime_net_live_requests(void);
uint64_t foundation_runtime_net_live_services(void);
int32_t foundation_runtime_plugin_open(const fdn_string *path, uint64_t *handle,
                                       fdn_string *name, fdn_string *detail);
int32_t foundation_runtime_plugin_start(uint64_t handle, fdn_string *detail);
int32_t foundation_runtime_plugin_stop(uint64_t handle, fdn_string *detail);
int32_t foundation_runtime_plugin_close(uint64_t *handle, fdn_string *detail);
uint64_t foundation_runtime_plugin_live_handles(void);
int32_t foundation_runtime_plugin_sandbox_open(const fdn_string *path,
                                               uint64_t *handle,
                                               fdn_string *detail);
int32_t foundation_runtime_plugin_sandbox_add_argument(uint64_t handle,
                                                       const fdn_string *argument,
                                                       fdn_string *detail);
int32_t foundation_runtime_plugin_sandbox_start(uint64_t handle,
                                                uint64_t timeout_nanoseconds,
                                                fdn_string *ready,
                                                fdn_string *detail);
int32_t foundation_runtime_plugin_sandbox_stop(uint64_t handle,
                                               uint64_t timeout_nanoseconds,
                                               int32_t *exit_code,
                                               fdn_string *detail);
void foundation_runtime_plugin_sandbox_abort(uint64_t handle);
void foundation_runtime_plugin_sandbox_close(uint64_t *handle);
uint64_t foundation_runtime_plugin_sandbox_live_handles(void);
uint64_t foundation_runtime_plugin_sandbox_live_processes(void);

#ifdef __cplusplus
}
#endif

#endif
