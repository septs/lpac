#include "rpc_shared_test.h"

#include <dirent.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void set_error(char *error, const size_t error_size, const char *format, ...) {
    va_list args;
    va_start(args, format);
    (void)vsnprintf(error, error_size, format, args);
    va_end(args);
}

void rpc_shared_set_replay_error(rpc_shared_state *state, const char *format, ...) {
    if (state->error[0] != '\0')
        return;
    va_list args;
    va_start(args, format);
    (void)vsnprintf(state->error, sizeof(state->error), format, args);
    va_end(args);
}

static bool has_jsonl_extension(const char *name) {
    const size_t name_length = strlen(name);
    const char extension[] = ".jsonl";
    const size_t extension_length = sizeof(extension) - 1;
    return name_length >= extension_length && strcmp(name + name_length - extension_length, extension) == 0;
}

static int compare_fixture_paths(const void *left, const void *right) {
    const char *const *left_path = left;
    const char *const *right_path = right;
    return strcmp(*left_path, *right_path);
}

void rpc_shared_free_fixture_paths(char **fixture_paths, const size_t fixture_count) {
    for (size_t i = 0; i < fixture_count; i++)
        free(fixture_paths[i]);
    free(fixture_paths);
}

int rpc_shared_collect_fixture_paths(char ***fixture_paths, size_t *fixture_count, char *error,
                                     const size_t error_size) {
    *fixture_paths = NULL;
    *fixture_count = 0;

    DIR *directory = opendir(LPAC_RPC_FIXTURE_DIR);
    if (directory == NULL) {
        set_error(error, error_size, "Unable to open RPC fixture directory: %s", LPAC_RPC_FIXTURE_DIR);
        return -1;
    }

    const size_t directory_length = strlen(LPAC_RPC_FIXTURE_DIR);
    const bool needs_separator = directory_length > 0 && LPAC_RPC_FIXTURE_DIR[directory_length - 1] != '/';
    struct dirent *entry;
    while ((entry = readdir(directory)) != NULL) {
        if (!has_jsonl_extension(entry->d_name))
            continue;

        const size_t path_length = directory_length + (needs_separator ? 1 : 0) + strlen(entry->d_name) + 1;
        char *path = malloc(path_length);
        if (path == NULL) {
            set_error(error, error_size, "Unable to allocate RPC fixture path");
            goto failure;
        }
        (void)snprintf(path, path_length, "%s%s%s", LPAC_RPC_FIXTURE_DIR, needs_separator ? "/" : "", entry->d_name);

        struct stat path_status;
        if (stat(path, &path_status) == 0 && !S_ISREG(path_status.st_mode)) {
            free(path);
            continue;
        }

        char **new_paths = realloc(*fixture_paths, (*fixture_count + 1) * sizeof(**fixture_paths));
        if (new_paths == NULL) {
            free(path);
            set_error(error, error_size, "Unable to allocate RPC fixture list");
            goto failure;
        }
        *fixture_paths = new_paths;
        (*fixture_paths)[(*fixture_count)++] = path;
    }
    closedir(directory);

    if (*fixture_count > 1)
        qsort(*fixture_paths, *fixture_count, sizeof(**fixture_paths), compare_fixture_paths);
    return 0;

failure:
    closedir(directory);
    rpc_shared_free_fixture_paths(*fixture_paths, *fixture_count);
    *fixture_paths = NULL;
    *fixture_count = 0;
    return -1;
}

rpc_shared_fixture_parameter *rpc_shared_fixture_test_parameters(size_t *fixture_count) {
    char **fixture_paths = NULL;
    *fixture_count = 0;
    char collection_error[1024] = {0};
    if (rpc_shared_collect_fixture_paths(&fixture_paths, fixture_count, collection_error, sizeof(collection_error)) != 0
        || *fixture_count == 0) {
        static rpc_shared_fixture_parameter invalid_fixture_parameter;
        if (collection_error[0] == '\0')
            set_error(collection_error, sizeof(collection_error), "No JSONL RPC fixtures found in %s",
                      LPAC_RPC_FIXTURE_DIR);
        invalid_fixture_parameter.valid = false;
        (void)snprintf(invalid_fixture_parameter.error, sizeof(invalid_fixture_parameter.error), "%s",
                       collection_error);
        *fixture_count = 1;
        return &invalid_fixture_parameter;
    }

    rpc_shared_fixture_parameter *parameters = calloc(*fixture_count, sizeof(*parameters));
    if (parameters == NULL) {
        rpc_shared_free_fixture_paths(fixture_paths, *fixture_count);
        static rpc_shared_fixture_parameter invalid_fixture_parameter;
        invalid_fixture_parameter.valid = false;
        (void)snprintf(invalid_fixture_parameter.error, sizeof(invalid_fixture_parameter.error),
                       "Unable to allocate RPC fixture test parameters");
        *fixture_count = 1;
        return &invalid_fixture_parameter;
    }

    for (size_t i = 0; i < *fixture_count; i++) {
        const int path_length = snprintf(parameters[i].path, sizeof(parameters[i].path), "%s", fixture_paths[i]);
        if (path_length < 0 || (size_t)path_length >= sizeof(parameters[i].path)) {
            rpc_shared_free_fixture_paths(fixture_paths, *fixture_count);
            free(parameters);
            static rpc_shared_fixture_parameter invalid_fixture_parameter;
            invalid_fixture_parameter.valid = false;
            (void)snprintf(invalid_fixture_parameter.error, sizeof(invalid_fixture_parameter.error),
                           "RPC fixture path exceeds the supported length");
            *fixture_count = 1;
            return &invalid_fixture_parameter;
        }
        parameters[i].valid = true;
    }
    rpc_shared_free_fixture_paths(fixture_paths, *fixture_count);
    return parameters;
}

cJSON *rpc_shared_read_fixture(const char *path, char *error, const size_t error_size) {
    FILE *fixture = fopen(path, "rb");
    if (fixture == NULL) {
        set_error(error, error_size, "Unable to open RPC fixture: %s", path);
        return NULL;
    }

    if (fseek(fixture, 0, SEEK_END) != 0) {
        set_error(error, error_size, "Unable to seek RPC fixture: %s", path);
        fclose(fixture);
        return NULL;
    }
    const long file_size = ftell(fixture);
    if (file_size < 0 || fseek(fixture, 0, SEEK_SET) != 0) {
        set_error(error, error_size, "Unable to determine RPC fixture size: %s", path);
        fclose(fixture);
        return NULL;
    }

    const size_t size = (size_t)file_size;
    char *content = malloc(size + 1);
    if (content == NULL) {
        set_error(error, error_size, "Unable to allocate memory for RPC fixture");
        fclose(fixture);
        return NULL;
    }
    const size_t bytes_read = fread(content, 1, size, fixture);
    const bool read_failed = bytes_read != size || ferror(fixture);
    fclose(fixture);
    if (read_failed) {
        set_error(error, error_size, "Unable to read RPC fixture: %s", path);
        free(content);
        return NULL;
    }
    content[size] = '\0';

    cJSON *events = cJSON_CreateArray();
    if (events == NULL) {
        set_error(error, error_size, "Unable to allocate RPC fixture messages");
        free(content);
        return NULL;
    }

    char *line = content;
    const char *content_end = content + size;
    int line_number = 0;
    while (line < content_end) {
        char *newline = memchr(line, '\n', (size_t)(content_end - line));
        const size_t line_size = newline == NULL ? (size_t)(content_end - line) : (size_t)(newline - line);
        if (newline != NULL)
            *newline = '\0';
        line_number++;

        if (strspn(line, " \t\r") != line_size) {
            cJSON *message = cJSON_Parse(line);
            if (!cJSON_IsObject(message)) {
                set_error(error, error_size, "Invalid JSONL fixture message %d in %s", line_number, path);
                cJSON_Delete(message);
                cJSON_Delete(events);
                free(content);
                return NULL;
            }
            if (!cJSON_AddItemToArray(events, message)) {
                set_error(error, error_size, "Unable to add RPC fixture message %d", line_number);
                cJSON_Delete(message);
                cJSON_Delete(events);
                free(content);
                return NULL;
            }
        }

        if (newline == NULL)
            break;
        line = newline + 1;
    }
    free(content);
    return events;
}

cJSON *rpc_shared_next_message(rpc_shared_state *state, const bool expect_response) {
    if (state->next_event >= state->event_count) {
        rpc_shared_set_replay_error(state, "Fixture ended while expecting a %s message",
                                    expect_response ? "response" : "request");
        return NULL;
    }

    const int event_number = state->next_event + 1;
    cJSON *message = cJSON_GetArrayItem(state->events, state->next_event);
    if (!cJSON_IsObject(message)) {
        rpc_shared_set_replay_error(state, "Invalid RPC fixture message %d", event_number);
        return NULL;
    }

    if (cJSON_GetObjectItemCaseSensitive(message, "jsonrpc") == NULL
        && cJSON_AddStringToObject(message, "jsonrpc", "2.0") == NULL) {
        rpc_shared_set_replay_error(state, "Unable to add JSON-RPC version to fixture message %d", event_number);
        return NULL;
    }
    if (rpc_is_response(message) != expect_response) {
        rpc_shared_set_replay_error(state, "Fixture message %d is a %s; expected a %s", event_number,
                                    rpc_is_response(message) ? "response" : "request",
                                    expect_response ? "response" : "request");
        return NULL;
    }
    state->next_event++;
    return message;
}

int rpc_shared_compare_message(rpc_shared_state *state, const bool expect_response, const cJSON *actual) {
    cJSON *expected = rpc_shared_next_message(state, expect_response);
    if (expected == NULL)
        return -1;

    const cJSON *expected_result = cJSON_GetObjectItemCaseSensitive(expected, "result");
    const cJSON *actual_result = cJSON_GetObjectItemCaseSensitive(actual, "result");
    if (expect_response && cJSON_IsString(expected_result)
        && strcmp(cJSON_GetStringValue(expected_result), "$LPAC_VERSION") == 0 && cJSON_IsString(actual_result)) {
        cJSON *version = cJSON_Duplicate(actual_result, true);
        if (version == NULL || !cJSON_ReplaceItemInObjectCaseSensitive(expected, "result", version)) {
            cJSON_Delete(version);
            rpc_shared_set_replay_error(state, "Unable to normalize LPAC version in RPC fixture");
            return -1;
        }
    }

    if (!cJSON_Compare(actual, expected, true)) {
        char *actual_text = cJSON_PrintUnformatted(actual);
        char *expected_text = cJSON_PrintUnformatted(expected);
        rpc_shared_set_replay_error(state, "Replay mismatch at fixture message %d: expected %s, got %s",
                                    state->next_event, expected_text ? expected_text : "<unavailable>",
                                    actual_text ? actual_text : "<unavailable>");
        cJSON_free(actual_text);
        cJSON_free(expected_text);
        return -1;
    }
    return 0;
}

static cJSON *dispatch_request(rpc_shared_state *state, const cJSON *request);

static cJSON *replay_callback_request(rpc_shared_state *state, const cJSON *request, const bool expect_response) {
    state->callback_request_count++;
    if (rpc_shared_compare_message(state, false, request) != 0)
        return NULL;

    if (!expect_response || rpc_is_notification(request))
        return NULL;

    while (state->next_event < state->event_count) {
        const cJSON *next = cJSON_GetArrayItem(state->events, (int)state->next_event);
        if (cJSON_HasObjectItem(next, "id") && !cJSON_HasObjectItem(next, "method")
            && (cJSON_HasObjectItem(next, "result") != cJSON_HasObjectItem(next, "error")))
            break;

        cJSON *nested_request = rpc_shared_next_message(state, false);
        if (nested_request == NULL)
            return NULL;
        cJSON *nested_response = dispatch_request(state, nested_request);
        if (nested_response == NULL)
            return NULL;
        const int compare_result = rpc_shared_compare_message(state, true, nested_response);
        cJSON_Delete(nested_response);
        if (compare_result != 0)
            return NULL;
    }

    cJSON *fixture_response = rpc_shared_next_message(state, true);
    if (fixture_response == NULL)
        return NULL;
    cJSON *response = cJSON_Duplicate(fixture_response, true);
    if (response == NULL) {
        rpc_shared_set_replay_error(state, "Unable to copy callback response from RPC fixture");
        return NULL;
    }
    state->callback_response_count++;
    return response;
}

int rpc_shared_send_request(__attribute__((unused)) rpc_ctx *ctx, const cJSON *request, cJSON **response,
                            void *userdata) {
    rpc_shared_state *state = userdata;
    if (response != NULL)
        *response = NULL;

    cJSON *fixture_response = replay_callback_request(state, request, response != NULL);
    if (state->error[0] != '\0')
        return -1;
    if (response != NULL)
        *response = fixture_response;
    return 0;
}

char *rpc_shared_client_request(const char *request, void *userdata) {
    rpc_shared_state *state = userdata;
    cJSON *request_object = cJSON_Parse(request);
    if (request_object == NULL) {
        rpc_shared_set_replay_error(state, "Unable to parse callback request from RPC adapter");
        return NULL;
    }

    cJSON *response = replay_callback_request(state, request_object, !rpc_is_notification(request_object));
    cJSON_Delete(request_object);
    if (response == NULL)
        return NULL;

    char *formatted_response = cJSON_PrintUnformatted(response);
    cJSON_Delete(response);
    if (formatted_response == NULL) {
        rpc_shared_set_replay_error(state, "Unable to format callback response from RPC fixture");
        return NULL;
    }

    const size_t response_length = strlen(formatted_response) + 1;
    char *client_response = malloc(response_length);
    if (client_response == NULL) {
        cJSON_free(formatted_response);
        rpc_shared_set_replay_error(state, "Unable to allocate callback response for RPC adapter");
        return NULL;
    }
    (void)memcpy(client_response, formatted_response, response_length);
    cJSON_free(formatted_response);
    return client_response;
}

static cJSON *dispatch_request(rpc_shared_state *state, const cJSON *request) {
    char *formatted_request = cJSON_PrintUnformatted(request);
    if (formatted_request == NULL) {
        rpc_shared_set_replay_error(state, "Unable to format request for RPC adapter");
        return NULL;
    }

    char *formatted_response = rpc_test_backend_dispatch(formatted_request);
    cJSON_free(formatted_request);
    if (formatted_response == NULL) {
        rpc_shared_set_replay_error(state, "RPC adapter returned no response for fixture message %d",
                                    state->next_event);
        return NULL;
    }

    cJSON *response = cJSON_Parse(formatted_response);
    rpc_test_backend_free(formatted_response);
    if (response == NULL)
        rpc_shared_set_replay_error(state, "RPC adapter returned an invalid response for fixture message %d",
                                    state->next_event);
    return response;
}

int rpc_shared_replay_fixture(const char *fixture_path, char *error, size_t error_size) {
    rpc_shared_state state = {0};
    state.events = rpc_shared_read_fixture(fixture_path, error, error_size);
    if (state.events == NULL)
        return -1;
    state.event_count = cJSON_GetArraySize(state.events);

    const bool backend_initialized = rpc_test_backend_init(rpc_shared_client_request, &state) == 0;
    if (!backend_initialized)
        rpc_shared_set_replay_error(&state, "Unable to initialize RPC adapter");

    while (state.error[0] == '\0' && state.next_event < state.event_count) {
        cJSON *request = rpc_shared_next_message(&state, false);
        if (request == NULL)
            break;

        cJSON *response = dispatch_request(&state, request);
        if (response == NULL) {
            rpc_shared_set_replay_error(&state, "RPC adapter returned no response for fixture message %d",
                                        state.next_event);
            break;
        }
        state.host_request_count++;

        if (rpc_shared_compare_message(&state, true, response) != 0) {
            cJSON_Delete(response);
            break;
        }
        state.host_response_count++;
        cJSON_Delete(response);
    }

    if (state.error[0] == '\0' && state.next_event != state.event_count)
        rpc_shared_set_replay_error(&state, "RPC fixture replay did not consume every message");
    if (state.error[0] == '\0' && (state.host_request_count == 0 || state.host_response_count == 0))
        rpc_shared_set_replay_error(&state, "RPC fixture does not exercise dispatch exchanges");

    if (backend_initialized)
        rpc_test_backend_fini();
    cJSON_Delete(state.events);

    if (state.error[0] != '\0') {
        set_error(error, error_size, "%s", state.error);
        return -1;
    }
    return 0;
}