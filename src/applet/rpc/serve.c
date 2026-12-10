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
    struct list_head list;
} stdio_message;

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
    const cJSON *pending_request;
    cJSON *response;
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

__attribute__((nonnull)) static int stdio_event_loop_enqueue(stdio_event_loop *loop, cJSON *message) {
    stdio_message *item = malloc(sizeof(*item));
    if (!item)
        return -1;
    item->message = message;
    pthread_mutex_lock(&loop->mutex);
    list_add_tail(&item->list, &loop->messages);
    pthread_cond_signal(&loop->condition);
    pthread_mutex_unlock(&loop->mutex);
    return 0;
}

__attribute__((nonnull)) static int stdio_event_loop_next_message(stdio_event_loop *loop, cJSON **message) {
    *message = NULL;
    bool prompted = false;
    pthread_mutex_lock(&loop->mutex);
    while (list_empty(&loop->messages) && loop->input_status == STDIO_INPUT_RUNNING) {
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
        const int result = loop->input_status == STDIO_INPUT_ERROR ? -1 : 0;
        pthread_mutex_unlock(&loop->mutex);
        return result;
    }

    stdio_message *item = list_first_entry(&loop->messages, stdio_message, list);
    list_del(&item->list);
    pthread_mutex_unlock(&loop->mutex);
    *message = item->message;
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
        const bool is_response = message && loop->pending_request && rpc_is_response(message);
        if (is_response && !loop->response && rpc_is_match_response(loop->pending_request, message)) {
            loop->response = message;
            message = NULL;
            pthread_cond_signal(&loop->condition);
        }
        pthread_mutex_unlock(&loop->mutex);

        if (!is_response && stdio_event_loop_enqueue(loop, message) == 0) {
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

__attribute__((nonnull(2, 4))) static int stdio_send_request(__attribute__((unused)) rpc_ctx *ctx, const cJSON *request,
                                                             cJSON **response, void *userdata) {
    stdio_event_loop *loop = userdata;
    const bool wait_for_response = response && !rpc_is_notification(request);
    if (response)
        *response = NULL;
    if (wait_for_response && !cJSON_HasObjectItem(request, "id"))
        return -1;
    pthread_mutex_lock(&loop->mutex);
    const bool input_finished = loop->input_status != STDIO_INPUT_RUNNING;
    if (!input_finished && wait_for_response)
        loop->pending_request = request;
    pthread_mutex_unlock(&loop->mutex);
    if (input_finished)
        return -1;
    if (write_message(request) != 0) {
        if (wait_for_response) {
            pthread_mutex_lock(&loop->mutex);
            loop->pending_request = NULL;
            cJSON_Delete(loop->response);
            loop->response = NULL;
            pthread_mutex_unlock(&loop->mutex);
        }
        return -1;
    }
    if (!wait_for_response)
        return 0;

    pthread_mutex_lock(&loop->mutex);
    while (!loop->response && loop->input_status == STDIO_INPUT_RUNNING) {
        if (pthread_cond_wait(&loop->condition, &loop->mutex) != 0)
            break;
    }
    const int result = loop->response ? 0 : -1;
    if (result == 0) {
        *response = loop->response;
        loop->response = NULL;
    }
    loop->pending_request = NULL;
    pthread_mutex_unlock(&loop->mutex);
    return result;
}

__attribute__((nonnull)) static int stdio_server(stdio_event_loop *loop, rpc_ctx *ctx) {
    for (;;) {
        _cleanup_cjson_ cJSON *request = NULL;
        const int next_message = stdio_event_loop_next_message(loop, &request);
        if (next_message == 0)
            break;
        if (next_message < 0)
            return -1;

        _cleanup_cjson_ cJSON *response = NULL;
        if (request == NULL) {
            response = make_response_obj(NULL, RPC_ERR_PARSING_FAILED);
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
    cJSON_Delete(loop.response);
    free(loop.input);
    pthread_cond_destroy(&loop.condition);
    pthread_mutex_destroy(&loop.mutex);
    rpc_ctx_cleanup(&ctx);
    return ret;
}

struct applet_entry applet_serve = {
    .name = "serve",
    .main = applet_main,
};
