#if !defined(_WIN32) && !defined(__FreeBSD__)
#define _POSIX_C_SOURCE 200809L
#if defined(__linux__)
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#elif defined(__APPLE__)
#define _DARWIN_C_SOURCE
#endif
#endif

#include "foundation/runtime.h"
#include "bytes_internal.h"
#include "task_internal.h"

#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <windows.h>
#include <wchar.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <netdb.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#endif

_Static_assert(sizeof(uintptr_t) <= sizeof(uint64_t),
               "network handles require a 64-bit carrier");

enum {
    FDN_NET_OK = 0,
    FDN_NET_INVALID_ADDRESS = 1,
    FDN_NET_RESOLVE_FAILED = 2,
    FDN_NET_REFUSED = 3,
    FDN_NET_CLOSED = 4,
    FDN_NET_CANCELLED = 5,
    FDN_NET_INVALID_UTF8 = 6,
    FDN_NET_LINE_TOO_LONG = 7,
    FDN_NET_IO = 8,
    FDN_NET_EOF = 9,
    FDN_NET_ADDRESS_IN_USE = 10,
    FDN_NET_TIMEOUT = 11,
    FDN_NET_INVALID_LIMIT = 12,
    /* As many lines as were asked for came, and none of them was empty. */
    FDN_NET_FULL = 13,
    /* The system has no room for a datagram now. */
    FDN_NET_NO_ROOM = 14,
    FDN_NET_PENDING = -1,
};

typedef struct fdn_net_address {
    struct sockaddr_storage value;
    int length;
} fdn_net_address;

typedef struct fdn_net_addresses {
    fdn_net_address *items;
    size_t count;
} fdn_net_addresses;

#if defined(_WIN32)
typedef SOCKET fdn_net_socket;
typedef WSAPOLLFD fdn_net_pollfd;
#define FDN_NET_INVALID_SOCKET INVALID_SOCKET
#define FDN_NET_POLL_READ POLLRDNORM
#define FDN_NET_POLL_WRITE POLLWRNORM
#else
typedef int fdn_net_socket;
typedef struct pollfd fdn_net_pollfd;
#define FDN_NET_INVALID_SOCKET (-1)
#define FDN_NET_POLL_READ POLLIN
#define FDN_NET_POLL_WRITE POLLOUT
#endif

typedef struct fdn_net_connection {
    fdn_net_socket socket;
    /* What arrived and nobody took: read_length bytes from read_first on. */
    char *read_data;
    size_t read_first;
    size_t read_length;
    size_t read_capacity;
    size_t references;
    /* The halves of a split connection that somebody still holds. */
    unsigned int halves;
    bool full_open;
    bool read_open;
    bool write_open;
    bool read_eof;
#if defined(_WIN32)
    CRITICAL_SECTION lock;
#else
    pthread_mutex_t lock;
#endif
} fdn_net_connection;

typedef struct fdn_net_listener {
    fdn_net_socket socket;
    char *local_path;
    size_t references;
    /* The requests that wait for a connection, under the lock. */
    struct fdn_net_request *waiting;
#if defined(_WIN32)
    CRITICAL_SECTION lock;
#else
    pthread_mutex_t lock;
#endif
} fdn_net_listener;

typedef struct fdn_net_datagram {
    fdn_net_socket socket;
    /* The rest is for the halves of a split socket. The lock guards it, except for what arrives,
       which belongs to the receiver. */
    size_t references;
    bool sender_open;
    bool receiver_open;
    bool aborted;
    bool six;
    /* The receive that waits for a datagram. */
    struct fdn_net_request *waiting;
    uint8_t *data;
    size_t capacity;
#if defined(_WIN32)
    CRITICAL_SECTION lock;
#else
    pthread_mutex_t lock;
#endif
} fdn_net_datagram;

static fdn_net_connection *fdn_net_connection_open(fdn_net_socket socket);

typedef struct fdn_net_local_address {
    char *text;
    int rank;
} fdn_net_local_address;

typedef struct fdn_net_local_addresses {
    fdn_net_local_address *items;
    size_t count;
} fdn_net_local_addresses;

typedef enum fdn_net_request_kind {
    FDN_NET_REQUEST_ACCEPT,
    FDN_NET_REQUEST_CONNECT,
    FDN_NET_REQUEST_READ_LINE,
    FDN_NET_REQUEST_WRITE_ALL,
    FDN_NET_REQUEST_RECEIVE,
} fdn_net_request_kind;

typedef enum fdn_net_read_mode {
    FDN_NET_READ_LINE,
    FDN_NET_READ_LINES,
    FDN_NET_READ_EXACT_TEXT,
    FDN_NET_READ_EXACT_BYTES,
    FDN_NET_READ_SOME_BYTES,
} fdn_net_read_mode;

typedef struct fdn_net_request {
    fdn_reactor_operation *operation;
    struct fdn_net_service *service;
    fdn_net_request_kind kind;
    fdn_net_socket socket;
    uint64_t deadline;
    union {
        struct {
            fdn_net_listener *listener;
            struct fdn_net_request *next;
            uint64_t *result;
        } accept;
        struct {
            fdn_net_addresses *addresses;
            size_t index;
            uint64_t *result;
            bool refused;
        } connect;
        struct {
            fdn_net_connection *connection;
            size_t limit;
            fdn_string *text_result;
            uint64_t *bytes_result;
            fdn_net_read_mode mode;
            /* Lines may come in parts: how many are whole, how many are wanted, and their bytes. */
            size_t lines;
            size_t most;
            size_t whole;
        } read;
        struct {
            fdn_net_connection *connection;
            const char *data;
            size_t length;
            size_t offset;
        } write;
        struct {
            fdn_net_datagram *datagram;
            size_t limit;
            uint64_t *bytes;
            uint64_t *high;
            uint64_t *low;
            uint64_t *port;
            uint32_t *zone;
            bool *six;
        } receive;
    } value;
} fdn_net_request;

/* The requests of the tasks of one thread. The thread waits for them itself when none of its tasks
   can go on, so nothing here needs a lock. Another thread only writes a byte to end that wait. */
typedef struct fdn_net_service {
    fdn_net_request **requests;
    /* The first one is wake_read. Request i waits on the descriptor i + 1. */
    fdn_net_pollfd *descriptors;
    size_t count;
    size_t capacity;
#if defined(_WIN32)
    SOCKET wake_read;
    SOCKET wake_write;
#else
    int wake_read;
    int wake_write;
#endif
} fdn_net_service;

#if defined(_WIN32)
static SRWLOCK fdn_net_global_lock = SRWLOCK_INIT;
static volatile LONG64 fdn_net_addresses_count;
static volatile LONG64 fdn_net_listeners_count;
static volatile LONG64 fdn_net_connections_count;
static volatile LONG64 fdn_net_datagrams_count;
static volatile LONG64 fdn_net_local_addresses_count;
static volatile LONG64 fdn_net_requests_count;
static volatile LONG64 fdn_net_services_count;
static bool fdn_net_winsock_started;
#else
static pthread_mutex_t fdn_net_global_lock = PTHREAD_MUTEX_INITIALIZER;
static atomic_uint_fast64_t fdn_net_addresses_count;
static atomic_uint_fast64_t fdn_net_listeners_count;
static atomic_uint_fast64_t fdn_net_connections_count;
static atomic_uint_fast64_t fdn_net_datagrams_count;
static atomic_uint_fast64_t fdn_net_local_addresses_count;
static atomic_uint_fast64_t fdn_net_requests_count;
static atomic_uint_fast64_t fdn_net_services_count;
#endif

#if defined(_MSC_VER)
#define FDN_NET_THREAD_LOCAL __declspec(thread)
#else
#define FDN_NET_THREAD_LOCAL _Thread_local FDN_RUNTIME_TLS_MODEL
#endif

static FDN_NET_THREAD_LOCAL fdn_net_service *fdn_net_current_service;

static void fdn_net_global_enter(void) {
#if defined(_WIN32)
    AcquireSRWLockExclusive(&fdn_net_global_lock);
#else
    if (pthread_mutex_lock(&fdn_net_global_lock) != 0) {
        fdn_panic_cstr("network global lock failed");
    }
#endif
}

static void fdn_net_global_leave(void) {
#if defined(_WIN32)
    ReleaseSRWLockExclusive(&fdn_net_global_lock);
#else
    if (pthread_mutex_unlock(&fdn_net_global_lock) != 0) {
        fdn_panic_cstr("network global unlock failed");
    }
#endif
}

static void fdn_net_connection_enter(fdn_net_connection *connection) {
#if defined(_WIN32)
    EnterCriticalSection(&connection->lock);
#else
    if (pthread_mutex_lock(&connection->lock) != 0) {
        fdn_panic_cstr("network connection lock failed");
    }
#endif
}

static void fdn_net_connection_leave(fdn_net_connection *connection) {
#if defined(_WIN32)
    LeaveCriticalSection(&connection->lock);
#else
    if (pthread_mutex_unlock(&connection->lock) != 0) {
        fdn_panic_cstr("network connection unlock failed");
    }
#endif
}

static void fdn_net_listener_enter(fdn_net_listener* listener) {
#if defined(_WIN32)
    EnterCriticalSection(&listener->lock);
#else
    if (pthread_mutex_lock(&listener->lock) != 0) {
        fdn_panic_cstr("network listener lock failed");
    }
#endif
}

static void fdn_net_listener_leave(fdn_net_listener* listener) {
#if defined(_WIN32)
    LeaveCriticalSection(&listener->lock);
#else
    if (pthread_mutex_unlock(&listener->lock) != 0) {
        fdn_panic_cstr("network listener unlock failed");
    }
#endif
}

static void fdn_net_datagram_enter(fdn_net_datagram *datagram) {
#if defined(_WIN32)
    EnterCriticalSection(&datagram->lock);
#else
    if (pthread_mutex_lock(&datagram->lock) != 0) {
        fdn_panic_cstr("network datagram lock failed");
    }
#endif
}

static void fdn_net_datagram_leave(fdn_net_datagram *datagram) {
#if defined(_WIN32)
    LeaveCriticalSection(&datagram->lock);
#else
    if (pthread_mutex_unlock(&datagram->lock) != 0) {
        fdn_panic_cstr("network datagram unlock failed");
    }
#endif
}

static void fdn_net_count_add(
#if defined(_WIN32)
    volatile LONG64 *counter
#else
    atomic_uint_fast64_t *counter
#endif
) {
#if defined(_WIN32)
    if (InterlockedIncrement64(counter) <= 0) {
        fdn_panic_cstr("network live counter overflow");
    }
#else
    if (atomic_fetch_add_explicit(counter, UINT64_C(1), memory_order_relaxed) ==
        UINT64_MAX) {
        fdn_panic_cstr("network live counter overflow");
    }
#endif
}

static void fdn_net_count_remove(
#if defined(_WIN32)
    volatile LONG64 *counter
#else
    atomic_uint_fast64_t *counter
#endif
) {
#if defined(_WIN32)
    if (InterlockedDecrement64(counter) < 0) {
        fdn_panic_cstr("network live counter underflow");
    }
#else
    if (atomic_fetch_sub_explicit(counter, UINT64_C(1), memory_order_relaxed) == 0) {
        fdn_panic_cstr("network live counter underflow");
    }
#endif
}

static uint64_t fdn_net_count_read(
#if defined(_WIN32)
    volatile LONG64 *counter
#else
    atomic_uint_fast64_t *counter
#endif
) {
#if defined(_WIN32)
    return (uint64_t)InterlockedCompareExchange64(counter, 0, 0);
#else
    return atomic_load_explicit(counter, memory_order_relaxed);
#endif
}

static bool fdn_net_platform_start(void) {
#if defined(_WIN32)
    WSADATA data;
    if (!fdn_net_winsock_started) {
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            return false;
        }
        fdn_net_winsock_started = true;
    }
#endif
    return true;
}

static void fdn_net_close_socket(fdn_net_socket socket) {
    if (socket == FDN_NET_INVALID_SOCKET) {
        return;
    }
#if defined(_WIN32)
    (void)closesocket(socket);
#else
    (void)close(socket);
#endif
}

static int fdn_net_last_error(void) {
#if defined(_WIN32)
    return WSAGetLastError();
#else
    return errno;
#endif
}

static bool fdn_net_would_block(int error) {
#if defined(_WIN32)
    return error == WSAEWOULDBLOCK || error == WSAEINPROGRESS ||
           error == WSAEALREADY;
#else
    return error == EAGAIN || error == EWOULDBLOCK || error == EINPROGRESS ||
           error == EALREADY;
#endif
}

static bool fdn_net_interrupted(int error) {
#if defined(_WIN32)
    return error == WSAEINTR;
#else
    return error == EINTR;
#endif
}

static bool fdn_net_refused(int error) {
#if defined(_WIN32)
    return error == WSAECONNREFUSED;
#else
    return error == ECONNREFUSED;
#endif
}

static bool fdn_net_address_in_use(int error) {
#if defined(_WIN32)
    return error == WSAEADDRINUSE;
#else
    return error == EADDRINUSE;
#endif
}

static bool fdn_net_closed_error(int error) {
#if defined(_WIN32)
    return error == WSAECONNRESET || error == WSAECONNABORTED ||
           error == WSAENOTCONN || error == WSAESHUTDOWN;
#else
    return error == ECONNRESET || error == ECONNABORTED || error == ENOTCONN ||
           error == EPIPE;
#endif
}

static bool fdn_net_nonblocking(fdn_net_socket socket) {
#if defined(_WIN32)
    u_long enabled = 1;
    return ioctlsocket(socket, FIONBIO, &enabled) == 0;
#else
    const int flags = fcntl(socket, F_GETFL, 0);
    return flags >= 0 && fcntl(socket, F_SETFL, flags | O_NONBLOCK) == 0;
#endif
}

static bool fdn_net_socket_nonblocking(fdn_net_socket socket) {
    if (!fdn_net_nonblocking(socket)) {
        return false;
    }
#if !defined(_WIN32) && defined(SO_NOSIGPIPE)
    {
        const int enabled = 1;
        if (setsockopt(socket, SOL_SOCKET, SO_NOSIGPIPE, &enabled,
                       (socklen_t)sizeof(enabled)) != 0) {
            return false;
        }
    }
#endif
    return true;
}

#if !defined(_WIN32)
static int fdn_net_send_flags(void) {
#if defined(MSG_NOSIGNAL)
    return MSG_NOSIGNAL;
#else
    return 0;
#endif
}
#endif

static bool fdn_net_host_valid(const fdn_string *host) {
    size_t offset;
    if (host == NULL || host->data == NULL || host->length == 0 ||
        !fdn_utf8_valid(host->data, host->length)) {
        return false;
    }
    for (offset = 0; offset < host->length; ++offset) {
        if (host->data[offset] == '\0') {
            return false;
        }
    }
    return true;
}

static void fdn_net_addresses_destroy(fdn_net_addresses *addresses) {
    if (addresses == NULL) {
        return;
    }
    fdn_dealloc(addresses->items);
    fdn_dealloc(addresses);
    fdn_net_count_remove(&fdn_net_addresses_count);
}

int32_t foundation_runtime_net_resolve(const fdn_string *host, uint64_t port,
                                       uint64_t *handle) {
    fdn_net_addresses *addresses;
    size_t count = 0;
    size_t index = 0;
    if (handle == NULL) {
        fdn_panic_cstr("network address output is null");
    }
    *handle = 0;
    if (!fdn_net_host_valid(host) || port == 0 || port > UINT64_C(65535)) {
        return FDN_NET_INVALID_ADDRESS;
    }
    fdn_net_global_enter();
    const bool platform_ready = fdn_net_platform_start();
    fdn_net_global_leave();
    if (!platform_ready) {
        return FDN_NET_IO;
    }
#if defined(_WIN32)
    {
        ADDRINFOW hints;
        ADDRINFOW *result = NULL;
        ADDRINFOW *item;
        wchar_t *wide_host;
        wchar_t service[6];
        int wide_length;
        if (host->length > (size_t)INT_MAX) {
            return FDN_NET_INVALID_ADDRESS;
        }
        wide_length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, host->data,
                                          (int)host->length, NULL, 0);
        if (wide_length <= 0) {
            return FDN_NET_INVALID_ADDRESS;
        }
        wide_host = fdn_alloc(((size_t)wide_length + 1) * sizeof(*wide_host));
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, host->data,
                                (int)host->length, wide_host, wide_length) != wide_length) {
            fdn_dealloc(wide_host);
            return FDN_NET_INVALID_ADDRESS;
        }
        wide_host[wide_length] = L'\0';
        {
            unsigned int value = (unsigned int)port;
            size_t digits = 0;
            size_t left;
            do {
                service[digits++] = (wchar_t)(L'0' + value % 10U);
                value /= 10U;
            } while (value != 0U);
            service[digits] = L'\0';
            for (left = 0; left < digits / 2; ++left) {
                const wchar_t digit = service[left];
                service[left] = service[digits - left - 1];
                service[digits - left - 1] = digit;
            }
        }
        (void)memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;
        if (GetAddrInfoW(wide_host, service, &hints, &result) != 0) {
            fdn_dealloc(wide_host);
            return FDN_NET_RESOLVE_FAILED;
        }
        fdn_dealloc(wide_host);
        for (item = result; item != NULL; item = item->ai_next) {
            if (item->ai_addr != NULL && item->ai_addrlen <= sizeof(struct sockaddr_storage) &&
                item->ai_addrlen <= INT_MAX) {
                ++count;
            }
        }
        if (count == 0) {
            FreeAddrInfoW(result);
            return FDN_NET_RESOLVE_FAILED;
        }
        if (count > SIZE_MAX / sizeof(*addresses->items)) {
            FreeAddrInfoW(result);
            return FDN_NET_IO;
        }
        addresses = fdn_alloc(sizeof(*addresses));
        addresses->items = fdn_alloc(count * sizeof(*addresses->items));
        addresses->count = count;
        for (item = result; item != NULL; item = item->ai_next) {
            if (item->ai_addr == NULL || item->ai_addrlen > sizeof(struct sockaddr_storage) ||
                item->ai_addrlen > INT_MAX) {
                continue;
            }
            (void)memset(&addresses->items[index].value, 0,
                         sizeof(addresses->items[index].value));
            (void)memcpy(&addresses->items[index].value, item->ai_addr,
                         item->ai_addrlen);
            addresses->items[index].length = (int)item->ai_addrlen;
            ++index;
        }
        FreeAddrInfoW(result);
    }
#else
    {
        struct addrinfo hints;
        struct addrinfo *result = NULL;
        struct addrinfo *item;
        char *native_host;
        char service[6];
        if (host->length == SIZE_MAX) {
            return FDN_NET_INVALID_ADDRESS;
        }
        native_host = fdn_alloc(host->length + 1);
        (void)memcpy(native_host, host->data, host->length);
        native_host[host->length] = '\0';
        if (snprintf(service, sizeof(service), "%u", (unsigned int)port) <= 0) {
            fdn_dealloc(native_host);
            return FDN_NET_INVALID_ADDRESS;
        }
        (void)memset(&hints, 0, sizeof(hints));
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;
        if (getaddrinfo(native_host, service, &hints, &result) != 0) {
            fdn_dealloc(native_host);
            return FDN_NET_RESOLVE_FAILED;
        }
        fdn_dealloc(native_host);
        for (item = result; item != NULL; item = item->ai_next) {
            if (item->ai_addr != NULL && item->ai_addrlen <= sizeof(struct sockaddr_storage) &&
                item->ai_addrlen <= (socklen_t)INT_MAX) {
                ++count;
            }
        }
        if (count == 0) {
            freeaddrinfo(result);
            return FDN_NET_RESOLVE_FAILED;
        }
        if (count > SIZE_MAX / sizeof(*addresses->items)) {
            freeaddrinfo(result);
            return FDN_NET_IO;
        }
        addresses = fdn_alloc(sizeof(*addresses));
        addresses->items = fdn_alloc(count * sizeof(*addresses->items));
        addresses->count = count;
        for (item = result; item != NULL; item = item->ai_next) {
            if (item->ai_addr == NULL ||
                item->ai_addrlen > sizeof(struct sockaddr_storage) ||
                item->ai_addrlen > (socklen_t)INT_MAX) {
                continue;
            }
            (void)memset(&addresses->items[index].value, 0,
                         sizeof(addresses->items[index].value));
            (void)memcpy(&addresses->items[index].value, item->ai_addr,
                         item->ai_addrlen);
            addresses->items[index].length = (int)item->ai_addrlen;
            ++index;
        }
        freeaddrinfo(result);
    }
#endif
    fdn_net_count_add(&fdn_net_addresses_count);
    *handle = (uint64_t)(uintptr_t)addresses;
    return FDN_NET_OK;
}

void foundation_runtime_net_addresses_close(uint64_t handle) {
    fdn_net_addresses_destroy((fdn_net_addresses *)(uintptr_t)handle);
}

static bool fdn_net_bind_address_valid(const fdn_string *address) {
    size_t offset;
    if (address == NULL ||
        (address->length != 0 && address->data == NULL) ||
        !fdn_utf8_valid(address->data, address->length)) {
        return false;
    }
    for (offset = 0; offset < address->length; ++offset) {
        if (address->data[offset] == '\0') {
            return false;
        }
    }
    return true;
}

int32_t foundation_runtime_net_listen(const fdn_string *address, uint64_t port,
                                      uint64_t backlog, uint64_t *handle,
                                      uint64_t *bound_port) {
    fdn_net_socket native_socket = FDN_NET_INVALID_SOCKET;
    int family = AF_INET;
    struct sockaddr_storage storage;
    int length;
    int error;
    fdn_net_listener *listener;
    if (handle == NULL || bound_port == NULL) {
        fdn_panic_cstr("network listener output is null");
    }
    *handle = 0;
    *bound_port = 0;
    if (!fdn_net_bind_address_valid(address) || port > UINT64_C(65535) ||
        backlog == 0 || backlog > (uint64_t)INT_MAX) {
        return FDN_NET_INVALID_ADDRESS;
    }
    fdn_net_global_enter();
    const bool platform_ready = fdn_net_platform_start();
    fdn_net_global_leave();
    if (!platform_ready) {
        return FDN_NET_IO;
    }
    (void)memset(&storage, 0, sizeof(storage));
    if (address->length == 0) {
        struct sockaddr_in *value = (struct sockaddr_in *)&storage;
        value->sin_family = AF_INET;
        value->sin_addr.s_addr = htonl(INADDR_ANY);
        value->sin_port = htons((uint16_t)port);
        length = (int)sizeof(*value);
    } else {
#if defined(_WIN32)
        wchar_t *wide_address;
        int wide_length;
        if (address->length > (size_t)INT_MAX) {
            return FDN_NET_INVALID_ADDRESS;
        }
        wide_length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
                                          address->data, (int)address->length,
                                          NULL, 0);
        if (wide_length <= 0) {
            return FDN_NET_INVALID_ADDRESS;
        }
        wide_address = fdn_alloc(((size_t)wide_length + 1) * sizeof(*wide_address));
        if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, address->data,
                                (int)address->length, wide_address,
                                wide_length) != wide_length) {
            fdn_dealloc(wide_address);
            return FDN_NET_INVALID_ADDRESS;
        }
        wide_address[wide_length] = L'\0';
        {
            struct sockaddr_in *value = (struct sockaddr_in *)&storage;
            value->sin_family = AF_INET;
            value->sin_port = htons((uint16_t)port);
            if (InetPtonW(AF_INET, wide_address, &value->sin_addr) == 1) {
                length = (int)sizeof(*value);
            } else {
                struct sockaddr_in6 *value6 = (struct sockaddr_in6 *)&storage;
                (void)memset(&storage, 0, sizeof(storage));
                value6->sin6_family = AF_INET6;
                value6->sin6_port = htons((uint16_t)port);
                if (InetPtonW(AF_INET6, wide_address, &value6->sin6_addr) != 1) {
                    fdn_dealloc(wide_address);
                    return FDN_NET_INVALID_ADDRESS;
                }
                family = AF_INET6;
                length = (int)sizeof(*value6);
            }
        }
        fdn_dealloc(wide_address);
#else
        char *native_address;
        if (address->length == SIZE_MAX) {
            return FDN_NET_INVALID_ADDRESS;
        }
        native_address = fdn_alloc(address->length + 1);
        (void)memcpy(native_address, address->data, address->length);
        native_address[address->length] = '\0';
        {
            struct sockaddr_in *value = (struct sockaddr_in *)&storage;
            value->sin_family = AF_INET;
            value->sin_port = htons((uint16_t)port);
            if (inet_pton(AF_INET, native_address, &value->sin_addr) == 1) {
                length = (int)sizeof(*value);
            } else {
                struct sockaddr_in6 *value6 = (struct sockaddr_in6 *)&storage;
                (void)memset(&storage, 0, sizeof(storage));
                value6->sin6_family = AF_INET6;
                value6->sin6_port = htons((uint16_t)port);
                if (inet_pton(AF_INET6, native_address, &value6->sin6_addr) != 1) {
                    fdn_dealloc(native_address);
                    return FDN_NET_INVALID_ADDRESS;
                }
                family = AF_INET6;
                length = (int)sizeof(*value6);
            }
        }
        fdn_dealloc(native_address);
#endif
    }
    native_socket = (fdn_net_socket)socket(family, SOCK_STREAM, IPPROTO_TCP);
    if (native_socket == FDN_NET_INVALID_SOCKET) {
        return FDN_NET_IO;
    }
#if !defined(_WIN32)
    {
        const int enabled = 1;
        if (setsockopt(native_socket, SOL_SOCKET, SO_REUSEADDR, &enabled,
                       (socklen_t)sizeof(enabled)) != 0) {
            fdn_net_close_socket(native_socket);
            return FDN_NET_IO;
        }
    }
#endif
#if defined(_WIN32)
    if (bind(native_socket, (const struct sockaddr *)&storage, length) != 0) {
#else
    if (bind(native_socket, (const struct sockaddr *)&storage,
             (socklen_t)length) != 0) {
#endif
        error = fdn_net_last_error();
        fdn_net_close_socket(native_socket);
        return fdn_net_address_in_use(error) ? FDN_NET_ADDRESS_IN_USE
                                             : FDN_NET_IO;
    }
    if (listen(native_socket, (int)backlog) != 0 ||
        !fdn_net_socket_nonblocking(native_socket)) {
        fdn_net_close_socket(native_socket);
        return FDN_NET_IO;
    }
    (void)memset(&storage, 0, sizeof(storage));
#if defined(_WIN32)
    length = (int)sizeof(storage);
    if (getsockname(native_socket, (struct sockaddr *)&storage, &length) != 0) {
#else
    {
        socklen_t native_length = (socklen_t)sizeof(storage);
        if (getsockname(native_socket, (struct sockaddr *)&storage,
                        &native_length) != 0) {
#endif
            fdn_net_close_socket(native_socket);
            return FDN_NET_IO;
        }
#if !defined(_WIN32)
    }
#endif
    if (storage.ss_family == AF_INET) {
        *bound_port = (uint64_t)ntohs(((struct sockaddr_in *)&storage)->sin_port);
    } else if (storage.ss_family == AF_INET6) {
        *bound_port = (uint64_t)ntohs(((struct sockaddr_in6 *)&storage)->sin6_port);
    } else {
        fdn_net_close_socket(native_socket);
        return FDN_NET_IO;
    }
    listener = fdn_alloc(sizeof(*listener));
    listener->socket = native_socket;
    listener->local_path = NULL;
    listener->waiting = NULL;
    listener->references = 1;
#if defined(_WIN32)
    InitializeCriticalSection(&listener->lock);
#else
    if (pthread_mutex_init(&listener->lock, NULL) != 0) {
        fdn_dealloc(listener);
        fdn_net_close_socket(native_socket);
        fdn_panic_cstr("network listener initialization failed");
    }
#endif
    fdn_net_count_add(&fdn_net_listeners_count);
    *handle = (uint64_t)(uintptr_t)listener;
    return FDN_NET_OK;
}

int32_t foundation_runtime_net_local_listen(const fdn_string *path,
                                            uint64_t backlog,
                                            uint64_t *handle) {
#if defined(_WIN32)
    (void)path;
    (void)backlog;
    if (handle == NULL) fdn_panic_cstr("local listener output is null");
    *handle = 0;
    return FDN_NET_IO;
#else
    struct sockaddr_un address;
    fdn_net_socket native_socket = FDN_NET_INVALID_SOCKET;
    fdn_net_listener *listener;
    char *native_path;
    int error;
    if (handle == NULL) fdn_panic_cstr("local listener output is null");
    *handle = 0;
    if (!fdn_net_host_valid(path) || backlog == 0 || backlog > (uint64_t)INT_MAX ||
        path->length >= sizeof(address.sun_path)) {
        return FDN_NET_INVALID_ADDRESS;
    }
    native_path = fdn_alloc(path->length + 1);
    (void)memcpy(native_path, path->data, path->length);
    native_path[path->length] = '\0';
    (void)memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    (void)memcpy(address.sun_path, native_path, path->length + 1);
    native_socket = socket(AF_UNIX, SOCK_STREAM, 0);
    if (native_socket == FDN_NET_INVALID_SOCKET) {
        fdn_dealloc(native_path);
        return FDN_NET_IO;
    }
    if (bind(native_socket, (const struct sockaddr *)&address,
             (socklen_t)sizeof(address)) != 0) {
        error = fdn_net_last_error();
        fdn_net_close_socket(native_socket);
        fdn_dealloc(native_path);
        return fdn_net_address_in_use(error) ? FDN_NET_ADDRESS_IN_USE
                                             : FDN_NET_IO;
    }
    if (chmod(native_path, S_IRUSR | S_IWUSR) != 0 ||
        listen(native_socket, (int)backlog) != 0 ||
        !fdn_net_socket_nonblocking(native_socket)) {
        (void)unlink(native_path);
        fdn_net_close_socket(native_socket);
        fdn_dealloc(native_path);
        return FDN_NET_IO;
    }
    listener = fdn_alloc(sizeof(*listener));
    listener->socket = native_socket;
    listener->local_path = native_path;
    listener->waiting = NULL;
    listener->references = 1;
    if (pthread_mutex_init(&listener->lock, NULL) != 0) {
        (void)unlink(native_path);
        fdn_dealloc(native_path);
        fdn_dealloc(listener);
        fdn_net_close_socket(native_socket);
        fdn_panic_cstr("local listener initialization failed");
    }
    fdn_net_count_add(&fdn_net_listeners_count);
    *handle = (uint64_t)(uintptr_t)listener;
    return FDN_NET_OK;
#endif
}

int32_t foundation_runtime_net_local_dial(const fdn_string *path,
                                          uint64_t *handle) {
#if defined(_WIN32)
    (void)path;
    if (handle == NULL) fdn_panic_cstr("local connection output is null");
    *handle = 0;
    return FDN_NET_IO;
#else
    struct sockaddr_un address;
    fdn_net_socket native_socket = FDN_NET_INVALID_SOCKET;
    char *native_path;
    int error;
    if (handle == NULL) fdn_panic_cstr("local connection output is null");
    *handle = 0;
    if (!fdn_net_host_valid(path) || path->length >= sizeof(address.sun_path)) {
        return FDN_NET_INVALID_ADDRESS;
    }
    native_path = fdn_alloc(path->length + 1);
    (void)memcpy(native_path, path->data, path->length);
    native_path[path->length] = '\0';
    (void)memset(&address, 0, sizeof(address));
    address.sun_family = AF_UNIX;
    (void)memcpy(address.sun_path, native_path, path->length + 1);
    native_socket = socket(AF_UNIX, SOCK_STREAM, 0);
    if (native_socket == FDN_NET_INVALID_SOCKET) {
        fdn_dealloc(native_path);
        return FDN_NET_IO;
    }
    if (connect(native_socket, (const struct sockaddr *)&address,
                (socklen_t)sizeof(address)) != 0) {
        error = fdn_net_last_error();
        fdn_net_close_socket(native_socket);
        fdn_dealloc(native_path);
        return fdn_net_refused(error) ? FDN_NET_REFUSED : FDN_NET_IO;
    }
    fdn_dealloc(native_path);
    if (!fdn_net_socket_nonblocking(native_socket)) {
        fdn_net_close_socket(native_socket);
        return FDN_NET_IO;
    }
    *handle = (uint64_t)(uintptr_t)fdn_net_connection_open(native_socket);
    return FDN_NET_OK;
#endif
}

static void fdn_net_listener_destroy(fdn_net_listener *listener) {
    if (listener->socket != FDN_NET_INVALID_SOCKET) {
        fdn_net_close_socket(listener->socket);
    }
    if (listener->local_path != NULL) {
#if !defined(_WIN32)
        (void)unlink(listener->local_path);
#endif
        fdn_dealloc(listener->local_path);
    }
#if defined(_WIN32)
    DeleteCriticalSection(&listener->lock);
#else
    if (pthread_mutex_destroy(&listener->lock) != 0) {
        fdn_panic_cstr("network listener destroy failed");
    }
#endif
    fdn_dealloc(listener);
    fdn_net_count_remove(&fdn_net_listeners_count);
}

static void fdn_net_listener_release(fdn_net_listener *listener) {
    bool destroy;
    fdn_net_listener_enter(listener);
    if (listener->references == 0) {
        fdn_net_listener_leave(listener);
        fdn_panic_cstr("network listener reference underflow");
    }
    --listener->references;
    destroy = listener->references == 0;
    fdn_net_listener_leave(listener);
    if (destroy) {
        fdn_net_listener_destroy(listener);
    }
}

static void fdn_net_service_signal(fdn_net_service *service);

static void fdn_net_listener_close(fdn_net_listener *listener) {
    fdn_net_listener_enter(listener);
    const fdn_net_socket socket = listener->socket;
    listener->socket = FDN_NET_INVALID_SOCKET;
    /* A request leaves the list under the lock before its thread frees it. */
    for (fdn_net_request *request = listener->waiting; request != NULL;
         request = request->value.accept.next) {
        fdn_net_service_signal(request->service);
    }
    fdn_net_listener_leave(listener);
    if (socket != FDN_NET_INVALID_SOCKET) {
        fdn_net_close_socket(socket);
    }
}

int32_t foundation_runtime_net_listener_control(uint64_t handle,
                                                uint64_t *controller) {
    fdn_net_listener *listener = (fdn_net_listener *)(uintptr_t)handle;
    if (controller == NULL) {
        fdn_panic_cstr("network listener controller output is null");
    }
    *controller = 0;
    if (listener == NULL) {
        return FDN_NET_CLOSED;
    }
    fdn_net_listener_enter(listener);
    if (listener->socket == FDN_NET_INVALID_SOCKET) {
        fdn_net_listener_leave(listener);
        return FDN_NET_CLOSED;
    }
    if (listener->references == SIZE_MAX) {
        fdn_net_listener_leave(listener);
        fdn_panic_cstr("network listener reference overflow");
    }
    ++listener->references;
    fdn_net_listener_leave(listener);
    *controller = handle;
    return FDN_NET_OK;
}

void foundation_runtime_net_listener_close(uint64_t handle) {
    fdn_net_listener* listener = (fdn_net_listener*)(uintptr_t)handle;
    if (listener != NULL) {
        fdn_net_listener_close(listener);
        fdn_net_listener_release(listener);
    }
}

void foundation_runtime_net_listener_controller_close(uint64_t handle) {
    fdn_net_listener* listener = (fdn_net_listener*)(uintptr_t)handle;
    if (listener != NULL) {
        fdn_net_listener_close(listener);
        fdn_net_listener_release(listener);
    }
}

void foundation_runtime_net_listener_controller_release(uint64_t handle) {
    fdn_net_listener* listener = (fdn_net_listener*)(uintptr_t)handle;
    if (listener != NULL) {
        fdn_net_listener_release(listener);
    }
}

static fdn_net_connection *fdn_net_connection_open(fdn_net_socket socket) {
    fdn_net_connection *connection = fdn_alloc(sizeof(*connection));
    connection->socket = socket;
    connection->read_data = NULL;
    connection->read_first = 0;
    connection->read_length = 0;
    connection->read_capacity = 0;
    connection->references = 1;
    connection->halves = 0;
    connection->full_open = true;
    connection->read_open = true;
    connection->write_open = true;
    connection->read_eof = false;
#if defined(_WIN32)
    InitializeCriticalSection(&connection->lock);
#else
    if (pthread_mutex_init(&connection->lock, NULL) != 0) {
        fdn_dealloc(connection);
        fdn_net_close_socket(socket);
        fdn_panic_cstr("network connection initialization failed");
    }
#endif
    fdn_net_count_add(&fdn_net_connections_count);
    return connection;
}

static void fdn_net_connection_destroy(fdn_net_connection *connection) {
    if (connection->socket != FDN_NET_INVALID_SOCKET) {
        fdn_net_close_socket(connection->socket);
    }
    fdn_dealloc(connection->read_data);
#if defined(_WIN32)
    DeleteCriticalSection(&connection->lock);
#else
    if (pthread_mutex_destroy(&connection->lock) != 0) {
        fdn_panic_cstr("network connection destroy failed");
    }
#endif
    fdn_dealloc(connection);
    fdn_net_count_remove(&fdn_net_connections_count);
}

static void fdn_net_connection_release(fdn_net_connection *connection) {
    bool destroy;
    fdn_net_connection_enter(connection);
    if (connection->references == 0) {
        fdn_net_connection_leave(connection);
        fdn_panic_cstr("network connection reference underflow");
    }
    --connection->references;
    destroy = connection->references == 0;
    fdn_net_connection_leave(connection);
    if (destroy) {
        fdn_net_connection_destroy(connection);
    }
}

static void fdn_net_shutdown(fdn_net_socket socket, int direction) {
    if (socket == FDN_NET_INVALID_SOCKET) {
        return;
    }
#if defined(_WIN32)
    (void)shutdown(socket, direction == 0 ? SD_RECEIVE : SD_SEND);
#else
    (void)shutdown(socket, direction == 0 ? SHUT_RD : SHUT_WR);
#endif
}

/* Ends one direction. The descriptor stays open as long as a half is held: the other one may be
   using its number on another thread, and the system gives a closed number to the next socket. */
static void fdn_net_close_half(fdn_net_connection *connection, bool reader) {
    fdn_net_connection_enter(connection);
    bool *open = reader ? &connection->read_open : &connection->write_open;
    if (*open) {
        *open = false;
        fdn_net_shutdown(connection->socket, reader ? 0 : 1);
    }
    fdn_net_connection_leave(connection);
}

/* Gives a half back. The last one takes the descriptor with it. */
static void fdn_net_drop_half(fdn_net_connection *connection, bool reader) {
    fdn_net_socket socket = FDN_NET_INVALID_SOCKET;
    fdn_net_connection_enter(connection);
    bool *open = reader ? &connection->read_open : &connection->write_open;
    if (connection->halves == 0) {
        fdn_net_connection_leave(connection);
        fdn_panic_cstr("network connection half closed twice");
    }
    if (--connection->halves == 0) {
        socket = connection->socket;
        connection->socket = FDN_NET_INVALID_SOCKET;
    } else if (*open) {
        fdn_net_shutdown(connection->socket, reader ? 0 : 1);
    }
    *open = false;
    fdn_net_connection_leave(connection);
    fdn_net_close_socket(socket);
    fdn_net_connection_release(connection);
}

int32_t foundation_runtime_net_split(uint64_t handle, uint64_t *reader,
                                     uint64_t *writer) {
    fdn_net_connection *connection = (fdn_net_connection *)(uintptr_t)handle;
    if (reader == NULL || writer == NULL) {
        fdn_panic_cstr("network split output is null");
    }
    *reader = 0;
    *writer = 0;
    if (connection == NULL) {
        return FDN_NET_CLOSED;
    }
    fdn_net_connection_enter(connection);
    if (!connection->full_open || connection->socket == FDN_NET_INVALID_SOCKET) {
        fdn_net_connection_leave(connection);
        return FDN_NET_CLOSED;
    }
    connection->full_open = false;
    connection->references = 3;
    connection->halves = 2;
    fdn_net_connection_leave(connection);
    *reader = handle;
    *writer = handle;
    return FDN_NET_OK;
}

int32_t foundation_runtime_net_split_controlled(uint64_t handle,
                                                uint64_t *reader,
                                                uint64_t *writer,
                                                uint64_t *controller) {
    fdn_net_connection *connection = (fdn_net_connection *)(uintptr_t)handle;
    if (reader == NULL || writer == NULL || controller == NULL) {
        fdn_panic_cstr("network controlled split output is null");
    }
    *reader = 0;
    *writer = 0;
    *controller = 0;
    if (connection == NULL) {
        return FDN_NET_CLOSED;
    }
    fdn_net_connection_enter(connection);
    if (!connection->full_open || connection->socket == FDN_NET_INVALID_SOCKET) {
        fdn_net_connection_leave(connection);
        return FDN_NET_CLOSED;
    }
    connection->full_open = false;
    connection->references = 4;
    connection->halves = 2;
    fdn_net_connection_leave(connection);
    *reader = handle;
    *writer = handle;
    *controller = handle;
    return FDN_NET_OK;
}

int32_t foundation_runtime_net_peer_address(uint64_t handle,
                                            fdn_string *address) {
    fdn_net_connection *connection = (fdn_net_connection *)(uintptr_t)handle;
    struct sockaddr_storage peer;
#if defined(_WIN32)
    int peer_length = (int)sizeof(peer);
#else
    socklen_t peer_length = (socklen_t)sizeof(peer);
#endif
    fdn_net_socket socket;
    const void *native_address;
    char text[INET6_ADDRSTRLEN];
    size_t length;
    char *copy;

    if (address == NULL) {
        fdn_panic_cstr("network peer address output is null");
    }
    fdn_string_drop(address);
    *address = fdn_string_static("", 0);
    if (connection == NULL) {
        return FDN_NET_CLOSED;
    }

    fdn_net_connection_enter(connection);
    socket = connection->socket;
    fdn_net_connection_leave(connection);
    if (socket == FDN_NET_INVALID_SOCKET) {
        return FDN_NET_CLOSED;
    }

    (void)memset(&peer, 0, sizeof(peer));
    if (getpeername(socket, (struct sockaddr *)&peer, &peer_length) != 0) {
        return FDN_NET_IO;
    }
    if (peer.ss_family == AF_INET) {
        const struct sockaddr_in *ipv4 = (const struct sockaddr_in *)&peer;
        native_address = &ipv4->sin_addr;
    } else if (peer.ss_family == AF_INET6) {
        const struct sockaddr_in6 *ipv6 = (const struct sockaddr_in6 *)&peer;
        native_address = &ipv6->sin6_addr;
    } else {
        return FDN_NET_IO;
    }
    if (inet_ntop(peer.ss_family, native_address, text, sizeof(text)) == NULL) {
        return FDN_NET_IO;
    }

    length = strlen(text);
    if (length == 0) {
        return FDN_NET_IO;
    }
    copy = fdn_alloc(length);
    (void)memcpy(copy, text, length);
    address->data = copy;
    address->length = length;
    address->owned = 1;
    return FDN_NET_OK;
}

int32_t foundation_runtime_net_connection_take_socket(uint64_t handle,
                                                      uint64_t *result) {
    fdn_net_connection *connection = (fdn_net_connection *)(uintptr_t)handle;
    fdn_net_socket socket;
    if (connection == NULL || result == NULL) {
        return FDN_NET_CLOSED;
    }
    *result = 0;
    fdn_net_connection_enter(connection);
    if (!connection->full_open || connection->socket == FDN_NET_INVALID_SOCKET ||
        connection->read_length != 0) {
        fdn_net_connection_leave(connection);
        return FDN_NET_CLOSED;
    }
    socket = connection->socket;
    connection->socket = FDN_NET_INVALID_SOCKET;
    connection->full_open = false;
    connection->read_open = false;
    connection->write_open = false;
    fdn_net_connection_leave(connection);
#if defined(_WIN32)
    *result = (uint64_t)socket;
#else
    *result = (uint64_t)(unsigned int)socket;
#endif
    return FDN_NET_OK;
}

void foundation_runtime_net_connection_close(uint64_t handle) {
    fdn_net_connection *connection = (fdn_net_connection *)(uintptr_t)handle;
    fdn_net_socket socket = FDN_NET_INVALID_SOCKET;
    if (connection == NULL) {
        return;
    }
    fdn_net_connection_enter(connection);
    if (connection->full_open) {
        connection->full_open = false;
        connection->read_open = false;
        connection->write_open = false;
        socket = connection->socket;
        connection->socket = FDN_NET_INVALID_SOCKET;
    }
    fdn_net_connection_leave(connection);
    fdn_net_close_socket(socket);
    fdn_net_connection_release(connection);
}

void foundation_runtime_net_reader_close(uint64_t handle) {
    fdn_net_connection *connection = (fdn_net_connection *)(uintptr_t)handle;
    if (connection != NULL) {
        fdn_net_drop_half(connection, true);
    }
}

void foundation_runtime_net_writer_close(uint64_t handle) {
    fdn_net_connection *connection = (fdn_net_connection *)(uintptr_t)handle;
    if (connection != NULL) {
        fdn_net_drop_half(connection, false);
    }
}

void foundation_runtime_net_controller_close(uint64_t handle) {
    fdn_net_connection *connection = (fdn_net_connection *)(uintptr_t)handle;
    if (connection != NULL) {
        fdn_net_connection_release(connection);
    }
}

void foundation_runtime_net_controller_abort(uint64_t handle) {
    fdn_net_connection *connection = (fdn_net_connection *)(uintptr_t)handle;
    if (connection == NULL) {
        return;
    }
    fdn_net_connection_enter(connection);
    if (connection->socket != FDN_NET_INVALID_SOCKET) {
        connection->read_open = false;
        connection->write_open = false;
        fdn_net_shutdown(connection->socket, 0);
        fdn_net_shutdown(connection->socket, 1);
    }
    fdn_net_connection_leave(connection);
    fdn_net_connection_release(connection);
}

static bool fdn_net_service_wake_open(fdn_net_service *service) {
#if defined(_WIN32)
    struct sockaddr_in address;
    int length = (int)sizeof(address);
    service->wake_read = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    service->wake_write = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
    if (service->wake_read == INVALID_SOCKET || service->wake_write == INVALID_SOCKET) {
        fdn_net_close_socket(service->wake_read);
        fdn_net_close_socket(service->wake_write);
        return false;
    }
    (void)memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(UINT32_C(0x7f000001));
    address.sin_port = 0;
    if (bind(service->wake_read, (const struct sockaddr *)&address,
             (int)sizeof(address)) != 0 ||
        getsockname(service->wake_read, (struct sockaddr *)&address, &length) != 0 ||
        connect(service->wake_write, (const struct sockaddr *)&address,
                (int)sizeof(address)) != 0 ||
        !fdn_net_nonblocking(service->wake_read) ||
        !fdn_net_nonblocking(service->wake_write)) {
        fdn_net_close_socket(service->wake_read);
        fdn_net_close_socket(service->wake_write);
        return false;
    }
    return true;
#else
    int descriptors[2];
    if (pipe(descriptors) != 0) {
        return false;
    }
    service->wake_read = descriptors[0];
    service->wake_write = descriptors[1];
    if (!fdn_net_nonblocking(service->wake_read) ||
        !fdn_net_nonblocking(service->wake_write)) {
        fdn_net_close_socket(service->wake_read);
        fdn_net_close_socket(service->wake_write);
        return false;
    }
    return true;
#endif
}

static void fdn_net_service_signal(fdn_net_service *service) {
    const char byte = 1;
#if defined(_WIN32)
    const int result = send(service->wake_write, &byte, 1, 0);
    if (result < 0 && !fdn_net_would_block(WSAGetLastError())) {
        fdn_panic_cstr("network service wake failed");
    }
#else
    const ssize_t result = write(service->wake_write, &byte, 1);
    if (result < 0 && errno != EAGAIN && errno != EWOULDBLOCK) {
        fdn_panic_cstr("network service wake failed");
    }
#endif
}

static void fdn_net_service_drain(fdn_net_service *service) {
    char bytes[64];
#if defined(_WIN32)
    if (recv(service->wake_read, bytes, (int)sizeof(bytes), 0) < 0 &&
        !fdn_net_would_block(WSAGetLastError())) {
        fdn_panic_cstr("network service wake drain failed");
    }
#else
    if (read(service->wake_read, bytes, sizeof(bytes)) < 0 && errno != EAGAIN &&
        errno != EWOULDBLOCK && errno != EINTR) {
        fdn_panic_cstr("network service wake drain failed");
    }
#endif
}

static void fdn_net_service_destroy(fdn_net_service *service) {
    fdn_net_close_socket(service->wake_read);
    fdn_net_close_socket(service->wake_write);
    free(service->requests);
    free(service->descriptors);
    free(service);
}

#if defined(_WIN32)
static INIT_ONCE fdn_net_service_once = INIT_ONCE_STATIC_INIT;
static DWORD fdn_net_service_key = FLS_OUT_OF_INDEXES;

static void WINAPI fdn_net_service_leave_thread(void *raw) {
    fdn_net_current_service = NULL;
    if (raw != NULL) fdn_net_service_destroy(raw);
}

static BOOL CALLBACK fdn_net_service_init(PINIT_ONCE once, void *parameter, void **context) {
    (void)once;
    (void)parameter;
    (void)context;
    fdn_net_service_key = FlsAlloc(fdn_net_service_leave_thread);
    return fdn_net_service_key != FLS_OUT_OF_INDEXES;
}

static bool fdn_net_service_register(fdn_net_service *service) {
    return InitOnceExecuteOnce(&fdn_net_service_once, fdn_net_service_init, NULL, NULL) &&
           FlsSetValue(fdn_net_service_key, service);
}
#else
static pthread_once_t fdn_net_service_once = PTHREAD_ONCE_INIT;
static pthread_key_t fdn_net_service_key;
static bool fdn_net_service_key_ready;

static void fdn_net_service_leave_thread(void *raw) {
    fdn_net_current_service = NULL;
    fdn_net_service_destroy(raw);
}

static void fdn_net_service_init(void) {
    fdn_net_service_key_ready =
        pthread_key_create(&fdn_net_service_key, fdn_net_service_leave_thread) == 0;
}

static bool fdn_net_service_register(fdn_net_service *service) {
    return pthread_once(&fdn_net_service_once, fdn_net_service_init) == 0 &&
           fdn_net_service_key_ready &&
           pthread_setspecific(fdn_net_service_key, service) == 0;
}
#endif

/* The service stays with its thread and is no block that the program holds, so its memory is not
   counted as one. */
static fdn_net_service *fdn_net_service_here(void) {
    fdn_net_service *service = fdn_net_current_service;
    if (service != NULL) return service;
    service = calloc(1, sizeof(*service));
    if (service == NULL) return NULL;
    service->wake_read = FDN_NET_INVALID_SOCKET;
    service->wake_write = FDN_NET_INVALID_SOCKET;
    if (!fdn_net_service_wake_open(service)) {
        free(service);
        return NULL;
    }
    if (!fdn_net_service_register(service)) {
        fdn_net_service_destroy(service);
        return NULL;
    }
    fdn_net_current_service = service;
    return service;
}

static bool fdn_net_service_grow(fdn_net_service *service) {
    if (service->count < service->capacity) return true;
    const size_t capacity = service->capacity == 0 ? 16 : service->capacity * 2;
    if (capacity < service->capacity || capacity >= SIZE_MAX / sizeof(fdn_net_pollfd)) return false;
    fdn_net_request **requests =
        realloc(service->requests, capacity * sizeof(*requests));
    if (requests == NULL) return false;
    service->requests = requests;
    fdn_net_pollfd *descriptors =
        realloc(service->descriptors, (capacity + 1) * sizeof(*descriptors));
    if (descriptors == NULL) return false;
    service->descriptors = descriptors;
    service->capacity = capacity;
    return true;
}

/* Ends a request that is no longer in the list of its service. */
static int32_t fdn_net_read_lines_failed(fdn_net_request *request, int32_t status);

static void fdn_net_request_finish(fdn_net_request *request, int32_t status) {
    fdn_reactor_operation *operation = request->operation;
    if (request->kind == FDN_NET_REQUEST_ACCEPT) {
        fdn_net_listener *listener = request->value.accept.listener;
        fdn_net_listener_enter(listener);
        fdn_net_request **slot = &listener->waiting;
        while (*slot != request) {
            if (*slot == NULL) fdn_panic_cstr("network listener lost request");
            slot = &(*slot)->value.accept.next;
        }
        *slot = request->value.accept.next;
        fdn_net_listener_leave(listener);
    } else if (request->kind == FDN_NET_REQUEST_CONNECT &&
               request->socket != FDN_NET_INVALID_SOCKET) {
        fdn_net_close_socket(request->socket);
    } else if (request->kind == FDN_NET_REQUEST_WRITE_ALL && status != FDN_NET_OK) {
        fdn_net_close_half(request->value.write.connection, false);
    } else if (request->kind == FDN_NET_REQUEST_READ_LINE) {
        status = fdn_net_read_lines_failed(request, status);
    } else if (request->kind == FDN_NET_REQUEST_RECEIVE) {
        fdn_net_datagram *datagram = request->value.receive.datagram;
        fdn_net_datagram_enter(datagram);
        datagram->waiting = NULL;
        fdn_net_datagram_leave(datagram);
    }
    fdn_dealloc(request);
    fdn_net_count_remove(&fdn_net_requests_count);
    fdn_reactor_complete(operation, status);
}

static int32_t fdn_net_accept_ready(fdn_net_request *request) {
    fdn_net_listener *listener = request->value.accept.listener;
    fdn_net_listener_enter(listener);
    if (listener->socket == FDN_NET_INVALID_SOCKET ||
        listener->socket != request->socket) {
        fdn_net_listener_leave(listener);
        return FDN_NET_CLOSED;
    }
    for (;;) {
        fdn_net_socket native_socket =
            (fdn_net_socket)accept(request->socket, NULL, NULL);
        if (native_socket != FDN_NET_INVALID_SOCKET) {
            if (!fdn_net_socket_nonblocking(native_socket)) {
                fdn_net_close_socket(native_socket);
                fdn_net_listener_leave(listener);
                return FDN_NET_IO;
            }
            fdn_net_connection *connection = fdn_net_connection_open(native_socket);
            *request->value.accept.result = (uint64_t)(uintptr_t)connection;
            fdn_net_listener_leave(listener);
            return FDN_NET_OK;
        }
        const int error = fdn_net_last_error();
        if (fdn_net_interrupted(error)) {
            continue;
        }
        if (fdn_net_would_block(error)) {
            fdn_net_listener_leave(listener);
            return FDN_NET_PENDING;
        }
        fdn_net_listener_leave(listener);
        return fdn_net_closed_error(error) ? FDN_NET_CLOSED : FDN_NET_IO;
    }
}

static int32_t fdn_net_connect_next(fdn_net_request *request) {
    fdn_net_addresses *addresses = request->value.connect.addresses;
    while (request->value.connect.index < addresses->count) {
        const fdn_net_address *address =
            &addresses->items[request->value.connect.index++];
        const int family = address->value.ss_family;
        fdn_net_socket native_socket =
            (fdn_net_socket)socket(family, SOCK_STREAM, IPPROTO_TCP);
        if (native_socket == FDN_NET_INVALID_SOCKET) {
            continue;
        }
        if (!fdn_net_socket_nonblocking(native_socket)) {
            fdn_net_close_socket(native_socket);
            continue;
        }
#if defined(_WIN32)
        const int result = connect(native_socket, (const struct sockaddr *)&address->value,
                                   address->length);
#else
        const int result = connect(native_socket, (const struct sockaddr *)&address->value,
                                   (socklen_t)address->length);
#endif
        if (result == 0) {
            fdn_net_connection *connection = fdn_net_connection_open(native_socket);
            *request->value.connect.result = (uint64_t)(uintptr_t)connection;
            request->socket = FDN_NET_INVALID_SOCKET;
            return FDN_NET_OK;
        }
        const int error = fdn_net_last_error();
        if (fdn_net_would_block(error)) {
            request->socket = native_socket;
            return FDN_NET_PENDING;
        }
        if (fdn_net_refused(error)) {
            request->value.connect.refused = true;
        }
        fdn_net_close_socket(native_socket);
    }
    return request->value.connect.refused ? FDN_NET_REFUSED : FDN_NET_IO;
}

static int32_t fdn_net_connect_ready(fdn_net_request *request) {
    int error = 0;
#if defined(_WIN32)
    int length = (int)sizeof(error);
    if (getsockopt(request->socket, SOL_SOCKET, SO_ERROR, (char *)&error, &length) != 0) {
        error = fdn_net_last_error();
    }
#else
    socklen_t length = (socklen_t)sizeof(error);
    if (getsockopt(request->socket, SOL_SOCKET, SO_ERROR, &error, &length) != 0) {
        error = fdn_net_last_error();
    }
#endif
    if (error == 0) {
        fdn_net_connection *connection = fdn_net_connection_open(request->socket);
        *request->value.connect.result = (uint64_t)(uintptr_t)connection;
        request->socket = FDN_NET_INVALID_SOCKET;
        return FDN_NET_OK;
    }
    if (fdn_net_refused(error)) {
        request->value.connect.refused = true;
    }
    fdn_net_close_socket(request->socket);
    request->socket = FDN_NET_INVALID_SOCKET;
    return fdn_net_connect_next(request);
}

/* Hands out length bytes of what arrived and forgets the first consumed ones. */
static int32_t fdn_net_read_publish(fdn_net_connection *connection, fdn_net_read_mode mode,
                                    size_t length, size_t consumed, fdn_string *text,
                                    uint64_t *bytes) {
    const char *source = connection->read_data + connection->read_first;
    char *data = NULL;
    const bool binary = mode == FDN_NET_READ_EXACT_BYTES || mode == FDN_NET_READ_SOME_BYTES;
    if (!binary && !fdn_utf8_valid(source, length)) {
        connection->read_length = 0;
        fdn_net_close_half(connection, true);
        return FDN_NET_INVALID_UTF8;
    }
    if (length != 0) {
        data = fdn_alloc(length);
        (void)memcpy(data, source, length);
    }
    connection->read_length -= consumed;
    connection->read_first = connection->read_length == 0 ? 0 : connection->read_first + consumed;
    if (binary) {
        uint64_t handle = 0;
        if (fdn_bytes_adopt((uint8_t *)data, length, length, &handle) != 0) {
            if (data != NULL) {
                (void)memset(data, 0, length);
                fdn_dealloc(data);
            }
            return FDN_NET_IO;
        }
        *bytes = handle;
    } else if (length == 0) {
        *text = fdn_string_static("", 0);
    } else {
        /* The task may end before it takes the text, so every byte of the string is written. */
        *(fdn_text *)(void *)text = (fdn_text){data, length, 1};
    }
    return FDN_NET_OK;
}

/* Reads a line from what arrived already. */
static int32_t fdn_net_read_line_buffered(fdn_net_connection *connection, size_t limit,
                                          fdn_string *text) {
    const size_t arrived = connection->read_length;
    if (arrived == 0) return connection->read_eof ? FDN_NET_EOF : FDN_NET_PENDING;
    const char *source = connection->read_data + connection->read_first;
    const char *end = memchr(source, '\n', arrived);
    const size_t whole = end == NULL ? arrived : (size_t)(end - source);
    const size_t length = whole != 0 && source[whole - 1] == '\r' ? whole - 1 : whole;
    if (length > limit) {
        connection->read_length = 0;
        fdn_net_close_half(connection, true);
        return FDN_NET_LINE_TOO_LONG;
    }
    if (end == NULL && !connection->read_eof) return FDN_NET_PENDING;
    return fdn_net_read_publish(connection, FDN_NET_READ_LINE, length,
                                end == NULL ? arrived : whole + 1, text, NULL);
}

/* Hands out the lines before the first one that is no text. */
static void fdn_net_read_lines_valid(const char *source, size_t length,
                                                   fdn_string *text) {
    size_t valid = 0;
    while (valid < length) {
        const char *end = memchr(source + valid, '\n', length - valid);
        const size_t next = end == NULL ? length : (size_t)(end - source) + 1;
        if (!fdn_utf8_valid(source + valid, next - valid)) break;
        valid = next;
    }
    if (valid == 0) return;
    char *data = fdn_alloc(valid);
    (void)memcpy(data, source, valid);
    *(fdn_text *)(void *)text = (fdn_text){data, valid, 1};
}

/* Hands out the whole lines with their breaks, and tells why there are no more. */
static int32_t fdn_net_read_lines_publish(fdn_net_request *request, size_t consumed,
                                          int32_t ended) {
    fdn_net_connection *connection = request->value.read.connection;
    const char *source = connection->read_data + connection->read_first;
    const size_t length = request->value.read.whole;
    fdn_string *text = request->value.read.text_result;
    const int32_t status = fdn_net_read_publish(connection, FDN_NET_READ_LINE, length, consumed,
                                                text, NULL);
    if (status == FDN_NET_OK) return ended;
    fdn_net_read_lines_valid(source, length, text);
    return status;
}

/* Reads lines up to an empty one from what arrived already. */
static int32_t fdn_net_read_lines_buffered(fdn_net_request *request) {
    fdn_net_connection *connection = request->value.read.connection;
    const size_t arrived = connection->read_length;
    while (request->value.read.lines < request->value.read.most) {
        const size_t first = request->value.read.whole;
        if (first == arrived) {
            if (!connection->read_eof) return FDN_NET_PENDING;
            return fdn_net_read_lines_publish(request, first, FDN_NET_EOF);
        }
        const char *source = connection->read_data + connection->read_first + first;
        const char *end = memchr(source, '\n', arrived - first);
        const size_t whole = end == NULL ? arrived - first : (size_t)(end - source);
        const size_t length = whole != 0 && source[whole - 1] == '\r' ? whole - 1 : whole;
        if (length > request->value.read.limit) {
            const int32_t status =
                fdn_net_read_lines_publish(request, first, FDN_NET_LINE_TOO_LONG);
            connection->read_length = 0;
            fdn_net_close_half(connection, true);
            return status;
        }
        if (end == NULL && !connection->read_eof) return FDN_NET_PENDING;
        const size_t next = end == NULL ? arrived : first + whole + 1;
        if (length == 0) return fdn_net_read_lines_publish(request, next, FDN_NET_OK);
        request->value.read.whole = next;
        ++request->value.read.lines;
    }
    return fdn_net_read_lines_publish(request, request->value.read.whole, FDN_NET_FULL);
}

static int32_t fdn_net_read_buffered(fdn_net_request *request) {
    fdn_net_connection *connection = request->value.read.connection;
    const fdn_net_read_mode mode = request->value.read.mode;
    const size_t limit = request->value.read.limit;
    if (mode == FDN_NET_READ_LINES) return fdn_net_read_lines_buffered(request);
    if (mode == FDN_NET_READ_LINE) {
        return fdn_net_read_line_buffered(connection, limit, request->value.read.text_result);
    }
    size_t length = limit;
    if (mode == FDN_NET_READ_SOME_BYTES && connection->read_length < limit) {
        length = connection->read_length;
    }
    if (connection->read_length < length || (length == 0 && mode == FDN_NET_READ_SOME_BYTES)) {
        return connection->read_eof ? FDN_NET_EOF : FDN_NET_PENDING;
    }
    return fdn_net_read_publish(connection, mode, length, length,
                                request->value.read.text_result,
                                request->value.read.bytes_result);
}

/* Lines that came whole before a failure still reach the program. */
static int32_t fdn_net_read_lines_failed(fdn_net_request *request, int32_t status) {
    if (request->value.read.mode != FDN_NET_READ_LINES || request->value.read.whole == 0 ||
        (status != FDN_NET_TIMEOUT && status != FDN_NET_CLOSED && status != FDN_NET_IO)) {
        return status;
    }
    return fdn_net_read_lines_publish(request, request->value.read.whole, status);
}

#define FDN_NET_READ_ROOM ((size_t)4096)

/* Makes room behind what arrived and returns how much there is. */
static size_t fdn_net_read_room(fdn_net_connection *connection) {
    const size_t used = connection->read_first + connection->read_length;
    if (connection->read_capacity - used >= FDN_NET_READ_ROOM) {
        return connection->read_capacity - used;
    }
    if (SIZE_MAX / 2 - connection->read_length < FDN_NET_READ_ROOM) {
        fdn_panic_cstr("network read buffer overflow");
    }
    const size_t required = connection->read_length + FDN_NET_READ_ROOM;
    /* What was taken leaves its place, as long as that frees half of the memory. */
    if (required > connection->read_capacity || connection->read_first < connection->read_length) {
        size_t capacity =
            connection->read_capacity == 0 ? FDN_NET_READ_ROOM : connection->read_capacity;
        while (capacity < required || capacity == connection->read_capacity) {
            capacity *= 2;
        }
        char *grown = fdn_alloc(capacity);
        if (connection->read_length != 0) {
            (void)memcpy(grown, connection->read_data + connection->read_first,
                         connection->read_length);
        }
        fdn_dealloc(connection->read_data);
        connection->read_data = grown;
        connection->read_capacity = capacity;
    } else {
        (void)memmove(connection->read_data, connection->read_data + connection->read_first,
                      connection->read_length);
    }
    connection->read_first = 0;
    return connection->read_capacity - connection->read_length;
}

static int32_t fdn_net_read_ready(fdn_net_request *request) {
    fdn_net_connection *connection = request->value.read.connection;
    for (;;) {
        const size_t room = fdn_net_read_room(connection);
        char *place = connection->read_data + connection->read_first + connection->read_length;
#if defined(_WIN32)
        const int count =
            recv(request->socket, place, room > (size_t)INT_MAX ? INT_MAX : (int)room, 0);
#else
        const ssize_t count = recv(request->socket, place, room, 0);
#endif
        if (count > 0) {
            connection->read_length += (size_t)count;
            const int32_t status = fdn_net_read_buffered(request);
            if (status != FDN_NET_PENDING) {
                return status;
            }
            continue;
        }
        if (count == 0) {
            connection->read_eof = true;
            return fdn_net_read_buffered(request);
        }
        const int error = fdn_net_last_error();
        if (fdn_net_interrupted(error)) {
            continue;
        }
        if (fdn_net_would_block(error)) {
            return FDN_NET_PENDING;
        }
        return fdn_net_closed_error(error) ? FDN_NET_CLOSED : FDN_NET_IO;
    }
}

static int32_t fdn_net_write_ready(fdn_net_request *request) {
    while (request->value.write.offset < request->value.write.length) {
        const size_t remaining =
            request->value.write.length - request->value.write.offset;
        const size_t amount = remaining > (size_t)INT_MAX ? (size_t)INT_MAX : remaining;
#if defined(_WIN32)
        const int count = send(request->socket,
                               request->value.write.data +
                                   request->value.write.offset,
                               (int)amount, 0);
#else
        const ssize_t count = send(request->socket,
                                   request->value.write.data +
                                       request->value.write.offset,
                                   amount, fdn_net_send_flags());
#endif
        if (count > 0) {
            request->value.write.offset += (size_t)count;
            continue;
        }
        if (count == 0) {
            return FDN_NET_CLOSED;
        }
        const int error = fdn_net_last_error();
        if (fdn_net_interrupted(error)) {
            continue;
        }
        if (fdn_net_would_block(error)) {
            return FDN_NET_PENDING;
        }
        return fdn_net_closed_error(error) ? FDN_NET_CLOSED : FDN_NET_IO;
    }
    return FDN_NET_OK;
}

static short fdn_net_request_events(const fdn_net_request *request) {
    return request->kind == FDN_NET_REQUEST_ACCEPT || request->kind == FDN_NET_REQUEST_READ_LINE ||
                   request->kind == FDN_NET_REQUEST_RECEIVE
               ? FDN_NET_POLL_READ
               : FDN_NET_POLL_WRITE;
}

static bool fdn_net_datagram_aborted(fdn_net_datagram *datagram) {
    fdn_net_datagram_enter(datagram);
    const bool aborted = datagram->aborted;
    fdn_net_datagram_leave(datagram);
    return aborted;
}

static int32_t fdn_net_receive_ready(fdn_net_request *request);

static int32_t fdn_net_request_ready(fdn_net_request *request) {
    switch (request->kind) {
        case FDN_NET_REQUEST_ACCEPT:
            return fdn_net_accept_ready(request);
        case FDN_NET_REQUEST_CONNECT:
            return fdn_net_connect_ready(request);
        case FDN_NET_REQUEST_READ_LINE:
            return fdn_net_read_ready(request);
        case FDN_NET_REQUEST_RECEIVE:
            return fdn_net_receive_ready(request);
        case FDN_NET_REQUEST_WRITE_ALL:
            break;
    }
    return fdn_net_write_ready(request);
}

/* Sleeps until a descriptor is ready or the deadline is over. */
static int fdn_net_poll(fdn_net_pollfd *descriptors, size_t count, uint64_t deadline) {
    uint64_t remaining = UINT64_MAX;
    if (deadline == 0) {
        remaining = 0;
    } else if (deadline != UINT64_MAX) {
        const uint64_t now = foundation_runtime_time_monotonic_nanoseconds();
        remaining = deadline > now ? deadline - now : 0;
    }
#if defined(__linux__)
    if (remaining == UINT64_MAX || remaining == 0) {
        return poll(descriptors, (nfds_t)count, remaining == 0 ? 0 : -1);
    }
    const struct timespec limit = {
        .tv_sec = (time_t)(remaining / UINT64_C(1000000000)),
        .tv_nsec = (long)(remaining % UINT64_C(1000000000)),
    };
    return ppoll(descriptors, (nfds_t)count, &limit, NULL);
#else
    int milliseconds = -1;
    if (remaining != UINT64_MAX) {
        uint64_t whole = remaining / UINT64_C(1000000);
#if defined(_WIN32)
        if (remaining % UINT64_C(1000000) != 0) ++whole;
#else
        if (whole == 0 && remaining != 0) {
            const struct timespec rest = {.tv_sec = 0, .tv_nsec = (long)remaining};
            (void)nanosleep(&rest, NULL);
        }
#endif
        milliseconds = whole > (uint64_t)INT_MAX ? INT_MAX : (int)whole;
    }
#if defined(_WIN32)
    if (count > (size_t)ULONG_MAX) {
        fdn_panic_cstr("network poll descriptor count overflow");
    }
    return WSAPoll(descriptors, (ULONG)count, milliseconds);
#else
    return poll(descriptors, (nfds_t)count, milliseconds);
#endif
#endif
}

static void fdn_net_service_wait(void *context, uint64_t deadline) {
    fdn_net_service *service = context;
    uint64_t first = deadline;
    const size_t count = service->count;
    for (size_t index = 0; index < count; ++index) {
        if (service->requests[index]->deadline < first) first = service->requests[index]->deadline;
    }
    const int ready = fdn_net_poll(service->descriptors, count + 1, first);
    if (ready < 0) {
        if (fdn_net_interrupted(fdn_net_last_error())) return;
        fdn_panic_cstr("network service poll failed");
    }
    const bool woken = ready > 0 && service->descriptors[0].revents != 0;
    if (woken) fdn_net_service_drain(service);
    if (ready == 0 && first == deadline) return;
    uint64_t now = 0;
    size_t kept = 0;
    for (size_t index = 0; index < count; ++index) {
        fdn_net_request *request = service->requests[index];
        int32_t status = FDN_NET_PENDING;
        /* Whoever closes a listener wakes its requests, because its descriptor tells nothing. */
        if ((ready > 0 && service->descriptors[index + 1].revents != 0) ||
            (woken && request->kind == FDN_NET_REQUEST_ACCEPT)) {
            status = fdn_net_request_ready(request);
        } else if (woken && request->kind == FDN_NET_REQUEST_RECEIVE &&
                   fdn_net_datagram_aborted(request->value.receive.datagram)) {
            status = FDN_NET_CLOSED;
        }
        if (status == FDN_NET_PENDING && request->deadline != UINT64_MAX) {
            if (now == 0) now = foundation_runtime_time_monotonic_nanoseconds();
            if (now >= request->deadline) status = FDN_NET_TIMEOUT;
        }
        if (status != FDN_NET_PENDING) {
            fdn_net_request_finish(request, status);
            continue;
        }
        service->requests[kept] = request;
        service->descriptors[++kept] = (fdn_net_pollfd){
            .fd = request->socket, .events = fdn_net_request_events(request)};
    }
    service->count = kept;
    if (kept == 0) {
        fdn_net_count_remove(&fdn_net_services_count);
        fdn_task_set_wait_source(NULL, NULL, NULL);
    }
}

static void fdn_net_service_interrupt(void *context) { fdn_net_service_signal(context); }

/* Lets the thread wait for a request. The request moves to memory of its own. */
static bool fdn_net_submit(const fdn_net_request *asked) {
    fdn_net_service *service = fdn_net_service_here();
    if (service == NULL || !fdn_net_service_grow(service)) return false;
    fdn_net_request *request = fdn_alloc(sizeof(*request));
    *request = *asked;
    request->service = service;
    if (request->kind == FDN_NET_REQUEST_ACCEPT) {
        fdn_net_listener *listener = request->value.accept.listener;
        request->value.accept.next = listener->waiting;
        listener->waiting = request;
    } else if (request->kind == FDN_NET_REQUEST_RECEIVE) {
        request->value.receive.datagram->waiting = request;
    }
    service->descriptors[0] =
        (fdn_net_pollfd){.fd = service->wake_read, .events = FDN_NET_POLL_READ};
    service->requests[service->count] = request;
    service->descriptors[service->count + 1] = (fdn_net_pollfd){
        .fd = request->socket, .events = fdn_net_request_events(request)};
    fdn_net_count_add(&fdn_net_requests_count);
    if (service->count++ == 0) {
        fdn_net_count_add(&fdn_net_services_count);
        fdn_task_set_wait_source(fdn_net_service_wait, fdn_net_service_interrupt, service);
    }
    return true;
}

/* A task is cancelled by its own thread, which has its requests. */
static void fdn_net_cancel(fdn_reactor_operation *operation) {
    fdn_net_service *service = fdn_net_current_service;
    if (service == NULL) return;
    for (size_t index = 0; index < service->count; ++index) {
        fdn_net_request *request = service->requests[index];
        if (request->operation != operation) continue;
        --service->count;
        for (size_t place = index; place < service->count; ++place) {
            service->requests[place] = service->requests[place + 1];
            service->descriptors[place + 1] = service->descriptors[place + 2];
        }
        if (service->count == 0) {
            fdn_net_count_remove(&fdn_net_services_count);
            fdn_task_set_wait_source(NULL, NULL, NULL);
        }
        fdn_net_request_finish(request, FDN_NET_CANCELLED);
        return;
    }
}

void foundation_runtime_net_accept_start(uint64_t listener_handle,
                                         uint64_t *connection,
                                         fdn_reactor_operation *operation) {
    fdn_net_listener *listener =
        (fdn_net_listener *)(uintptr_t)listener_handle;
    fdn_net_request request;
    if (connection == NULL || operation == NULL) {
        fdn_panic_cstr("invalid network accept operation");
    }
    *connection = 0;
    if (listener == NULL) {
        fdn_reactor_complete(operation, FDN_NET_CLOSED);
        return;
    }
    fdn_net_listener_enter(listener);
    if (listener->socket == FDN_NET_INVALID_SOCKET) {
        fdn_net_listener_leave(listener);
        fdn_reactor_complete(operation, FDN_NET_CLOSED);
        return;
    }
    (void)memset(&request, 0, sizeof(request));
    request.operation = operation;
    request.kind = FDN_NET_REQUEST_ACCEPT;
    request.socket = listener->socket;
    request.deadline = UINT64_MAX;
    request.value.accept.listener = listener;
    request.value.accept.result = connection;
    fdn_net_listener_leave(listener);
    /* A connection that waits already is taken here, without a wait. */
    const int32_t status = fdn_net_accept_ready(&request);
    if (status != FDN_NET_PENDING) {
        fdn_reactor_complete(operation, status);
        return;
    }
    fdn_net_listener_enter(listener);
    if (listener->socket != request.socket) {
        fdn_net_listener_leave(listener);
        fdn_reactor_complete(operation, FDN_NET_CLOSED);
        return;
    }
    if (!fdn_net_submit(&request)) {
        fdn_net_listener_leave(listener);
        fdn_reactor_complete(operation, FDN_NET_IO);
        return;
    }
    fdn_net_listener_leave(listener);
}

void foundation_runtime_net_accept_cancel(fdn_reactor_operation *operation) {
    fdn_net_cancel(operation);
}

static void fdn_net_connect_start(uint64_t address_handle, uint64_t deadline,
                                  uint64_t *connection,
                                  fdn_reactor_operation *operation) {
    fdn_net_addresses *addresses = (fdn_net_addresses *)(uintptr_t)address_handle;
    fdn_net_request request;
    int32_t status;
    if (connection == NULL || operation == NULL) {
        fdn_panic_cstr("invalid network connect operation");
    }
    *connection = 0;
    if (addresses == NULL || addresses->count == 0) {
        fdn_reactor_complete(operation, FDN_NET_INVALID_ADDRESS);
        return;
    }
    if (deadline != UINT64_MAX &&
        foundation_runtime_time_monotonic_nanoseconds() >= deadline) {
        fdn_reactor_complete(operation, FDN_NET_TIMEOUT);
        return;
    }
    (void)memset(&request, 0, sizeof(request));
    request.operation = operation;
    request.kind = FDN_NET_REQUEST_CONNECT;
    request.socket = FDN_NET_INVALID_SOCKET;
    request.deadline = deadline;
    request.value.connect.addresses = addresses;
    request.value.connect.result = connection;
    status = fdn_net_connect_next(&request);
    if (status != FDN_NET_PENDING) {
        fdn_reactor_complete(operation, status);
        return;
    }
    if (!fdn_net_submit(&request)) {
        fdn_net_close_socket(request.socket);
        fdn_reactor_complete(operation, FDN_NET_IO);
    }
}

void foundation_runtime_net_connect_start(uint64_t address_handle,
                                          uint64_t *connection,
                                          fdn_reactor_operation *operation) {
    fdn_net_connect_start(address_handle, UINT64_MAX, connection, operation);
}

void foundation_runtime_net_connect_until_start(
    uint64_t address_handle, uint64_t deadline, uint64_t *connection,
    fdn_reactor_operation *operation) {
    fdn_net_connect_start(address_handle, deadline, connection, operation);
}

void foundation_runtime_net_connect_cancel(fdn_reactor_operation *operation) {
    fdn_net_cancel(operation);
}

static void fdn_net_read_start_lines(uint64_t reader, uint64_t limit, uint64_t most,
                                     fdn_string *text, uint64_t *bytes, uint64_t deadline,
                                     fdn_reactor_operation *operation, fdn_net_read_mode mode) {
    fdn_net_connection *connection = (fdn_net_connection *)(uintptr_t)reader;
    fdn_net_request request;
    fdn_net_socket socket;
    int32_t status;
    const bool binary = mode == FDN_NET_READ_EXACT_BYTES ||
                        mode == FDN_NET_READ_SOME_BYTES;
    if (operation == NULL || (binary ? bytes == NULL : text == NULL)) {
        fdn_panic_cstr("invalid network read operation");
    }
    if (binary) {
        *bytes = 0;
    } else {
        fdn_string_drop(text);
        *text = fdn_string_static("", 0);
    }
    if ((mode == FDN_NET_READ_EXACT_TEXT ||
         mode == FDN_NET_READ_EXACT_BYTES) &&
        limit > (uint64_t)SIZE_MAX) {
        fdn_reactor_complete(operation, FDN_NET_LINE_TOO_LONG);
        return;
    }
    if (mode == FDN_NET_READ_SOME_BYTES &&
        (limit == 0 || limit > (uint64_t)SIZE_MAX)) {
        fdn_reactor_complete(operation, FDN_NET_INVALID_LIMIT);
        return;
    }
    const bool late = deadline != UINT64_MAX &&
        foundation_runtime_time_monotonic_nanoseconds() >= deadline;
    /* Lines that arrived already are not late. */
    if (late && mode != FDN_NET_READ_LINES) {
        fdn_reactor_complete(operation, FDN_NET_TIMEOUT);
        return;
    }
    if (connection == NULL) {
        fdn_reactor_complete(operation, FDN_NET_CLOSED);
        return;
    }
    fdn_net_connection_enter(connection);
    const bool open = connection->read_open;
    socket = connection->socket;
    fdn_net_connection_leave(connection);
    if (!open || socket == FDN_NET_INVALID_SOCKET) {
        fdn_reactor_complete(operation, FDN_NET_CLOSED);
        return;
    }
    (void)memset(&request, 0, sizeof(request));
    request.operation = operation;
    request.kind = FDN_NET_REQUEST_READ_LINE;
    request.socket = socket;
    request.deadline = deadline;
    request.value.read.connection = connection;
    request.value.read.limit = limit > (uint64_t)SIZE_MAX ? SIZE_MAX : (size_t)limit;
    request.value.read.text_result = text;
    request.value.read.bytes_result = bytes;
    request.value.read.mode = mode;
    request.value.read.most = most > (uint64_t)SIZE_MAX ? SIZE_MAX : (size_t)most;
    status = fdn_net_read_buffered(&request);
    if (status == FDN_NET_PENDING && late) status = FDN_NET_TIMEOUT;
    /* What the other side sent already is read here, without a wait. */
    if (status == FDN_NET_PENDING) status = fdn_net_read_ready(&request);
    if (status != FDN_NET_PENDING) {
        fdn_reactor_complete(operation, fdn_net_read_lines_failed(&request, status));
        return;
    }
    if (!fdn_net_submit(&request)) {
        fdn_reactor_complete(operation, FDN_NET_IO);
    }
}

static void fdn_net_read_start(uint64_t reader, uint64_t limit, fdn_string *text,
                               uint64_t *bytes, uint64_t deadline,
                               fdn_reactor_operation *operation, fdn_net_read_mode mode) {
    fdn_net_read_start_lines(reader, limit, 0, text, bytes, deadline, operation, mode);
}

void foundation_runtime_net_read_lines_until_start(uint64_t reader, uint64_t limit, uint64_t most,
                                                   uint64_t deadline, fdn_string *lines,
                                                   fdn_reactor_operation *operation) {
    fdn_net_read_start_lines(reader, limit, most, lines, NULL, deadline, operation,
                             FDN_NET_READ_LINES);
}

void foundation_runtime_net_read_line_start(uint64_t reader, uint64_t limit,
                                            fdn_string *line,
                                            fdn_reactor_operation *operation) {
    fdn_net_read_start(reader, limit, line, NULL, UINT64_MAX, operation,
                       FDN_NET_READ_LINE);
}

void foundation_runtime_net_read_line_until_start(
    uint64_t reader, uint64_t limit, uint64_t deadline, fdn_string *line,
    fdn_reactor_operation *operation) {
    fdn_net_read_start(reader, limit, line, NULL, deadline, operation,
                       FDN_NET_READ_LINE);
}

void foundation_runtime_net_read_line_cancel(fdn_reactor_operation *operation) {
    fdn_net_cancel(operation);
}

void foundation_runtime_net_read_exact_start(uint64_t reader, uint64_t length,
                                             fdn_string *text,
                                             fdn_reactor_operation *operation) {
    fdn_net_read_start(reader, length, text, NULL, UINT64_MAX, operation,
                       FDN_NET_READ_EXACT_TEXT);
}

void foundation_runtime_net_read_exact_until_start(
    uint64_t reader, uint64_t length, uint64_t deadline, fdn_string *text,
    fdn_reactor_operation *operation) {
    fdn_net_read_start(reader, length, text, NULL, deadline, operation,
                       FDN_NET_READ_EXACT_TEXT);
}

void foundation_runtime_net_read_exact_cancel(fdn_reactor_operation *operation) {
    fdn_net_cancel(operation);
}

void foundation_runtime_net_read_exact_bytes_start(
    uint64_t reader, uint64_t length, uint64_t *bytes,
    fdn_reactor_operation *operation) {
    fdn_net_read_start(reader, length, NULL, bytes, UINT64_MAX, operation,
                       FDN_NET_READ_EXACT_BYTES);
}

void foundation_runtime_net_read_exact_bytes_until_start(
    uint64_t reader, uint64_t length, uint64_t deadline, uint64_t *bytes,
    fdn_reactor_operation *operation) {
    fdn_net_read_start(reader, length, NULL, bytes, deadline, operation,
                       FDN_NET_READ_EXACT_BYTES);
}

void foundation_runtime_net_read_some_bytes_start(
    uint64_t reader, uint64_t limit, uint64_t *bytes,
    fdn_reactor_operation *operation) {
    fdn_net_read_start(reader, limit, NULL, bytes, UINT64_MAX, operation,
                       FDN_NET_READ_SOME_BYTES);
}

void foundation_runtime_net_read_some_bytes_until_start(
    uint64_t reader, uint64_t limit, uint64_t deadline, uint64_t *bytes,
    fdn_reactor_operation *operation) {
    fdn_net_read_start(reader, limit, NULL, bytes, deadline, operation,
                       FDN_NET_READ_SOME_BYTES);
}

void foundation_runtime_net_read_some_bytes_cancel(
    fdn_reactor_operation *operation) {
    fdn_net_cancel(operation);
}

static void fdn_net_write_start(uint64_t writer, const char *data,
                                size_t length, uint64_t deadline,
                                fdn_reactor_operation *operation) {
    fdn_net_connection *connection = (fdn_net_connection *)(uintptr_t)writer;
    fdn_net_request request;
    fdn_net_socket socket;
    int32_t status;
    if (operation == NULL) {
        fdn_panic_cstr("invalid network write operation");
    }
    if (connection == NULL || (length != 0 && data == NULL)) {
        fdn_reactor_complete(operation, FDN_NET_CLOSED);
        return;
    }
    if (deadline != UINT64_MAX &&
        foundation_runtime_time_monotonic_nanoseconds() >= deadline) {
        fdn_reactor_complete(operation, FDN_NET_TIMEOUT);
        return;
    }
    fdn_net_connection_enter(connection);
    const bool open = connection->write_open;
    socket = connection->socket;
    fdn_net_connection_leave(connection);
    if (!open || socket == FDN_NET_INVALID_SOCKET) {
        fdn_reactor_complete(operation, FDN_NET_CLOSED);
        return;
    }
    if (length == 0) {
        fdn_reactor_complete(operation, FDN_NET_OK);
        return;
    }
    (void)memset(&request, 0, sizeof(request));
    request.operation = operation;
    request.kind = FDN_NET_REQUEST_WRITE_ALL;
    request.socket = socket;
    request.deadline = deadline;
    request.value.write.connection = connection;
    request.value.write.data = data;
    request.value.write.length = length;
    status = fdn_net_write_ready(&request);
    if (status != FDN_NET_PENDING) {
        if (status != FDN_NET_OK) {
            fdn_net_close_half(connection, false);
        }
        fdn_reactor_complete(operation, status);
        return;
    }
    if (!fdn_net_submit(&request)) {
        fdn_net_close_half(connection, false);
        fdn_reactor_complete(operation, FDN_NET_IO);
    }
}

/* Writes what the socket takes now. A failure is found again by the write of the rest. */
uint64_t foundation_runtime_net_write_ready(uint64_t writer, const uint8_t *data,
                                            uint64_t length) {
    fdn_net_connection *connection = (fdn_net_connection *)(uintptr_t)writer;
    if (connection == NULL || data == NULL || length == 0 || length > (uint64_t)SIZE_MAX) {
        return 0;
    }
    fdn_net_connection_enter(connection);
    const bool open = connection->write_open;
    const fdn_net_socket socket = connection->socket;
    fdn_net_connection_leave(connection);
    if (!open || socket == FDN_NET_INVALID_SOCKET) {
        return 0;
    }
    fdn_net_request request;
    request.socket = socket;
    request.value.write.data = (const char *)data;
    request.value.write.length = (size_t)length;
    request.value.write.offset = 0;
    (void)fdn_net_write_ready(&request);
    return (uint64_t)request.value.write.offset;
}

void foundation_runtime_net_write_all_start(uint64_t writer,
                                            const fdn_string *text,
                                            fdn_reactor_operation *operation) {
    if (text == NULL) {
        fdn_panic_cstr("invalid network text write operation");
    }
    fdn_net_write_start(writer, text->data, text->length, UINT64_MAX, operation);
}

void foundation_runtime_net_write_all_until_start(
    uint64_t writer, const fdn_string *text, uint64_t deadline,
    fdn_reactor_operation *operation) {
    if (text == NULL) {
        fdn_panic_cstr("invalid network text write operation");
    }
    fdn_net_write_start(writer, text->data, text->length, deadline, operation);
}

void foundation_runtime_net_write_all_cancel(fdn_reactor_operation *operation) {
    fdn_net_cancel(operation);
}

static void fdn_net_write_bytes_start(uint64_t writer, uint64_t bytes,
                                      uint64_t deadline,
                                      fdn_reactor_operation *operation) {
    const uint8_t *data = NULL;
    size_t length = 0;
    if (operation == NULL) {
        fdn_panic_cstr("invalid network byte write operation");
    }
    if (fdn_bytes_view(bytes, &data, &length) != 0) {
        fdn_reactor_complete(operation, FDN_NET_CLOSED);
        return;
    }
    fdn_net_write_start(writer, (const char *)data, length, deadline, operation);
}

void foundation_runtime_net_write_all_bytes_start(
    uint64_t writer, uint64_t bytes, fdn_reactor_operation *operation) {
    fdn_net_write_bytes_start(writer, bytes, UINT64_MAX, operation);
}

void foundation_runtime_net_write_all_bytes_until_start(
    uint64_t writer, uint64_t bytes, uint64_t deadline,
    fdn_reactor_operation *operation) {
    fdn_net_write_bytes_start(writer, bytes, deadline, operation);
}

static int32_t fdn_net_datagram_address(const fdn_string *address,
                                        uint64_t port,
                                        struct sockaddr_storage *storage,
                                        int *length) {
    struct addrinfo hints;
    struct addrinfo *result = NULL;
    char *native_address;
    char service[6];
    if (storage == NULL || length == NULL ||
        !fdn_net_bind_address_valid(address) || port > UINT64_C(65535)) {
        return FDN_NET_INVALID_ADDRESS;
    }
    (void)memset(storage, 0, sizeof(*storage));
    if (address->length == 0) {
        struct sockaddr_in *value = (struct sockaddr_in *)storage;
        value->sin_family = AF_INET;
        value->sin_addr.s_addr = htonl(INADDR_ANY);
        value->sin_port = htons((uint16_t)port);
        *length = (int)sizeof(*value);
        return FDN_NET_OK;
    }
    if (address->length == SIZE_MAX) {
        return FDN_NET_INVALID_ADDRESS;
    }
    native_address = fdn_alloc(address->length + 1);
    (void)memcpy(native_address, address->data, address->length);
    native_address[address->length] = '\0';
    if (snprintf(service, sizeof(service), "%u", (unsigned int)port) <= 0) {
        fdn_dealloc(native_address);
        return FDN_NET_INVALID_ADDRESS;
    }
    (void)memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;
    hints.ai_flags = AI_NUMERICHOST;
    if (getaddrinfo(native_address, service, &hints, &result) != 0 ||
        result == NULL || result->ai_addr == NULL ||
        result->ai_addrlen > sizeof(*storage) || result->ai_addrlen > INT_MAX) {
        if (result != NULL) {
            freeaddrinfo(result);
        }
        fdn_dealloc(native_address);
        return FDN_NET_INVALID_ADDRESS;
    }
    (void)memcpy(storage, result->ai_addr, result->ai_addrlen);
    *length = (int)result->ai_addrlen;
    freeaddrinfo(result);
    fdn_dealloc(native_address);
    return FDN_NET_OK;
}

static uint64_t fdn_net_sockaddr_port(const struct sockaddr_storage *address) {
    if (address->ss_family == AF_INET) {
        const struct sockaddr_in *value = (const struct sockaddr_in *)address;
        return (uint64_t)ntohs(value->sin_port);
    }
    if (address->ss_family == AF_INET6) {
        const struct sockaddr_in6 *value = (const struct sockaddr_in6 *)address;
        return (uint64_t)ntohs(value->sin6_port);
    }
    return 0;
}

int32_t foundation_runtime_net_datagram_open(const fdn_string *address,
                                             uint64_t port, bool reuse,
                                             uint64_t *handle,
                                             uint64_t *bound_port) {
    struct sockaddr_storage storage;
    int length = 0;
    fdn_net_socket native_socket = FDN_NET_INVALID_SOCKET;
    fdn_net_datagram *datagram;
    if (handle == NULL || bound_port == NULL) {
        fdn_panic_cstr("network datagram output is null");
    }
    *handle = 0;
    *bound_port = 0;
    fdn_net_global_enter();
    const bool platform_ready = fdn_net_platform_start();
    fdn_net_global_leave();
    if (!platform_ready) {
        return FDN_NET_IO;
    }
    const int32_t address_status =
        fdn_net_datagram_address(address, port, &storage, &length);
    if (address_status != FDN_NET_OK) {
        return address_status;
    }
    native_socket = socket(storage.ss_family, SOCK_DGRAM, IPPROTO_UDP);
    if (native_socket == FDN_NET_INVALID_SOCKET) {
        return FDN_NET_IO;
    }
    if (reuse) {
        const int enabled = 1;
#if defined(_WIN32)
        if (setsockopt(native_socket, SOL_SOCKET, SO_REUSEADDR,
                       (const char *)&enabled, (int)sizeof(enabled)) != 0) {
#else
        if (setsockopt(native_socket, SOL_SOCKET, SO_REUSEADDR, &enabled,
                       (socklen_t)sizeof(enabled)) != 0) {
#endif
            fdn_net_close_socket(native_socket);
            return FDN_NET_IO;
        }
    }
    if (bind(native_socket, (const struct sockaddr *)&storage, length) != 0) {
        const int error = fdn_net_last_error();
        fdn_net_close_socket(native_socket);
        return fdn_net_address_in_use(error) ? FDN_NET_ADDRESS_IN_USE :
                                               FDN_NET_IO;
    }
    {
#if defined(_WIN32)
        int actual_length = (int)sizeof(storage);
#else
        socklen_t actual_length = (socklen_t)sizeof(storage);
#endif
        if (getsockname(native_socket, (struct sockaddr *)&storage,
                        &actual_length) != 0) {
            fdn_net_close_socket(native_socket);
            return FDN_NET_IO;
        }
    }
    datagram = fdn_alloc(sizeof(*datagram));
    (void)memset(datagram, 0, sizeof(*datagram));
    datagram->socket = native_socket;
#if defined(_WIN32)
    InitializeCriticalSection(&datagram->lock);
#else
    if (pthread_mutex_init(&datagram->lock, NULL) != 0) {
        fdn_dealloc(datagram);
        fdn_net_close_socket(native_socket);
        fdn_panic_cstr("network datagram initialization failed");
    }
#endif
    fdn_net_count_add(&fdn_net_datagrams_count);
    *handle = (uint64_t)(uintptr_t)datagram;
    *bound_port = fdn_net_sockaddr_port(&storage);
    return FDN_NET_OK;
}

int32_t foundation_runtime_net_datagram_join_ipv4(uint64_t handle,
                                                  const fdn_string *group) {
    const fdn_net_datagram *datagram =
        (const fdn_net_datagram *)(uintptr_t)handle;
    struct ip_mreq request;
    char *native_group;
    if (datagram == NULL || datagram->socket == FDN_NET_INVALID_SOCKET) {
        return FDN_NET_CLOSED;
    }
    if (!fdn_net_host_valid(group) || group->length == SIZE_MAX) {
        return FDN_NET_INVALID_ADDRESS;
    }
    native_group = fdn_alloc(group->length + 1);
    (void)memcpy(native_group, group->data, group->length);
    native_group[group->length] = '\0';
    (void)memset(&request, 0, sizeof(request));
    if (inet_pton(AF_INET, native_group, &request.imr_multiaddr) != 1 ||
        !IN_MULTICAST(ntohl(request.imr_multiaddr.s_addr))) {
        fdn_dealloc(native_group);
        return FDN_NET_INVALID_ADDRESS;
    }
    fdn_dealloc(native_group);
    request.imr_interface.s_addr = htonl(INADDR_ANY);
#if defined(_WIN32)
    if (setsockopt(datagram->socket, IPPROTO_IP, IP_ADD_MEMBERSHIP,
                   (const char *)&request, (int)sizeof(request)) != 0) {
#else
    if (setsockopt(datagram->socket, IPPROTO_IP, IP_ADD_MEMBERSHIP, &request,
                   (socklen_t)sizeof(request)) != 0) {
#endif
        return FDN_NET_IO;
    }
    return FDN_NET_OK;
}

/* Whether a part of an IPv4 address starts with a needless zero, which some systems read as octal. */
static bool fdn_net_padded_part(const fdn_string *host) {
    for (size_t i = 0; i + 1 < host->length; ++i) {
        const char next = host->data[i + 1];
        if (host->data[i] == '0' && next >= '0' && next <= '9' &&
            (i == 0 || host->data[i - 1] == '.')) {
            return true;
        }
    }
    return false;
}

/* Fills in the address of a host that is a number of the family. A name, an address with a zone,
   one of another family and one that systems read in different ways are left to the resolver. */
static bool fdn_net_numeric_address(const fdn_string *host, uint64_t port, int family,
                                    struct sockaddr_storage *storage, int *length) {
    char text[INET6_ADDRSTRLEN];
    /* inet_pton of macOS takes a zone and drops it. */
    if (host->length >= sizeof(text) || memchr(host->data, '%', host->length) != NULL ||
        fdn_net_padded_part(host)) {
        return false;
    }
    (void)memcpy(text, host->data, host->length);
    text[host->length] = '\0';
    (void)memset(storage, 0, sizeof(*storage));
    if (family == AF_INET) {
        struct sockaddr_in *value = (struct sockaddr_in *)storage;
        value->sin_family = AF_INET;
        value->sin_port = htons((uint16_t)port);
        *length = (int)sizeof(*value);
        return inet_pton(AF_INET, text, &value->sin_addr) == 1;
    }
    if (family == AF_INET6) {
        struct sockaddr_in6 *value = (struct sockaddr_in6 *)storage;
        value->sin6_family = AF_INET6;
        value->sin6_port = htons((uint16_t)port);
        *length = (int)sizeof(*value);
        if (inet_pton(AF_INET6, text, &value->sin6_addr) != 1) {
            return false;
        }
        /* macOS takes the second group of an address of one link for its zone. */
        const uint8_t *bytes = value->sin6_addr.s6_addr;
        return bytes[0] != 0xfe || (bytes[1] & 0xc0) != 0x80 || (bytes[2] | bytes[3]) == 0;
    }
    return false;
}

static int32_t fdn_net_datagram_resolve(const fdn_string *host, uint64_t port, int family,
                                        struct addrinfo **result) {
    struct addrinfo hints;
    char service[6];
    char *native_host = fdn_alloc(host->length + 1);
    (void)memcpy(native_host, host->data, host->length);
    native_host[host->length] = '\0';
    if (snprintf(service, sizeof(service), "%u", (unsigned int)port) <= 0) {
        fdn_dealloc(native_host);
        return FDN_NET_INVALID_ADDRESS;
    }
    (void)memset(&hints, 0, sizeof(hints));
    hints.ai_family = family;
    hints.ai_socktype = SOCK_DGRAM;
    hints.ai_protocol = IPPROTO_UDP;
    const int error = getaddrinfo(native_host, service, &hints, result);
    fdn_dealloc(native_host);
    return error == 0 ? FDN_NET_OK : FDN_NET_RESOLVE_FAILED;
}

static int fdn_net_send_to(fdn_net_socket socket, const uint8_t *data, size_t length,
                           const struct sockaddr *address, int address_length) {
    int sent;
    do {
#if defined(_WIN32)
        sent = sendto(socket, (const char *)data, (int)length, 0, address, address_length);
#else
        const ssize_t count = sendto(socket, data, length, fdn_net_send_flags(), address,
                                     (socklen_t)address_length);
        sent = count > INT_MAX ? INT_MAX : (int)count;
#endif
    } while (sent < 0 && fdn_net_interrupted(fdn_net_last_error()));
    return sent;
}

int32_t foundation_runtime_net_datagram_send(uint64_t handle,
                                             const fdn_string *host,
                                             uint64_t port,
                                             uint64_t bytes_handle) {
    const fdn_net_datagram *datagram =
        (const fdn_net_datagram *)(uintptr_t)handle;
    struct sockaddr_storage local_address;
    const uint8_t *data = NULL;
    size_t length = 0;
    int local_length;
    struct sockaddr_storage numeric_address;
    int numeric_length = 0;
    struct addrinfo numeric;
    struct addrinfo *result = NULL;
    struct addrinfo *item;
    int status = FDN_NET_IO;
    if (datagram == NULL || datagram->socket == FDN_NET_INVALID_SOCKET) {
        return FDN_NET_CLOSED;
    }
    if (!fdn_net_host_valid(host) || port == 0 || port > UINT64_C(65535)) {
        return FDN_NET_INVALID_ADDRESS;
    }
    if (fdn_bytes_view(bytes_handle, &data, &length) != 0 || length > 65507) {
        return FDN_NET_INVALID_LIMIT;
    }
#if defined(_WIN32)
    local_length = (int)sizeof(local_address);
#else
    {
        socklen_t value = (socklen_t)sizeof(local_address);
        if (getsockname(datagram->socket, (struct sockaddr *)&local_address,
                        &value) != 0) {
            return FDN_NET_IO;
        }
        local_length = (int)value;
    }
#endif
#if defined(_WIN32)
    if (getsockname(datagram->socket, (struct sockaddr *)&local_address,
                    &local_length) != 0) {
        return FDN_NET_IO;
    }
#endif
    (void)local_length;
    if (fdn_net_numeric_address(host, port, local_address.ss_family, &numeric_address,
                                &numeric_length)) {
        (void)memset(&numeric, 0, sizeof(numeric));
        numeric.ai_addr = (struct sockaddr *)&numeric_address;
        numeric.ai_addrlen = (socklen_t)numeric_length;
        item = &numeric;
    } else {
        const int32_t resolved =
            fdn_net_datagram_resolve(host, port, local_address.ss_family, &result);
        if (resolved != FDN_NET_OK) {
            return resolved;
        }
        item = result;
    }
    for (; item != NULL; item = item->ai_next) {
        const int sent = fdn_net_send_to(datagram->socket, data, length, item->ai_addr,
                                         (int)item->ai_addrlen);
        if (sent >= 0 && (size_t)sent == length) {
            status = FDN_NET_OK;
            break;
        }
    }
    if (result != NULL) {
        freeaddrinfo(result);
    }
    return status;
}

static int32_t fdn_net_datagram_peer(const struct sockaddr_storage *peer,
                                     int peer_length, fdn_string *address,
                                     uint64_t *port) {
    char host[INET6_ADDRSTRLEN];
    if (getnameinfo((const struct sockaddr *)peer,
#if defined(_WIN32)
                    peer_length,
#else
                    (socklen_t)peer_length,
#endif
                    host, (socklen_t)sizeof(host), NULL, 0,
                    NI_NUMERICHOST) != 0) {
        return FDN_NET_IO;
    }
    fdn_string_drop(address);
    address->length = strlen(host);
    address->data = fdn_alloc(address->length);
    (void)memcpy((char *)address->data, host, address->length);
    address->owned = 1;
    *port = fdn_net_sockaddr_port(peer);
    return FDN_NET_OK;
}

static int fdn_net_receive_from(fdn_net_socket socket, uint8_t *data, size_t limit,
                                struct sockaddr_storage *peer, int *peer_length) {
    int count;
    do {
        *peer_length = (int)sizeof(*peer);
#if defined(_WIN32)
        count = recvfrom(socket, (char *)data, (int)limit, 0, (struct sockaddr *)peer,
                         peer_length);
#else
        socklen_t native_length = (socklen_t)*peer_length;
        const ssize_t received =
            recvfrom(socket, data, limit, 0, (struct sockaddr *)peer, &native_length);
        *peer_length = (int)native_length;
        count = received > INT_MAX ? INT_MAX : (int)received;
#endif
    } while (count < 0 && fdn_net_interrupted(fdn_net_last_error()));
    return count;
}

int32_t foundation_runtime_net_datagram_receive(
    uint64_t handle, uint64_t limit, uint64_t deadline,
    uint64_t *bytes_handle, fdn_string *address, uint64_t *port) {
    const fdn_net_datagram *datagram =
        (const fdn_net_datagram *)(uintptr_t)handle;
    fdn_net_pollfd descriptor;
    uint8_t *data;
    struct sockaddr_storage peer;
    int peer_length;
    int count;
    if (bytes_handle == NULL || address == NULL || port == NULL) {
        fdn_panic_cstr("network datagram receive output is null");
    }
    *bytes_handle = 0;
    fdn_string_drop(address);
    *address = fdn_string_static("", 0);
    *port = 0;
    if (datagram == NULL || datagram->socket == FDN_NET_INVALID_SOCKET) {
        return FDN_NET_CLOSED;
    }
    if (limit == 0 || limit > UINT64_C(16777216) || limit > (uint64_t)INT_MAX) {
        return FDN_NET_INVALID_LIMIT;
    }
    descriptor.fd = datagram->socket;
    descriptor.events = FDN_NET_POLL_READ;
    descriptor.revents = 0;
    for (;;) {
        const int ready = fdn_net_poll(&descriptor, 1, deadline);
        if (ready == 0) {
            /* Some systems wait for whole milliseconds and come back early. */
            if (deadline > foundation_runtime_time_monotonic_nanoseconds()) {
                continue;
            }
            return FDN_NET_TIMEOUT;
        }
        if (ready < 0) {
            if (fdn_net_interrupted(fdn_net_last_error())) {
                continue;
            }
            return FDN_NET_IO;
        }
        break;
    }
    data = fdn_alloc((size_t)limit);
    count = fdn_net_receive_from(datagram->socket, data, (size_t)limit, &peer, &peer_length);
    if (count < 0) {
        fdn_dealloc(data);
        return FDN_NET_IO;
    }
    const int32_t peer_status =
        fdn_net_datagram_peer(&peer, peer_length, address, port);
    if (peer_status != FDN_NET_OK) {
        fdn_dealloc(data);
        return peer_status;
    }
    if (fdn_bytes_adopt(data, (size_t)count, (size_t)limit, bytes_handle) != 0) {
        fdn_string_drop(address);
        *address = fdn_string_static("", 0);
        *port = 0;
        fdn_dealloc(data);
        return FDN_NET_IO;
    }
    return FDN_NET_OK;
}

static void fdn_net_datagram_destroy(fdn_net_datagram *datagram) {
    fdn_net_close_socket(datagram->socket);
    fdn_dealloc(datagram->data);
#if defined(_WIN32)
    DeleteCriticalSection(&datagram->lock);
#else
    if (pthread_mutex_destroy(&datagram->lock) != 0) {
        fdn_panic_cstr("network datagram destroy failed");
    }
#endif
    fdn_dealloc(datagram);
    fdn_net_count_remove(&fdn_net_datagrams_count);
}

void foundation_runtime_net_datagram_close(uint64_t *handle) {
    fdn_net_datagram *datagram;
    if (handle == NULL || *handle == 0) {
        return;
    }
    datagram = (fdn_net_datagram *)(uintptr_t)*handle;
    *handle = 0;
    fdn_net_datagram_destroy(datagram);
}

int32_t foundation_runtime_net_datagram_split_controlled(uint64_t *handle, uint64_t *sender,
                                                         uint64_t *receiver,
                                                         uint64_t *controller, bool *six) {
    struct sockaddr_storage local;
#if defined(_WIN32)
    int length = (int)sizeof(local);
#else
    socklen_t length = (socklen_t)sizeof(local);
#endif
    if (handle == NULL || sender == NULL || receiver == NULL || controller == NULL ||
        six == NULL) {
        fdn_panic_cstr("network datagram split output is null");
    }
    *sender = 0;
    *receiver = 0;
    *controller = 0;
    *six = false;
    fdn_net_datagram *datagram = (fdn_net_datagram *)(uintptr_t)*handle;
    if (datagram == NULL) {
        return FDN_NET_CLOSED;
    }
    if (getsockname(datagram->socket, (struct sockaddr *)&local, &length) != 0 ||
        !fdn_net_nonblocking(datagram->socket)) {
        return FDN_NET_IO;
    }
    datagram->six = local.ss_family == AF_INET6;
    datagram->references = 3;
    datagram->sender_open = true;
    datagram->receiver_open = true;
    *sender = *handle;
    *receiver = *handle;
    *controller = *handle;
    *six = datagram->six;
    *handle = 0;
    return FDN_NET_OK;
}

/* Gives up a half, or the controller when half is null. The socket closes with the last half. */
static void fdn_net_datagram_release(fdn_net_datagram *datagram, bool *half) {
    fdn_net_socket socket = FDN_NET_INVALID_SOCKET;
    fdn_net_datagram_enter(datagram);
    if (half != NULL) {
        *half = false;
        if (!datagram->sender_open && !datagram->receiver_open) {
            socket = datagram->socket;
            datagram->socket = FDN_NET_INVALID_SOCKET;
        }
    }
    const bool destroy = --datagram->references == 0;
    fdn_net_datagram_leave(datagram);
    fdn_net_close_socket(socket);
    if (destroy) {
        fdn_net_datagram_destroy(datagram);
    }
}

void foundation_runtime_net_datagram_sender_close(uint64_t handle) {
    fdn_net_datagram *datagram = (fdn_net_datagram *)(uintptr_t)handle;
    if (datagram != NULL) {
        fdn_net_datagram_release(datagram, &datagram->sender_open);
    }
}

void foundation_runtime_net_datagram_receiver_close(uint64_t handle) {
    fdn_net_datagram *datagram = (fdn_net_datagram *)(uintptr_t)handle;
    if (datagram != NULL) {
        fdn_net_datagram_release(datagram, &datagram->receiver_open);
    }
}

void foundation_runtime_net_datagram_controller_close(uint64_t handle) {
    fdn_net_datagram *datagram = (fdn_net_datagram *)(uintptr_t)handle;
    if (datagram != NULL) {
        fdn_net_datagram_release(datagram, NULL);
    }
}

/* The socket stays open until the halves are gone, because their threads may be using it. */
void foundation_runtime_net_datagram_controller_abort(uint64_t handle) {
    fdn_net_datagram *datagram = (fdn_net_datagram *)(uintptr_t)handle;
    if (datagram == NULL) {
        return;
    }
    fdn_net_datagram_enter(datagram);
    datagram->aborted = true;
    /* A request leaves the datagram under the lock before its thread frees it. */
    if (datagram->waiting != NULL) {
        fdn_net_service_signal(datagram->waiting->service);
    }
    fdn_net_datagram_leave(datagram);
    fdn_net_datagram_release(datagram, NULL);
}

typedef struct fdn_net_peer {
    uint64_t high;
    uint64_t low;
    uint64_t port;
    uint32_t zone;
    bool six;
} fdn_net_peer;

static uint64_t fdn_net_big_read(const uint8_t *bytes) {
    uint64_t value = 0;
    for (size_t index = 0; index < 8; ++index) value = value << 8 | bytes[index];
    return value;
}

static void fdn_net_big_write(uint8_t *bytes, uint64_t value) {
    for (size_t index = 8; index-- > 0; value >>= 8) bytes[index] = (uint8_t)value;
}

static bool fdn_net_peer_from(const struct sockaddr_storage *storage, fdn_net_peer *peer) {
    (void)memset(peer, 0, sizeof(*peer));
    if (storage->ss_family == AF_INET) {
        peer->low = ntohl(((const struct sockaddr_in *)storage)->sin_addr.s_addr);
    } else if (storage->ss_family == AF_INET6) {
        const struct sockaddr_in6 *value = (const struct sockaddr_in6 *)storage;
        const uint8_t *address = (const uint8_t *)&value->sin6_addr;
        peer->high = fdn_net_big_read(address);
        peer->low = fdn_net_big_read(address + 8);
        peer->zone = (uint32_t)value->sin6_scope_id;
        peer->six = true;
    } else {
        return false;
    }
    peer->port = fdn_net_sockaddr_port(storage);
    return true;
}

/* Returns the length of the address, or zero for numbers that are none. */
static int fdn_net_peer_to(const fdn_net_peer *peer, struct sockaddr_storage *storage) {
    (void)memset(storage, 0, sizeof(*storage));
    if (peer->port == 0 || peer->port > UINT64_C(65535)) return 0;
    if (!peer->six) {
        struct sockaddr_in *value = (struct sockaddr_in *)storage;
        if (peer->high != 0 || peer->low > UINT32_MAX) return 0;
        value->sin_family = AF_INET;
        value->sin_port = htons((uint16_t)peer->port);
        value->sin_addr.s_addr = htonl((uint32_t)peer->low);
        return (int)sizeof(*value);
    }
    struct sockaddr_in6 *value = (struct sockaddr_in6 *)storage;
    uint8_t *address = (uint8_t *)&value->sin6_addr;
    value->sin6_family = AF_INET6;
    value->sin6_port = htons((uint16_t)peer->port);
    fdn_net_big_write(address, peer->high);
    fdn_net_big_write(address + 8, peer->low);
    value->sin6_scope_id = peer->zone;
    return (int)sizeof(*value);
}

int32_t foundation_runtime_net_peer_numeric(const fdn_string *host, uint64_t port, bool six,
                                            uint64_t *high, uint64_t *low) {
    struct sockaddr_storage storage;
    fdn_net_peer peer;
    int length = 0;
    if (high == NULL || low == NULL) {
        fdn_panic_cstr("network peer output is null");
    }
    if (!fdn_net_host_valid(host) || port == 0 || port > UINT64_C(65535)) {
        return FDN_NET_INVALID_ADDRESS;
    }
    if (!fdn_net_numeric_address(host, port, six ? AF_INET6 : AF_INET, &storage, &length)) {
        return FDN_NET_RESOLVE_FAILED;
    }
    (void)fdn_net_peer_from(&storage, &peer);
    *high = peer.high;
    *low = peer.low;
    return FDN_NET_OK;
}

int32_t foundation_runtime_net_peer_resolve(const fdn_string *host, uint64_t port, bool six,
                                            uint64_t *high, uint64_t *low, uint32_t *zone) {
    struct sockaddr_storage storage;
    fdn_net_peer peer;
    struct addrinfo *result = NULL;
    if (high == NULL || low == NULL || zone == NULL) {
        fdn_panic_cstr("network peer output is null");
    }
    if (!fdn_net_host_valid(host) || port == 0 || port > UINT64_C(65535)) {
        return FDN_NET_INVALID_ADDRESS;
    }
    int32_t status = fdn_net_datagram_resolve(host, port, six ? AF_INET6 : AF_INET, &result);
    if (status != FDN_NET_OK) {
        return status;
    }
    status = FDN_NET_RESOLVE_FAILED;
    if (result != NULL && result->ai_addr != NULL && result->ai_addrlen <= sizeof(storage)) {
        (void)memset(&storage, 0, sizeof(storage));
        (void)memcpy(&storage, result->ai_addr, result->ai_addrlen);
        if (fdn_net_peer_from(&storage, &peer) && peer.six == six) {
            *high = peer.high;
            *low = peer.low;
            *zone = peer.zone;
            status = FDN_NET_OK;
        }
    }
    if (result != NULL) {
        freeaddrinfo(result);
    }
    return status;
}

int32_t foundation_runtime_net_peer_text(uint64_t high, uint64_t low, uint32_t zone, bool six,
                                         fdn_string *address) {
    /* The text leaves the port out, but an address has one. */
    const fdn_net_peer peer = {.high = high, .low = low, .port = 1, .zone = zone, .six = six};
    struct sockaddr_storage storage;
    uint64_t port = 0;
    if (address == NULL) {
        fdn_panic_cstr("network peer text output is null");
    }
    const int length = fdn_net_peer_to(&peer, &storage);
    if (length == 0) {
        return FDN_NET_INVALID_ADDRESS;
    }
    fdn_net_global_enter();
    const bool started = fdn_net_platform_start();
    fdn_net_global_leave();
    if (!started) {
        return FDN_NET_IO;
    }
    return fdn_net_datagram_peer(&storage, length, address, &port);
}

/* Windows tells a socket that nobody took a datagram it sent before. */
static bool fdn_net_datagram_unheard(int error) {
#if defined(_WIN32)
    return error == WSAECONNRESET || error == WSAENETRESET;
#else
    (void)error;
    return false;
#endif
}

static bool fdn_net_datagram_no_room(int error) {
#if defined(_WIN32)
    return fdn_net_would_block(error) || error == WSAENOBUFS;
#else
    return fdn_net_would_block(error) || error == ENOBUFS;
#endif
}

int32_t foundation_runtime_net_datagram_send_ready(uint64_t sender, uint64_t high, uint64_t low,
                                                   uint64_t port, uint32_t zone, bool six,
                                                   const uint8_t *data, uint64_t length) {
    const fdn_net_peer peer = {.high = high, .low = low, .port = port, .zone = zone, .six = six};
    fdn_net_datagram *datagram = (fdn_net_datagram *)(uintptr_t)sender;
    struct sockaddr_storage address;
    if (data == NULL && length != 0) {
        fdn_panic_cstr("invalid network datagram send");
    }
    if (datagram == NULL) {
        return FDN_NET_CLOSED;
    }
    if (length > UINT64_C(65507)) {
        return FDN_NET_INVALID_LIMIT;
    }
    const int address_length = fdn_net_peer_to(&peer, &address);
    if (address_length == 0 || six != datagram->six) {
        return FDN_NET_INVALID_ADDRESS;
    }
    if (fdn_net_datagram_aborted(datagram)) {
        return FDN_NET_CLOSED;
    }
    for (;;) {
        /* The socket is open as long as this half is. */
        if (fdn_net_send_to(datagram->socket, data, (size_t)length,
                            (const struct sockaddr *)&address, address_length) >= 0) {
            return FDN_NET_OK;
        }
        const int error = fdn_net_last_error();
        if (fdn_net_datagram_unheard(error)) {
            continue;
        }
        return fdn_net_datagram_no_room(error) ? FDN_NET_NO_ROOM : FDN_NET_IO;
    }
}

/* Windows reports a datagram above the limit as an error, after it filled the buffer. */
static bool fdn_net_datagram_cut(int error) {
#if defined(_WIN32)
    return error == WSAEMSGSIZE;
#else
    (void)error;
    return false;
#endif
}

static int32_t fdn_net_receive_ready(fdn_net_request *request) {
    fdn_net_datagram *datagram = request->value.receive.datagram;
    struct sockaddr_storage address;
    int address_length;
    fdn_net_peer peer;
    if (fdn_net_datagram_aborted(datagram)) {
        return FDN_NET_CLOSED;
    }
    for (;;) {
        int count = fdn_net_receive_from(request->socket, datagram->data,
                                         request->value.receive.limit, &address,
                                         &address_length);
        if (count < 0) {
            const int error = fdn_net_last_error();
            if (fdn_net_datagram_unheard(error)) {
                continue;
            }
            if (!fdn_net_datagram_cut(error)) {
                return fdn_net_would_block(error) ? FDN_NET_PENDING : FDN_NET_IO;
            }
            count = (int)request->value.receive.limit;
        }
        if (!fdn_net_peer_from(&address, &peer)) {
            return FDN_NET_IO;
        }
        uint8_t *data = NULL;
        if (count != 0) {
            data = fdn_alloc((size_t)count);
            (void)memcpy(data, datagram->data, (size_t)count);
        }
        if (fdn_bytes_adopt(data, (size_t)count, (size_t)count, request->value.receive.bytes) !=
            0) {
            fdn_dealloc(data);
            return FDN_NET_IO;
        }
        *request->value.receive.high = peer.high;
        *request->value.receive.low = peer.low;
        *request->value.receive.port = peer.port;
        *request->value.receive.zone = peer.zone;
        *request->value.receive.six = peer.six;
        return FDN_NET_OK;
    }
}

void foundation_runtime_net_datagram_receive_until_start(
    uint64_t receiver, uint64_t limit, uint64_t deadline, uint64_t *bytes, uint64_t *high,
    uint64_t *low, uint64_t *port, uint32_t *zone, bool *six, fdn_reactor_operation *operation) {
    /* No datagram is longer. */
    const size_t longest = 65535;
    fdn_net_datagram *datagram = (fdn_net_datagram *)(uintptr_t)receiver;
    fdn_net_request request;
    if (bytes == NULL || high == NULL || low == NULL || port == NULL || zone == NULL ||
        six == NULL || operation == NULL) {
        fdn_panic_cstr("invalid network datagram receive");
    }
    *bytes = 0;
    if (datagram == NULL) {
        fdn_reactor_complete(operation, FDN_NET_CLOSED);
        return;
    }
    if (limit == 0 || limit > UINT64_C(16777216)) {
        fdn_reactor_complete(operation, FDN_NET_INVALID_LIMIT);
        return;
    }
    (void)memset(&request, 0, sizeof(request));
    request.operation = operation;
    request.kind = FDN_NET_REQUEST_RECEIVE;
    request.socket = datagram->socket;
    request.deadline = deadline;
    request.value.receive.datagram = datagram;
    request.value.receive.limit = limit > longest ? longest : (size_t)limit;
    request.value.receive.bytes = bytes;
    request.value.receive.high = high;
    request.value.receive.low = low;
    request.value.receive.port = port;
    request.value.receive.zone = zone;
    request.value.receive.six = six;
    if (datagram->capacity < request.value.receive.limit) {
        fdn_dealloc(datagram->data);
        datagram->data = fdn_alloc(request.value.receive.limit);
        datagram->capacity = request.value.receive.limit;
    }
    /* A datagram that arrived already is taken here, without a wait, and is not late. */
    int32_t status = fdn_net_receive_ready(&request);
    if (status == FDN_NET_PENDING && deadline != UINT64_MAX &&
        foundation_runtime_time_monotonic_nanoseconds() >= deadline) {
        status = FDN_NET_TIMEOUT;
    }
    if (status != FDN_NET_PENDING) {
        fdn_reactor_complete(operation, status);
        return;
    }
    fdn_net_datagram_enter(datagram);
    if (datagram->aborted) {
        status = FDN_NET_CLOSED;
    } else if (!fdn_net_submit(&request)) {
        status = FDN_NET_IO;
    }
    fdn_net_datagram_leave(datagram);
    if (status != FDN_NET_PENDING) {
        fdn_reactor_complete(operation, status);
    }
}

void foundation_runtime_net_datagram_receive_cancel(fdn_reactor_operation *operation) {
    fdn_net_cancel(operation);
}

static int fdn_net_local_rank(const struct sockaddr *address,
                              bool include_loopback) {
    if (address->sa_family == AF_INET) {
        const struct sockaddr_in *value = (const struct sockaddr_in *)address;
        const uint32_t host = ntohl(value->sin_addr.s_addr);
        const bool loopback = (host & UINT32_C(0xff000000)) ==
                              UINT32_C(0x7f000000);
        if (host == 0 || IN_MULTICAST(host) || (host & UINT32_C(0xffff0000)) ==
            UINT32_C(0xa9fe0000) || (loopback && !include_loopback)) {
            return -1;
        }
        if ((host & UINT32_C(0xff000000)) == UINT32_C(0x0a000000) ||
            (host & UINT32_C(0xfff00000)) == UINT32_C(0xac100000) ||
            (host & UINT32_C(0xffff0000)) == UINT32_C(0xc0a80000)) {
            return 0;
        }
        return loopback ? 4 : 1;
    }
    if (address->sa_family == AF_INET6) {
        const struct sockaddr_in6 *value = (const struct sockaddr_in6 *)address;
        const uint8_t *bytes = value->sin6_addr.s6_addr;
        if (IN6_IS_ADDR_UNSPECIFIED(&value->sin6_addr) ||
            IN6_IS_ADDR_MULTICAST(&value->sin6_addr) ||
            IN6_IS_ADDR_LINKLOCAL(&value->sin6_addr) ||
            (IN6_IS_ADDR_LOOPBACK(&value->sin6_addr) && !include_loopback)) {
            return -1;
        }
        if ((bytes[0] & 0xfeU) == 0xfcU) {
            return 2;
        }
        return IN6_IS_ADDR_LOOPBACK(&value->sin6_addr) ? 4 : 3;
    }
    return -1;
}

static bool fdn_net_local_text(const struct sockaddr *address, char *text,
                               size_t capacity) {
    const void *source;
    if (address->sa_family == AF_INET) {
        source = &((const struct sockaddr_in *)address)->sin_addr;
    } else if (address->sa_family == AF_INET6) {
        source = &((const struct sockaddr_in6 *)address)->sin6_addr;
    } else {
        return false;
    }
    return inet_ntop(address->sa_family, source, text,
#if defined(_WIN32)
                     (DWORD)capacity
#else
                     (socklen_t)capacity
#endif
                     ) != NULL;
}

static int fdn_net_local_compare(const void *left, const void *right) {
    const fdn_net_local_address *first = left;
    const fdn_net_local_address *second = right;
    if (first->rank != second->rank) {
        return first->rank < second->rank ? -1 : 1;
    }
    return strcmp(first->text, second->text);
}

static void fdn_net_local_destroy(fdn_net_local_addresses *addresses) {
    size_t index;
    if (addresses == NULL) {
        return;
    }
    for (index = 0; index < addresses->count; ++index) {
        fdn_dealloc(addresses->items[index].text);
    }
    fdn_dealloc(addresses->items);
    fdn_dealloc(addresses);
    fdn_net_count_remove(&fdn_net_local_addresses_count);
}

static void fdn_net_local_compact(fdn_net_local_addresses *addresses) {
    size_t read_index;
    size_t write_index = 0;
    qsort(addresses->items, addresses->count, sizeof(*addresses->items),
          fdn_net_local_compare);
    for (read_index = 0; read_index < addresses->count; ++read_index) {
        if (write_index != 0 &&
            strcmp(addresses->items[write_index - 1].text,
                   addresses->items[read_index].text) == 0) {
            fdn_dealloc(addresses->items[read_index].text);
            continue;
        }
        if (write_index != read_index) {
            addresses->items[write_index] = addresses->items[read_index];
        }
        ++write_index;
    }
    addresses->count = write_index;
}

static void fdn_net_local_store(fdn_net_local_addresses *addresses,
                                const struct sockaddr *address,
                                bool include_loopback) {
    char text[INET6_ADDRSTRLEN];
    const int rank = fdn_net_local_rank(address, include_loopback);
    size_t length;
    char *copy;
    if (rank < 0 || !fdn_net_local_text(address, text, sizeof(text))) {
        return;
    }
    length = strlen(text);
    copy = fdn_alloc(length + 1);
    (void)memcpy(copy, text, length + 1);
    addresses->items[addresses->count].text = copy;
    addresses->items[addresses->count].rank = rank;
    ++addresses->count;
}

int32_t foundation_runtime_net_local_addresses_open(bool include_loopback,
                                                    uint64_t *handle,
                                                    uint64_t *count) {
    fdn_net_local_addresses *addresses;
    size_t capacity = 0;
    if (handle == NULL || count == NULL) {
        fdn_panic_cstr("network local address output is null");
    }
    *handle = 0;
    *count = 0;
    addresses = fdn_alloc(sizeof(*addresses));
    addresses->items = NULL;
    addresses->count = 0;
#if defined(_WIN32)
    {
        ULONG length = 0;
        IP_ADAPTER_ADDRESSES *adapters;
        IP_ADAPTER_ADDRESSES *adapter;
        const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST |
                            GAA_FLAG_SKIP_DNS_SERVER;
        ULONG status = GetAdaptersAddresses(AF_UNSPEC, flags, NULL, NULL,
                                            &length);
        if (status != ERROR_BUFFER_OVERFLOW || length == 0) {
            fdn_dealloc(addresses);
            return FDN_NET_IO;
        }
        adapters = fdn_alloc((size_t)length);
        status = GetAdaptersAddresses(AF_UNSPEC, flags, NULL, adapters,
                                      &length);
        if (status != NO_ERROR) {
            fdn_dealloc(adapters);
            fdn_dealloc(addresses);
            return FDN_NET_IO;
        }
        for (adapter = adapters; adapter != NULL; adapter = adapter->Next) {
            IP_ADAPTER_UNICAST_ADDRESS *item;
            if (adapter->OperStatus != IfOperStatusUp) {
                continue;
            }
            for (item = adapter->FirstUnicastAddress; item != NULL;
                 item = item->Next) {
                if (item->Address.lpSockaddr != NULL) {
                    ++capacity;
                }
            }
        }
        if (capacity != 0) {
            addresses->items = fdn_alloc(capacity * sizeof(*addresses->items));
            for (adapter = adapters; adapter != NULL; adapter = adapter->Next) {
                IP_ADAPTER_UNICAST_ADDRESS *item;
                if (adapter->OperStatus != IfOperStatusUp) {
                    continue;
                }
                for (item = adapter->FirstUnicastAddress; item != NULL;
                     item = item->Next) {
                    if (item->Address.lpSockaddr != NULL) {
                        fdn_net_local_store(addresses,
                                            item->Address.lpSockaddr,
                                            include_loopback);
                    }
                }
            }
        }
        fdn_dealloc(adapters);
    }
#else
    {
        struct ifaddrs *interfaces = NULL;
        struct ifaddrs *item;
        if (getifaddrs(&interfaces) != 0) {
            fdn_dealloc(addresses);
            return FDN_NET_IO;
        }
        for (item = interfaces; item != NULL; item = item->ifa_next) {
            if (item->ifa_addr != NULL && (item->ifa_flags & IFF_UP) != 0 &&
                (item->ifa_addr->sa_family == AF_INET ||
                 item->ifa_addr->sa_family == AF_INET6)) {
                ++capacity;
            }
        }
        if (capacity != 0) {
            addresses->items = fdn_alloc(capacity * sizeof(*addresses->items));
            for (item = interfaces; item != NULL; item = item->ifa_next) {
                if (item->ifa_addr != NULL &&
                    (item->ifa_flags & IFF_UP) != 0) {
                    fdn_net_local_store(addresses, item->ifa_addr,
                                        include_loopback);
                }
            }
        }
        freeifaddrs(interfaces);
    }
#endif
    if (addresses->count > 1) {
        fdn_net_local_compact(addresses);
    }
    fdn_net_count_add(&fdn_net_local_addresses_count);
    *handle = (uint64_t)(uintptr_t)addresses;
    *count = (uint64_t)addresses->count;
    return FDN_NET_OK;
}

int32_t foundation_runtime_net_local_address_at(uint64_t handle,
                                                uint64_t index,
                                                fdn_string *address) {
    const fdn_net_local_addresses *addresses =
        (const fdn_net_local_addresses *)(uintptr_t)handle;
    const char *text;
    size_t length;
    if (address == NULL) {
        fdn_panic_cstr("network local address text output is null");
    }
    fdn_string_drop(address);
    *address = fdn_string_static("", 0);
    if (addresses == NULL || index >= (uint64_t)addresses->count) {
        return FDN_NET_INVALID_ADDRESS;
    }
    text = addresses->items[(size_t)index].text;
    length = strlen(text);
    address->data = fdn_alloc(length);
    (void)memcpy((char *)address->data, text, length);
    address->length = length;
    address->owned = 1;
    return FDN_NET_OK;
}

void foundation_runtime_net_local_addresses_close(uint64_t *handle) {
    if (handle == NULL || *handle == 0) {
        return;
    }
    fdn_net_local_destroy((fdn_net_local_addresses *)(uintptr_t)*handle);
    *handle = 0;
}

uint64_t foundation_runtime_net_live_addresses(void) {
    return fdn_net_count_read(&fdn_net_addresses_count);
}

uint64_t foundation_runtime_net_live_listeners(void) {
    return fdn_net_count_read(&fdn_net_listeners_count);
}

uint64_t foundation_runtime_net_live_connections(void) {
    return fdn_net_count_read(&fdn_net_connections_count);
}

uint64_t foundation_runtime_net_live_datagrams(void) {
    return fdn_net_count_read(&fdn_net_datagrams_count);
}

uint64_t foundation_runtime_net_live_local_addresses(void) {
    return fdn_net_count_read(&fdn_net_local_addresses_count);
}

uint64_t foundation_runtime_net_live_requests(void) {
    return fdn_net_count_read(&fdn_net_requests_count);
}

uint64_t foundation_runtime_net_live_services(void) {
    return fdn_net_count_read(&fdn_net_services_count);
}
