# JSON-RPC WebAssembly Integration

## Build

Build with the Emscripten toolchain and `wasm-objdump`:

```sh
cmake --preset lpac-rpc-wasm
cmake --build --preset lpac-rpc-wasm
cmake --install cmake-build-emscripten --component lpac-rpc-wasm
```

Installation places `lpac-rpc.wasm` under `cmake-build-emscripten/bin`. It is a standalone reactor with no WASI
imports. Asyncify is always enabled; there is no configuration option to disable it.

## Host interface

### Exports and imports

- The module exports `lpac_version`, `lpac_rpc_init`, `lpac_rpc_server`, `malloc`, `free`, and the Asyncify unwind/rewind
  controls.
- The module imports `lpac_rpc_client` for requests from LPAC to the host and `euicc_apdu_unhandled_tag_print` for an
  optional logging hook.
- The standalone module does not include Emscripten's JavaScript glue.

### Initialization and requests

1. The host **MUST** call `_initialize` once, then call `lpac_rpc_init`.
2. The host **MUST** pass a readable JSON-RPC request buffer in module memory and its byte length to
   `lpac_rpc_server`; the length excludes any NUL terminator, and a terminator is not required.
3. The host **MUST** pass writable module-memory pointers for the response pointer and response length. The function
   returns `0` when it produces a response (including a JSON-RPC error response) and non-zero on failure; on success,
   the response is NUL-terminated and its reported length excludes that terminator. There is no fixed response length
   limit. If a callback suspends the call, the host **MUST** resume it through the Asyncify protocol before using the
   result.

### Host callback

The host **MUST** handle `lpac_rpc_client` calls by reading exactly `request_len` bytes from module memory; the request
length excludes an optional NUL terminator. The host **MUST** write the response pointer and response length through the
supplied output pointers and return `0` on success or non-zero on failure. For notifications, it **MUST** set the response
pointer to `NULL` and its length to zero. For other requests, it **MUST** provide the exact JSON response bytes in a
readable module-memory buffer allocated with the module's `malloc`; the response length excludes any optional NUL
terminator and **MUST NOT** exceed 16 KiB; LPAC releases the buffer after processing it.

### Memory and ownership

- The host **MUST** use the module's `malloc` and `free` for strings crossing the API boundary.
- The host **MUST** release a response returned by `lpac_rpc_server` with the module's `free` function.
- LPAC **MUST** release a non-NULL response returned by `lpac_rpc_client` with the module's `free` function.
- When both output pointers are valid, a failed `lpac_rpc_server` call leaves the response pointer `NULL` and its length
  zero.
- `lpac_version` returns a static string; ownership does not transfer.
- Reentrant calls to `lpac_rpc_server` or `lpac_rpc_init` from the host callback fail.
- The `lpac_rpc_server` request length **MUST NOT** exceed 16 KiB; `lpac_rpc_client` has no fixed request size limit.
  The response length returned by `lpac_rpc_client` **MUST NOT** exceed 16 KiB; `lpac_rpc_server` has no fixed response
  size limit. Embedded NUL bytes in the server request and client response are rejected; both interfaces read only the
  stated lengths.

### Asyncify

Asyncify is always enabled. A synchronous `lpac_rpc_client` host callback works as usual. To perform asynchronous I/O,
the host **MUST** unwind the WebAssembly stack when starting the operation, stop the unwind after `lpac_rpc_server`
returns, then start a rewind and call `lpac_rpc_server` again after the operation completes. On the rewind, the imported
callback is invoked again and **MUST** provide the actual response. Returning a JavaScript `Promise` by itself does not
suspend the WebAssembly call. The following browser-side sketch shows the protocol; `hostRpc` returns a JSON response
string (or `null` for a notification), and request-buffer setup is omitted for brevity:

```js
const encoder = new TextEncoder();
const decoder = new TextDecoder();
let wasm;
let asyncifyData;
let unwindRequested = false;
let pendingResponse;
let resumeResult;

function allocateAsyncifyData() {
  const stackSize = 32 * 1024;
  const data = wasm.malloc(8 + stackSize);
  if (!data) throw new Error("Asyncify buffer allocation failed");
  const view = new DataView(wasm.memory.buffer);
  view.setUint32(data, data + 8, true);
  view.setUint32(data + 4, data + 8 + stackSize, true);
  return data;
}

const imports = {
  env: {
    euicc_apdu_unhandled_tag_print() {},
    lpac_rpc_client(requestPtr, requestLen, responsePtr, responseLenPtr) {
      let view = new DataView(wasm.memory.buffer);
      view.setUint32(responsePtr, 0, true);
      view.setUint32(responseLenPtr, 0, true);

      if (resumeResult !== undefined) {
        const result = resumeResult;
        resumeResult = undefined;
        wasm.asyncify_stop_rewind();
        if (!result.ok) return -1;
        if (result.value === null) return 0;

        const bytes = encoder.encode(result.value);
        if (bytes.length === 0 || bytes.length > 16 * 1024) return -1;
        const response = wasm.malloc(bytes.length);
        if (!response) return -1;
        new Uint8Array(wasm.memory.buffer, response, bytes.length).set(bytes);
        view = new DataView(wasm.memory.buffer);
        view.setUint32(responsePtr, response, true);
        view.setUint32(responseLenPtr, bytes.length, true);
        return 0;
      }

      const request = decoder.decode(new Uint8Array(wasm.memory.buffer, requestPtr, requestLen));
      pendingResponse = Promise.resolve().then(() => hostRpc(request));
      unwindRequested = true;
      wasm.asyncify_start_unwind(asyncifyData);
      return -1;
    },
  },
};

async function callRpcServer(requestPtr, requestLen, responsePtr, responseLenPtr) {
  let status = wasm.lpac_rpc_server(requestPtr, requestLen, responsePtr, responseLenPtr);
  while (unwindRequested) {
    unwindRequested = false;
    wasm.asyncify_stop_unwind();
    resumeResult = await pendingResponse.then(
      (value) => ({ ok: true, value }),
      () => ({ ok: false }),
    );
    pendingResponse = undefined;
    wasm.asyncify_start_rewind(asyncifyData);
    status = wasm.lpac_rpc_server(requestPtr, requestLen, responsePtr, responseLenPtr);
  }
  return status;
}

// After `const { instance } = await WebAssembly.instantiate(wasmBytes, imports)`:
wasm = instance.exports;
wasm._initialize();
asyncifyData = allocateAsyncifyData();
wasm.lpac_rpc_init();
```

The host **MUST** serialize calls and allocate the Asyncify data/stack buffer in module memory. Increase `stackSize` if
the call stack exceeds the allocated buffer; free `asyncifyData` with the module's `free` after all suspended calls
have completed.

## Scope

- Built-in APDU and HTTP operations use the `lpac_rpc_client` host callback.
- `euicc.{list,setup}_{apdu,http}_driver` and `rpc.discover` are unavailable.
- Integrators **MUST** serialize calls and **MUST NOT** call the API concurrently or re-enter it from the callback;
  reentrant `lpac_rpc_server` and `lpac_rpc_init` calls are rejected by the module.
- Integrators **MUST** follow the [eUICC lifecycle](RPC-INTEGRATION.md#euicc-lifecycle) before and after business operations.

See [JSON-RPC integration](RPC-INTEGRATION.md) for the API and general integration requirements.