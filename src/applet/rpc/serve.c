#include "applet.h"
#include "lpac/list.h"
#include "lpac/utils.h"
#include "main.h"

#include <driver.h>
#include <rpc_core.h>

#include <errno.h>
#include <pthread.h>
#ifdef _WIN32
#    include <io.h>
#else
#    include <poll.h>
#endif
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#    include <unistd.h>
#endif

#ifdef _WIN32
#    define read _read
#    define isatty _isatty
#    define fileno _fileno
#endif

#define STDIO_READ_BUFFER_SIZE 4096

typedef struct stdio_message {
    cJSON *message;
    bool nested;
    struct list_head list;
} stdio_message;

typedef struct stdio_pending_request {
    const cJSON *request;
    cJSON *response;
    struct list_head list;
} stdio_pending_request;

typedef enum {
    STDIO_INPUT_RUNNING,
    STDIO_INPUT_DONE,
    STDIO_INPUT_ERROR,
} stdio_input_status;

typedef struct {
    char *input;
    size_t input_length;
    size_t input_capacity;
    pthread_mutex_t mutex;
    pthread_cond_t condition;
    stdio_input_status input_status;
    struct list_head messages;
    struct list_head pending_requests;
} stdio_event_loop;

__attribute__((nonnull)) static int stdio_event_loop_append(stdio_event_loop *loop, const char *data,
                                                            const size_t length) {
    if (length > SIZE_MAX - loop->input_length)
        return -1;
    const size_t required = loop->input_length + length;
    if (required > loop->input_capacity) {
        size_t capacity = loop->input_capacity ? loop->input_capacity : STDIO_READ_BUFFER_SIZE;
        while (capacity < required) {
            if (capacity > SIZE_MAX / 2) {
                capacity = required;
                break;
            }
            capacity *= 2;
        }
        char *input = realloc(loop->input, capacity);
        if (!input)
            return -1;
        loop->input = input;
        loop->input_capacity = capacity;
    }
    memcpy(loop->input + loop->input_length, data, length);
    loop->input_length = required;
    return 0;
}

__attribute__((nonnull)) static int stdio_event_loop_read_message(stdio_event_loop *loop, cJSON **message) {
    *message = NULL;
    while (loop->input_length == 0 || !memchr(loop->input, '\n', loop->input_length)) {
#ifndef _WIN32
        struct pollfd stdin_fd = {.fd = STDIN_FILENO, .events = POLLIN};
        int poll_result;
        do {
            poll_result = poll(&stdin_fd, 1, -1);
        } while (poll_result < 0 && errno == EINTR);
        if (poll_result < 0 || (stdin_fd.revents & POLLNVAL)) {
            return -1;
        }
#endif

        char buffer[STDIO_READ_BUFFER_SIZE];
        const ssize_t bytes_read = read(fileno(stdin), buffer, sizeof(buffer));
        if (bytes_read == 0) {
            if (loop->input_length == 0)
                return 0;
            break;
        }
        if (bytes_read < 0) {
            if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK)
                continue;
            return -1;
        }
        if (stdio_event_loop_append(loop, buffer, (size_t)bytes_read) != 0) {
            return -1;
        }
    }

    if (loop->input_length == 0)
        return 0;

    const char *newline = memchr(loop->input, '\n', loop->input_length);
    const size_t line_length = newline ? (size_t)(newline - loop->input) : loop->input_length;
    const size_t consumed = line_length + (newline ? 1 : 0);
    *message = cJSON_ParseWithLength(loop->input, line_length);
    memmove(loop->input, loop->input + consumed, loop->input_length - consumed);
    loop->input_length -= consumed;
    return 1;
}

__attribute__((nonnull)) static int write_message(const cJSON *message) {
    _cleanup_cjson_free_ char *formatted = cJSON_PrintUnformatted(message);
    if (!formatted)
        return -1;
    const int ret = fprintf(stdout, "%s\n", formatted);
    return ret == EOF || fflush(stdout) == EOF ? -1 : 0;
}

__attribute__((nonnull)) static int stdio_event_loop_enqueue(stdio_event_loop *loop, cJSON *message,
                                                             const bool nested) {
    stdio_message *item = malloc(sizeof(*item));
    if (!item)
        return -1;
    item->message = message;
    item->nested = nested;
    pthread_mutex_lock(&loop->mutex);
    list_add_tail(&item->list, &loop->messages);
    pthread_cond_signal(&loop->condition);
    pthread_mutex_unlock(&loop->mutex);
    return 0;
}

__attribute__((nonnull(1, 2))) static int stdio_event_loop_next_message(stdio_event_loop *loop, cJSON **message,
                                                                        const stdio_pending_request *pending,
                                                                        bool *nested) {
    *message = NULL;
    if (nested)
        *nested = false;
    bool prompted = false;
    pthread_mutex_lock(&loop->mutex);
    while (list_empty(&loop->messages) && loop->input_status == STDIO_INPUT_RUNNING
           && !(pending && pending->response)) {
        if (!prompted && isatty(fileno(stdin)) != 0) {
            if (fputs("> ", stderr) == EOF || fflush(stderr) == EOF) {
                pthread_mutex_unlock(&loop->mutex);
                return -1;
            }
            prompted = true;
        }
        if (pthread_cond_wait(&loop->condition, &loop->mutex) != 0) {
            pthread_mutex_unlock(&loop->mutex);
            return -1;
        }
    }
    if (list_empty(&loop->messages)) {
        const int result = pending && pending->response ? 2 : loop->input_status == STDIO_INPUT_ERROR ? -1 : 0;
        pthread_mutex_unlock(&loop->mutex);
        return result;
    }

    stdio_message *item = list_first_entry(&loop->messages, stdio_message, list);
    list_del(&item->list);
    pthread_mutex_unlock(&loop->mutex);
    *message = item->message;
    if (nested)
        *nested = item->nested;
    free(item);
    return 1;
}

static void *stdio_event_loop_input_thread(void *userdata) {
    stdio_event_loop *loop = userdata;
    bool error = false;
    for (;;) {
        _cleanup_cjson_ cJSON *message = NULL;
        const int next_message = stdio_event_loop_read_message(loop, &message);
        if (next_message <= 0) {
            error = next_message < 0;
            break;
        }

        pthread_mutex_lock(&loop->mutex);
        const bool is_response = message && rpc_is_response(message);
        bool nested = false;
        if (is_response) {
            stdio_pending_request *pending;
            list_for_each_entry(pending, &loop->pending_requests, list) {
                if (!pending->response && rpc_is_match_response(pending->request, message)) {
                    pending->response = message;
                    message = NULL;
                    pthread_cond_broadcast(&loop->condition);
                    break;
                }
            }
        } else {
            stdio_pending_request *pending;
            list_for_each_entry(pending, &loop->pending_requests, list) {
                if (!pending->response) {
                    nested = true;
                    break;
                }
            }
        }
        pthread_mutex_unlock(&loop->mutex);

        if (!is_response && stdio_event_loop_enqueue(loop, message, nested) == 0) {
            message = NULL;
        } else if (!is_response) {
            error = true;
        }
        if (error)
            break;
    }

    pthread_mutex_lock(&loop->mutex);
    loop->input_status = error ? STDIO_INPUT_ERROR : STDIO_INPUT_DONE;
    pthread_cond_broadcast(&loop->condition);
    pthread_mutex_unlock(&loop->mutex);
    return NULL;
}

__attribute__((nonnull)) static cJSON *reject_nested_request(const cJSON *request) {
    if (rpc_is_notification(request))
        return NULL;
    return make_response_obj(cJSON_GetObjectItem(request, "id"),
                             rpc_error(-32600, "Nested JSON-RPC requests are not supported"));
}

__attribute__((nonnull(1, 2, 4))) static int
stdio_send_request(__attribute__((unused)) rpc_ctx *ctx, const cJSON *request, cJSON **response, void *userdata) {
    stdio_event_loop *loop = userdata;
    const bool wait_for_response = response && !rpc_is_notification(request);
    stdio_pending_request pending = {.request = request};
    INIT_LIST_HEAD(&pending.list);
    if (response)
        *response = NULL;
    if (wait_for_response && !cJSON_HasObjectItem(request, "id"))
        return -1;
    pthread_mutex_lock(&loop->mutex);
    const bool input_finished = loop->input_status != STDIO_INPUT_RUNNING;
    if (!input_finished && wait_for_response)
        list_add(&pending.list, &loop->pending_requests);
    pthread_mutex_unlock(&loop->mutex);
    if (input_finished)
        return -1;
    if (write_message(request) != 0) {
        if (wait_for_response) {
            pthread_mutex_lock(&loop->mutex);
            list_del(&pending.list);
            pthread_mutex_unlock(&loop->mutex);
        }
        return -1;
    }
    if (!wait_for_response)
        return 0;

    int result = 0;
    for (;;) {
        pthread_mutex_lock(&loop->mutex);
        const bool got_response = pending.response != NULL;
        const bool input_finished_ = loop->input_status != STDIO_INPUT_RUNNING;
        pthread_mutex_unlock(&loop->mutex);
        if (got_response)
            break;
        if (input_finished_) {
            result = -1;
            break;
        }
        _cleanup_cjson_ cJSON *incoming = NULL;
        const int next_message = stdio_event_loop_next_message(loop, &incoming, &pending, NULL);
        if (next_message == 2)
            continue;
        if (next_message <= 0) {
            result = -1;
            break;
        }
        _cleanup_cjson_ cJSON *incoming_response;
        if (incoming == NULL)
            incoming_response = make_response_obj(NULL, RPC_ERR_PARSING_FAILED);
        else
            incoming_response = reject_nested_request(incoming);
        if (incoming_response && write_message(incoming_response) != 0) {
            result = -1;
            break;
        }
    }

    pthread_mutex_lock(&loop->mutex);
    list_del(&pending.list);
    if (result == 0) {
        *response = pending.response;
        pending.response = NULL;
    }
    pthread_mutex_unlock(&loop->mutex);
    cJSON_Delete(pending.response);
    return result;
}

__attribute__((nonnull)) static int stdio_server(stdio_event_loop *loop, rpc_ctx *ctx) {
    for (;;) {
        _cleanup_cjson_ cJSON *request = NULL;
        bool nested = false;
        const int next_message = stdio_event_loop_next_message(loop, &request, NULL, &nested);
        if (next_message == 0)
            break;
        if (next_message < 0)
            return -1;

        _cleanup_cjson_ cJSON *response = NULL;
        if (request == NULL) {
            response = make_response_obj(NULL, RPC_ERR_PARSING_FAILED);
        } else if (nested) {
            response = reject_nested_request(request);
        } else {
            rpc_dispatch(ctx, request, &response);
        }
        if (response && write_message(response) != 0) {
            return -1;
        }
    }
    return 0;
}

static int applet_main(__attribute__((unused)) const int argc, __attribute__((unused)) char **argv) {
    fputs("LPAC JSON-RPC server: read one request per line from stdin; responses are written to stdout.\n", stderr);
    stdio_event_loop loop = {0};
    pthread_t input_thread;
    rpc_ctx ctx = {
        .euicc = &euicc_ctx,
        .on_send_request = stdio_send_request,
        .lcg_state = 0x13579BDF,
        .userdata = &loop,
    };
    INIT_LIST_HEAD(&loop.messages);
    INIT_LIST_HEAD(&loop.pending_requests);
    if (pthread_mutex_init(&loop.mutex, NULL) != 0) {
        return -1;
    }
    if (pthread_cond_init(&loop.condition, NULL) != 0) {
        pthread_mutex_destroy(&loop.mutex);
        return -1;
    }
    euicc_ctx.apdu.interface = &rpc_apdu_interface;
    euicc_ctx.http.interface = &rpc_http_interface;
    euicc_ctx.userdata = &ctx;
    if (pthread_create(&input_thread, NULL, stdio_event_loop_input_thread, &loop) != 0) {
        pthread_cond_destroy(&loop.condition);
        pthread_mutex_destroy(&loop.mutex);
        return -1;
    }
    int ret = stdio_server(&loop, &ctx);
    pthread_mutex_lock(&loop.mutex);
    const bool input_thread_done = loop.input_status != STDIO_INPUT_RUNNING;
    pthread_mutex_unlock(&loop.mutex);
    if (!input_thread_done)
        pthread_cancel(input_thread);
    if (pthread_join(input_thread, NULL) != 0)
        ret = -1;
    while (!list_empty(&loop.messages)) {
        stdio_message *item = list_first_entry(&loop.messages, stdio_message, list);
        list_del(&item->list);
        cJSON_Delete(item->message);
        free(item);
    }
    free(loop.input);
    pthread_cond_destroy(&loop.condition);
    pthread_mutex_destroy(&loop.mutex);
    rpc_cleanup(&ctx);
    return ret;
}

struct applet_entry applet_serve = {
    .name = "serve",
    .main = applet_main,
};
