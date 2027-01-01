#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#if defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#endif

#include "foundation/runtime.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
typedef HANDLE test_thread;
#define TEST_THREAD static DWORD WINAPI
#define TEST_THREAD_END 0
typedef LPTHREAD_START_ROUTINE test_thread_start;
#else
#include <fcntl.h>
#include <pthread.h>
#include <stdio.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
typedef pthread_t test_thread;
#define TEST_THREAD static void *
#define TEST_THREAD_END NULL
typedef void *(*test_thread_start)(void *);
#endif

static void require(bool condition) {
    if (!condition) {
        abort();
    }
}

#if !defined(_WIN32)
/* An abort ends both directions, but the number of the descriptor is free for the next socket only
   when nobody holds a half any more: a transfer on another thread may still use it. */
static void abort_keeps_the_descriptor(bool reader_first) {
    char directory[] = "/tmp/fdn-net-XXXXXX";
    char path[64];
    struct sockaddr_un address;
    uint64_t connection = 0;
    uint64_t reader = 0;
    uint64_t writer = 0;
    uint64_t controller = 0;
    require(mkdtemp(directory) != NULL);
    (void)snprintf(path, sizeof(path), "%s/peer", directory);
    (void)memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    (void)memcpy(address.sun_path, path, strlen(path) + 1);
    const int listener = socket(AF_UNIX, SOCK_STREAM, 0);
    require(listener >= 0);
    require(bind(listener, (const struct sockaddr *)&address, (socklen_t)sizeof(address)) == 0);
    require(listen(listener, 1) == 0);
    const int descriptor = dup(listener);
    require(descriptor >= 0);
    require(close(descriptor) == 0);
    const fdn_string name = fdn_string_static(path, strlen(path));
    require(foundation_runtime_net_local_dial(&name, &connection) == 0);
    require(fcntl(descriptor, F_GETFD) != -1);
    require(foundation_runtime_net_split_controlled(connection, &reader, &writer,
                                                    &controller) == 0);
    foundation_runtime_net_connection_close(connection);
    foundation_runtime_net_controller_abort(controller);
    if (reader_first) {
        foundation_runtime_net_reader_close(reader);
    } else {
        foundation_runtime_net_writer_close(writer);
    }
    require(fcntl(descriptor, F_GETFD) != -1);
    if (reader_first) {
        foundation_runtime_net_writer_close(writer);
    } else {
        foundation_runtime_net_reader_close(reader);
    }
    require(fcntl(descriptor, F_GETFD) == -1);
    require(foundation_runtime_net_live_connections() == 0);
    require(close(listener) == 0);
    require(unlink(path) == 0);
    require(rmdir(directory) == 0);
}
#endif


/* Sends from one socket of an address to another one and tells how the send ended. */
static int32_t send_to_host(const fdn_string *address, const fdn_string *host) {
    const fdn_string text = fdn_string_static("host", 4);
    fdn_string from = fdn_string_static("", 0);
    uint64_t receiver = 0;
    uint64_t sender = 0;
    uint64_t receiver_port = 0;
    uint64_t sender_port = 0;
    uint64_t received = 0;
    uint64_t received_port = 0;
    require(foundation_runtime_net_datagram_open(address, 0, false, &receiver,
                                                 &receiver_port) == 0);
    require(foundation_runtime_net_datagram_open(address, 0, false, &sender, &sender_port) == 0);
    uint64_t payload = foundation_runtime_bytes_from_text(&text);
    const int32_t status =
        foundation_runtime_net_datagram_send(sender, host, receiver_port, payload);
    foundation_runtime_bytes_close(&payload);
    if (status == 0) {
        require(foundation_runtime_net_datagram_receive(
                    receiver, UINT64_C(32),
                    foundation_runtime_time_monotonic_nanoseconds() + UINT64_C(1000000000),
                    &received, &from, &received_port) == 0);
        require(received_port == sender_port);
        require(fdn_string_equal(from, *address));
        foundation_runtime_bytes_close(&received);
        fdn_string_drop(&from);
    }
    foundation_runtime_net_datagram_close(&sender);
    foundation_runtime_net_datagram_close(&receiver);
    return status;
}

static void start_thread(test_thread *thread, test_thread_start start, void *context) {
#if defined(_WIN32)
    *thread = CreateThread(NULL, 0, start, context, 0, NULL);
    require(*thread != NULL);
#else
    require(pthread_create(thread, NULL, start, context) == 0);
#endif
}

static void join_thread(test_thread thread) {
#if defined(_WIN32)
    require(WaitForSingleObject(thread, INFINITE) == WAIT_OBJECT_0);
    require(CloseHandle(thread) != 0);
#else
    require(pthread_join(thread, NULL) == 0);
#endif
}

static void sleep_microseconds(long microseconds) {
#if defined(_WIN32)
    Sleep((DWORD)((microseconds + 999) / 1000));
#else
    const struct timespec delay = {.tv_sec = 0, .tv_nsec = microseconds * 1000L};
    (void)nanosleep(&delay, NULL);
#endif
}

static uint64_t milliseconds_from_now(uint64_t milliseconds) {
    return foundation_runtime_time_monotonic_nanoseconds() + milliseconds * UINT64_C(1000000);
}

typedef struct test_peer {
    uint64_t high;
    uint64_t low;
    uint64_t port;
    uint32_t zone;
    bool six;
} test_peer;

typedef struct udp_socket {
    uint64_t sender;
    uint64_t receiver;
    uint64_t controller;
    uint64_t port;
    test_peer peer;
} udp_socket;

/* Opens a socket in halves, with its own address as the peer. */
static udp_socket open_halves(const fdn_string *address) {
    udp_socket result;
    uint64_t handle = 0;
    (void)memset(&result, 0, sizeof(result));
    require(foundation_runtime_net_datagram_open(address, 0, false, &handle, &result.port) == 0);
    require(foundation_runtime_net_datagram_split_controlled(
                &handle, &result.sender, &result.receiver, &result.controller,
                &result.peer.six) == 0);
    require(handle == 0);
    require(foundation_runtime_net_peer_numeric(address, result.port, result.peer.six,
                                                &result.peer.high, &result.peer.low) == 0);
    result.peer.port = result.port;
    return result;
}

static void close_halves(udp_socket *socket) {
    foundation_runtime_net_datagram_sender_close(socket->sender);
    foundation_runtime_net_datagram_receiver_close(socket->receiver);
    foundation_runtime_net_datagram_controller_close(socket->controller);
}

static int32_t send_bytes(const udp_socket *socket, const test_peer *peer, const uint8_t *data,
                          size_t length) {
    return foundation_runtime_net_datagram_send_ready(socket->sender, peer->high, peer->low,
                                                      peer->port, peer->zone, peer->six, data,
                                                      length);
}

static int32_t send_text(const udp_socket *socket, const test_peer *peer,
                         const char *text) {
    return send_bytes(socket, peer, (const uint8_t *)text, strlen(text));
}

/* A task that receives one datagram. */
typedef struct receive_frame {
    fdn_reactor_operation *operation;
    uint64_t receiver;
    uint64_t limit;
    uint64_t deadline;
    uint64_t bytes;
    test_peer peer;
    int32_t status;
} receive_frame;

typedef struct receive_result {
    int32_t status;
    uint64_t bytes;
    test_peer peer;
} receive_result;

static void start_receive(void *context, fdn_reactor_operation *operation) {
    receive_frame *frame = context;
    foundation_runtime_net_datagram_receive_until_start(
        frame->receiver, frame->limit, frame->deadline, &frame->bytes, &frame->peer.high,
        &frame->peer.low, &frame->peer.port, &frame->peer.zone, &frame->peer.six, operation);
}

static void cancel_receive(void *context) {
    receive_frame *frame = context;
    foundation_runtime_net_datagram_receive_cancel(frame->operation);
}

static fdn_task_poll poll_receive(void *context, bool cancellation_requested) {
    receive_frame *frame = context;
    (void)cancellation_requested;
    return fdn_reactor_poll(&frame->operation, frame, start_receive, cancel_receive,
                            &frame->status)
               ? FDN_TASK_READY
               : FDN_TASK_PENDING;
}

static void move_receive(void *context, void *result) {
    receive_frame *frame = context;
    *(receive_result *)result =
        (receive_result){.status = frame->status, .bytes = frame->bytes, .peer = frame->peer};
    frame->bytes = 0;
}

static void drop_receive(void *context) {
    receive_frame *frame = context;
    require(frame->operation == NULL);
    foundation_runtime_bytes_close(&frame->bytes);
    fdn_dealloc(frame);
}

static fdn_task *spawn_receive(uint64_t receiver, uint64_t limit, uint64_t deadline) {
    receive_frame *frame = fdn_alloc(sizeof(*frame));
    (void)memset(frame, 0, sizeof(*frame));
    frame->receiver = receiver;
    frame->limit = limit;
    frame->deadline = deadline;
    return fdn_task_spawn(frame, poll_receive, move_receive, drop_receive);
}

static receive_result receive(uint64_t receiver, uint64_t limit, uint64_t deadline) {
    receive_result result;
    fdn_task *task = spawn_receive(receiver, limit, deadline);
    fdn_task_wait(&task, &result);
    return result;
}

static bool same_peer(const test_peer *left,
                      const test_peer *right) {
    return left->high == right->high && left->low == right->low && left->port == right->port &&
           left->zone == right->zone && left->six == right->six;
}

/* Receives one datagram and checks what it holds and who sent it. */
static void expect_text(const udp_socket *from, uint64_t receiver, uint64_t limit,
                        const char *expected) {
    fdn_string text = fdn_string_static("", 0);
    receive_result result = receive(receiver, limit, milliseconds_from_now(5000));
    require(result.status == 0);
    require(same_peer(&result.peer, &from->peer));
    require(foundation_runtime_bytes_to_text(result.bytes, &text) == 0);
    require(fdn_string_equal(text, fdn_string_static(expected, strlen(expected))));
    fdn_string_drop(&text);
    foundation_runtime_bytes_close(&result.bytes);
}

static void check_datagram_halves(const fdn_string *address) {
    udp_socket first = open_halves(address);
    udp_socket second = open_halves(address);
    fdn_string text = fdn_string_static("", 0);
    require(foundation_runtime_net_live_datagrams() == 2);
    require(foundation_runtime_net_peer_text(first.peer.high, first.peer.low, 0, first.peer.six,
                                             &text) == 0);
    require(fdn_string_equal(text, *address));
    fdn_string_drop(&text);

    require(send_text(&first, &second.peer, "one") == 0);
    require(send_text(&first, &second.peer, "") == 0);
    require(send_text(&first, &second.peer, "longer than that") == 0);
    require(send_text(&second, &first.peer, "back") == 0);
    expect_text(&first, second.receiver, 16777216, "one");
    expect_text(&first, second.receiver, 6, "");
    expect_text(&first, second.receiver, 6, "longer");
    expect_text(&second, first.receiver, 6, "back");

    /* A datagram that came is not late, and without one a deadline holds. */
    require(send_text(&first, &second.peer, "due") == 0);
    const uint64_t patience = milliseconds_from_now(5000);
    receive_result result = receive(second.receiver, 6, 1);
    while (result.status == 11 && foundation_runtime_time_monotonic_nanoseconds() < patience) {
        result = receive(second.receiver, 6, 1);
    }
    require(result.status == 0);
    foundation_runtime_bytes_close(&result.bytes);
    require(receive(second.receiver, 6, 1).status == 11);
    const uint64_t deadline = milliseconds_from_now(20);
    require(receive(second.receiver, 6, deadline).status == 11);
    require(foundation_runtime_time_monotonic_nanoseconds() >= deadline);
    require(receive(second.receiver, 0, deadline).status == 12);
    require(receive(second.receiver, 16777217, deadline).status == 12);

    /* A cancelled receive leaves the receiver to the next one. */
    fdn_task *task = spawn_receive(second.receiver, 6, milliseconds_from_now(30000));
    require(receive(first.receiver, 6, milliseconds_from_now(5)).status == 11);
    fdn_task_drop(&task);
    require(foundation_runtime_net_live_requests() == 0);
    require(send_text(&first, &second.peer, "after") == 0);
    expect_text(&first, second.receiver, 6, "after");

    /* Nobody listens on the port of a closed socket. */
    udp_socket gone = open_halves(address);
    const test_peer nobody = gone.peer;
    close_halves(&gone);
    for (int round = 0; round < 3; ++round) {
        require(send_text(&first, &nobody, "nobody") == 0);
        sleep_microseconds(1000);
    }
    require(receive(first.receiver, 6, milliseconds_from_now(5)).status == 11);
    require(send_text(&second, &first.peer, "still") == 0);
    expect_text(&second, first.receiver, 6, "still");

    /* A half works without the other one. */
    foundation_runtime_net_datagram_receiver_close(first.receiver);
    foundation_runtime_net_datagram_sender_close(second.sender);
    require(send_text(&first, &second.peer, "half") == 0);
    expect_text(&first, second.receiver, 6, "half");
    foundation_runtime_net_datagram_sender_close(first.sender);
    foundation_runtime_net_datagram_controller_close(first.controller);
    require(foundation_runtime_net_live_datagrams() == 1);

    foundation_runtime_net_datagram_controller_abort(second.controller);
    require(receive(second.receiver, 6, milliseconds_from_now(30000)).status == 4);
    foundation_runtime_net_datagram_receiver_close(second.receiver);
    require(foundation_runtime_net_live_datagrams() == 0);
}

static void check_datagram_refusals(void) {
    static uint8_t large[65508];
    const fdn_string loopback = fdn_string_static("127.0.0.1", 9);
    const fdn_string loopback6 = fdn_string_static("::1", 3);
    const fdn_string zoned = fdn_string_static("fe80::1%lo0", 11);
    const fdn_string inner_zone = fdn_string_static("fe80:1::1", 9);
    const fdn_string padded = fdn_string_static("010.0.0.1", 9);
    const fdn_string name = fdn_string_static("localhost", 9);
    udp_socket socket = open_halves(&loopback);
    test_peer peer;
    uint64_t handle = 0;
    uint64_t halves[3];
    bool six = false;
    require(foundation_runtime_net_datagram_split_controlled(&handle, &halves[0], &halves[1],
                                                             &halves[2], &six) == 4);
    uint64_t high = 0;
    uint64_t low = 0;
    uint32_t zone = 0;
    require(foundation_runtime_net_peer_numeric(&loopback, 0, false, &high, &low) == 1);
    require(foundation_runtime_net_peer_numeric(&loopback, 65536, false, &high, &low) == 1);
    require(foundation_runtime_net_peer_numeric(&name, 9, false, &high, &low) == 2);
    require(foundation_runtime_net_peer_numeric(&loopback6, 9, false, &high, &low) == 2);
    require(foundation_runtime_net_peer_resolve(&loopback6, 9, false, &high, &low, &zone) == 2);
    require(foundation_runtime_net_peer_numeric(&zoned, 9, true, &high, &low) == 2);
    require(foundation_runtime_net_peer_numeric(&inner_zone, 9, true, &high, &low) == 2);
    require(foundation_runtime_net_peer_numeric(&padded, 9, false, &high, &low) == 2);
    require(foundation_runtime_net_peer_numeric(&loopback6, 9, true, &high, &low) == 0);
    require(high == 0 && low == 1);
    peer = socket.peer;
    peer.six = true;
    require(send_text(&socket, &peer, "another family") == 1);
    peer = socket.peer;
    peer.low = UINT64_MAX;
    require(send_text(&socket, &peer, "no address") == 1);
    peer = socket.peer;
    peer.port = 65536;
    require(send_text(&socket, &peer, "no port") == 1);
    peer.port = 0;
    require(send_text(&socket, &peer, "no port") == 1);
    require(send_bytes(&socket, &socket.peer, large, sizeof(large)) == 12);
    peer = socket.peer;
    require(foundation_runtime_net_peer_resolve(&name, socket.port, false, &peer.high, &peer.low,
                                                &peer.zone) == 0);
    require(same_peer(&peer, &socket.peer));
    require(send_text(&socket, &peer, "named") == 0);
    expect_text(&socket, socket.receiver, 32, "named");
    foundation_runtime_net_datagram_controller_abort(socket.controller);
    require(send_text(&socket, &socket.peer, "aborted") == 4);
    foundation_runtime_net_datagram_sender_close(socket.sender);
    foundation_runtime_net_datagram_receiver_close(socket.receiver);
}

enum { DATAGRAM_ROUNDS = 200 };

typedef struct receiving_thread {
    uint64_t receiver;
    uint64_t deadline;
    int32_t status;
    int received;
} receiving_thread;

/* Receives up to the last datagram or a failure, with the half that it closes at the end. */
TEST_THREAD receive_all(void *context) {
    receiving_thread *thread = context;
    while (thread->received < DATAGRAM_ROUNDS) {
        receive_result result = receive(thread->receiver, 64, thread->deadline);
        thread->status = result.status;
        if (result.status != 0) break;
        foundation_runtime_bytes_close(&result.bytes);
        ++thread->received;
    }
    foundation_runtime_net_datagram_receiver_close(thread->receiver);
    return TEST_THREAD_END;
}

static void check_datagram_threads(const fdn_string *address) {
    udp_socket socket = open_halves(address);
    receiving_thread thread = {.receiver = socket.receiver,
                               .deadline = milliseconds_from_now(30000)};
    test_thread worker;
    start_thread(&worker, receive_all, &thread);
    for (int sent = 0; sent < DATAGRAM_ROUNDS; ++sent) {
        require(send_text(&socket, &socket.peer, "twenty milliseconds") == 0);
        if (sent % 8 == 0) sleep_microseconds(100);
    }
    join_thread(worker);
    require(thread.status == 0);
    require(thread.received == DATAGRAM_ROUNDS);
    foundation_runtime_net_datagram_sender_close(socket.sender);
    foundation_runtime_net_datagram_controller_close(socket.controller);

    /* The sender goes while the receive waits, and another socket sends to it. */
    udp_socket other = open_halves(address);
    socket = open_halves(address);
    thread = (receiving_thread){.receiver = socket.receiver,
                                .deadline = milliseconds_from_now(30000)};
    start_thread(&worker, receive_all, &thread);
    sleep_microseconds(2000);
    foundation_runtime_net_datagram_sender_close(socket.sender);
    for (int sent = 0; sent < DATAGRAM_ROUNDS; ++sent) {
        require(send_text(&other, &socket.peer, "another socket") == 0);
        if (sent % 8 == 0) sleep_microseconds(100);
    }
    join_thread(worker);
    require(thread.received == DATAGRAM_ROUNDS);
    foundation_runtime_net_datagram_controller_close(socket.controller);
    close_halves(&other);

    /* The abort meets the receive before, while and after it starts to wait. */
    for (int round = 0; round < DATAGRAM_ROUNDS; ++round) {
        socket = open_halves(address);
        thread = (receiving_thread){.receiver = socket.receiver,
                                    .deadline = milliseconds_from_now(30000)};
        start_thread(&worker, receive_all, &thread);
        if (round % 4 != 0) sleep_microseconds(round);
        foundation_runtime_net_datagram_controller_abort(socket.controller);
        foundation_runtime_net_datagram_sender_close(socket.sender);
        join_thread(worker);
        require(thread.status == 4);
        require(thread.received == 0);
    }
}

static void check_datagram_hosts(void) {
    const fdn_string loopback = fdn_string_static("127.0.0.1", 9);
    const fdn_string loopback6 = fdn_string_static("::1", 3);
    const fdn_string long_loopback6 = fdn_string_static("0:0:0:0:0:0:0:1", 15);
    const fdn_string name = fdn_string_static("localhost", 9);
    uint64_t handle = 0;
    uint64_t port = 0;
    require(send_to_host(&loopback, &loopback) == 0);
    require(send_to_host(&loopback, &name) == 0);
    require(send_to_host(&loopback, &loopback6) == 2);
#if !defined(_WIN32)
    /* Only the resolver reads a short form. */
    const fdn_string short_loopback = fdn_string_static("127.1", 5);
    require(send_to_host(&loopback, &short_loopback) == 0);
#endif
    /* A system without IPv6 has no such address. */
    if (foundation_runtime_net_datagram_open(&loopback6, 0, false, &handle, &port) != 0) return;
    foundation_runtime_net_datagram_close(&handle);
    require(send_to_host(&loopback6, &loopback6) == 0);
    require(send_to_host(&loopback6, &long_loopback6) == 0);
    check_datagram_halves(&loopback6);
    check_datagram_threads(&loopback6);
}

int main(void) {
    const size_t baseline = fdn_live_allocations();
    const fdn_string host = fdn_string_static("127.0.0.1", 9);
    const fdn_string invalid = fdn_string_static("", 0);
    const fdn_string invalid_utf8 = fdn_string_static("\xc3\x28", 2);
    const fdn_string loopback = fdn_string_static("127.0.0.1", 9);
    uint64_t addresses = 0;
    uint64_t listener = 0;
    uint64_t listener_controller = 0;
    uint64_t second_listener = 0;
    uint64_t bound_port = 0;
    uint64_t second_port = 0;
    uint64_t receiver = 0;
    uint64_t sender = 0;
    uint64_t receiver_port = 0;
    uint64_t sender_port = 0;
    uint64_t payload = 0;
    uint64_t received = 0;
    uint64_t received_port = 0;
    uint64_t local_addresses = 0;
    uint64_t local_count = 0;
    fdn_string peer = fdn_string_static("unmodified", 10);
    fdn_string received_address = fdn_string_static("", 0);
    fdn_string received_text = fdn_string_static("", 0);
    fdn_string local_address = fdn_string_static("", 0);
    const fdn_string payload_text = fdn_string_static("datagram", 8);
    const fdn_string multicast = fdn_string_static("224.0.0.251", 11);

    require(foundation_runtime_net_peer_address(0, &peer) == 4);
    require(peer.length == 0);

    require(foundation_runtime_net_resolve(&invalid, UINT64_C(80), &addresses) == 1);
    require(addresses == 0);
    require(foundation_runtime_net_resolve(&invalid_utf8, UINT64_C(80), &addresses) == 1);
    require(addresses == 0);
    require(foundation_runtime_net_resolve(&host, UINT64_C(0), &addresses) == 1);
    require(addresses == 0);
    require(foundation_runtime_net_resolve(&host, UINT64_C(65536), &addresses) == 1);
    require(addresses == 0);
    require(foundation_runtime_net_resolve(&host, UINT64_C(80), &addresses) == 0);
    require(addresses != 0);
    require(foundation_runtime_net_live_addresses() == 1);
    foundation_runtime_net_addresses_close(addresses);
    require(foundation_runtime_net_live_addresses() == 0);
    require(foundation_runtime_net_listen(&invalid_utf8, UINT64_C(0),
                                          UINT64_C(16), &listener,
                                          &bound_port) == 1);
    require(listener == 0);
    require(bound_port == 0);
    require(foundation_runtime_net_listen(&loopback, UINT64_C(65536),
                                          UINT64_C(16), &listener,
                                          &bound_port) == 1);
    require(foundation_runtime_net_listen(&loopback, UINT64_C(0), UINT64_C(0),
                                          &listener, &bound_port) == 1);
    require(foundation_runtime_net_listen(&loopback, UINT64_C(0), UINT64_C(16),
                                          &listener, &bound_port) == 0);
    require(listener != 0);
    require(bound_port != 0);
    require(foundation_runtime_net_live_listeners() == 1);
    require(foundation_runtime_net_listener_control(listener, &listener_controller) == 0);
    require(listener_controller == listener);
    foundation_runtime_net_listener_controller_release(listener_controller);
    listener_controller = 0;
    require(foundation_runtime_net_listener_control(listener, &listener_controller) == 0);
    require(foundation_runtime_net_listen(&loopback, bound_port, UINT64_C(16),
                                          &second_listener, &second_port) == 10);
    require(second_listener == 0);
    require(second_port == 0);
    foundation_runtime_net_listener_controller_close(listener_controller);
    require(foundation_runtime_net_listener_control(listener, &listener_controller) == 4);
    require(listener_controller == 0);
    require(foundation_runtime_net_live_listeners() == 1);
    foundation_runtime_net_listener_close(listener);
    require(foundation_runtime_net_live_listeners() == 0);

    require(foundation_runtime_net_datagram_open(
                &loopback, UINT64_C(0), false, &receiver,
                &receiver_port) == 0);
    require(receiver != 0);
    require(receiver_port != 0);
    require(foundation_runtime_net_datagram_open(
                &loopback, UINT64_C(0), false, &sender, &sender_port) == 0);
    require(sender != 0);
    require(sender_port != 0);
    require(foundation_runtime_net_live_datagrams() == 2);
    payload = foundation_runtime_bytes_from_text(&payload_text);
    require(payload != 0);
    require(foundation_runtime_net_datagram_send(
                sender, &loopback, receiver_port, payload) == 0);
    foundation_runtime_bytes_close(&payload);
    require(foundation_runtime_net_datagram_receive(
                receiver, UINT64_C(32),
                foundation_runtime_time_monotonic_nanoseconds() +
                    UINT64_C(1000000000),
                &received, &received_address, &received_port) == 0);
    require(received != 0);
    require(received_port == sender_port);
    require(fdn_string_equal(received_address, loopback));
    require(foundation_runtime_bytes_to_text(received, &received_text) == 0);
    require(fdn_string_equal(received_text, payload_text));
    foundation_runtime_bytes_close(&received);
    fdn_string_drop(&received_address);
    fdn_string_drop(&received_text);
    require(foundation_runtime_net_datagram_receive(
                receiver, UINT64_C(32),
                foundation_runtime_time_monotonic_nanoseconds(),
                &received, &received_address, &received_port) == 11);
    const uint64_t deadline = foundation_runtime_time_monotonic_nanoseconds() +
                              UINT64_C(20000000);
    require(foundation_runtime_net_datagram_receive(
                receiver, UINT64_C(32), deadline,
                &received, &received_address, &received_port) == 11);
    require(foundation_runtime_time_monotonic_nanoseconds() >= deadline);
    require(foundation_runtime_net_datagram_join_ipv4(sender, &loopback) == 1);
    require(foundation_runtime_net_datagram_join_ipv4(sender, &multicast) == 0);
    foundation_runtime_net_datagram_close(&sender);
    foundation_runtime_net_datagram_close(&receiver);
    check_datagram_hosts();
    check_datagram_halves(&loopback);
    check_datagram_refusals();
    check_datagram_threads(&loopback);
    require(foundation_runtime_net_live_datagrams() == 0);

    require(foundation_runtime_net_local_addresses_open(
                true, &local_addresses, &local_count) == 0);
    require(local_addresses != 0);
    require(local_count != 0);
    require(foundation_runtime_net_live_local_addresses() == 1);
    require(foundation_runtime_net_local_address_at(
                local_addresses, UINT64_C(0), &local_address) == 0);
    require(local_address.length != 0);
    fdn_string_drop(&local_address);
    foundation_runtime_net_local_addresses_close(&local_addresses);
    require(foundation_runtime_net_live_local_addresses() == 0);
    require(foundation_runtime_net_live_connections() == 0);
    require(foundation_runtime_net_live_requests() == 0);
    require(foundation_runtime_net_live_services() == 0);
#if !defined(_WIN32)
    abort_keeps_the_descriptor(true);
    abort_keeps_the_descriptor(false);
#endif
    require(fdn_live_allocations() == baseline);
    return 0;
}
