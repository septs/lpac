# JSON-RPC WebAssembly Integration

## Build

Build with the Emscripten toolchain and `wasm-objdump`:

```sh
cmake --preset lpac-rpc-wasm
cmake --build --preset lpac-rpc-wasm
cmake --install cmake-build-emscripten --component lpac-rpc-wasm
```

Installation places `lpac-rpc.wasm` under `cmake-build-emscripten/bin`. It is a standalone reactor with no WASI
imports. Asyncify support is **OPTIONAL** and disabled by default; enable it with
`-DLPAC_BUILD_RPC_WASM_ASYNCIFY=ON` when configuring CMake.

## Host interface

### Exports and imports

- The module exports `lpac_version`, `lpac_rpc_init`, `lpac_rpc_server`, `malloc`, and `free`.
- The module imports `lpac_rpc_client` for requests from LPAC to the host.
- The standalone module does not include Emscripten's JavaScript glue.

### Initialization and requests

1. The host **MUST** call `_initialize` once, then call `lpac_rpc_init`.
2. The host **MUST** pass a NUL-terminated JSON-RPC request in module memory to `lpac_rpc_server`.
3. `lpac_rpc_server` returns a response string or `NULL`. If a callback suspends the call, the host **MUST** resume it
   through the Asyncify protocol before using the result.

### Host callback

The host **MUST** handle `lpac_rpc_client` calls by reading the request from module memory. For notifications, it **MUST**
return `NULL`. For other requests, it **MUST** return a NUL-terminated response string allocated in module memory; LPAC
releases that response after processing it.

### Memory and ownership

- The host **MUST** use the module's `malloc` and `free` for strings crossing the API boundary.
- The host **MUST** release strings returned by `lpac_rpc_server` with the module's `free` function.
- `lpac_version` returns a static string; ownership does not transfer.
- Each C string **MUST** be kept within 16 KiB.

### Asyncify

Asyncify support is **OPTIONAL** (see [Build](#build)). When enabled, calls through `lpac_rpc_server` can suspend while
waiting for the host callback. Without Asyncify, the host callback **MUST** complete synchronously. With Asyncify enabled,
the host **MAY** handle the callback synchronously; to perform asynchronous I/O, it **MUST** implement the Asyncify
suspend/resume protocol and **MUST NOT** treat returning a JavaScript `Promise` from the import alone as sufficient.

## Scope

- Built-in APDU and HTTP operations use the `lpac_rpc_client` host callback.
- `euicc.{list,setup}_{apdu,http}_driver` and `rpc.discover` are unavailable.
- Integrators **MUST** serialize calls and **MUST NOT** call the API concurrently or re-enter it from the callback.
- Integrators **MUST** follow the [eUICC lifecycle](RPC-INTEGRATION.md#euicc-lifecycle) before and after business operations.

See [JSON-RPC integration](RPC-INTEGRATION.md) for the API and general integration requirements.