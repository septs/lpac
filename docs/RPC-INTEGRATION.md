# JSON-RPC Integration

lpac exposes its JSON-RPC API as a native static library, through the `lpac rpc` CLI commands, and as an optional
[WebAssembly reactor](#webassembly-reactor).

The keywords **MUST**, **MUST NOT**, **REQUIRED**, **SHALL**, **SHALL NOT**, **SHOULD**, **SHOULD NOT**,
**RECOMMENDED**, **NOT RECOMMENDED**, **MAY**, and **OPTIONAL** in this document are to be interpreted as described in
[RFC 2119](https://www.rfc-editor.org/info/rfc2119/).

Starting the JSON-RPC service does not automatically perform eUICC operations; the integrator controls the [eUICC
lifecycle](#euicc-lifecycle).

JSON-RPC entry is the preferred FFI integration interface. Integrators **SHOULD** use it by default and consider
including or linking `euicc/` directly only when JSON-RPC cannot meet their requirements.

## Command line utility

### Discover the API

```bash
lpac rpc discover server > openrpc-server.json
lpac rpc discover client > openrpc-client.json
```

- `server`: methods the host can call on LPAC; LPAC handles these requests.
- `client`: callbacks LPAC can call on the host; the host implements these methods and handles LPAC's requests.
- JSON-RPC is duplex: both host and LPAC can send requests to the other side. The two documents describe each direction
  of this exchange. In `lpac rpc serve`, for example, the host sends API requests to LPAC, while LPAC sends interface
  requests such as `apdu_interface.transmit` back to the host.

The documents are embedded in native builds when schema generation is supported. `rpc.discover` accepts `server` or
`client`, returns an error for unsupported types, and is unavailable in the WebAssembly reactor.

You can view either document in the [OpenRPC Playground](https://playground.open-rpc.org).

### Serve JSON-RPC over standard I/O

```bash
lpac rpc serve
```

`lpac rpc serve` exchanges one JSON-RPC message per line: the host sends requests on standard input and reads responses
on standard output. LPAC can also request host callbacks, such as `apdu_interface.transmit`; the host **MUST** respond
on standard input with the same `id` before LPAC can continue. Notifications have no response. Keep standard output
reserved for JSON-RPC messages.

`lpac rpc serve` only starts the message loop; it does not initialize the eUICC or run operations. The host sends any
required lifecycle and business-operation calls through the API; see [eUICC lifecycle](#euicc-lifecycle).

This example gets the LPAC version and lists available APDU and HTTP drivers:

```console
$ lpac rpc serve
> {"jsonrpc":"2.0","id":1,"method":"rpc.lpac_version"}
{"jsonrpc":"2.0","id":1,"result":"2.3.0.r470.fe991b334191"}
> {"jsonrpc":"2.0","id":2,"method":"euicc.list_apdu_driver"}
{"jsonrpc":"2.0","id":2,"result":["duplex-rpc","pcsc"]}
> {"jsonrpc":"2.0","id":3,"method":"euicc.list_http_driver"}
{"jsonrpc":"2.0","id":3,"result":["duplex-rpc","curl"]}
>
```

For interactive terminal input, `serve` prints `> ` to standard error; redirected or piped input has no prompt.

## eUICC lifecycle

### Power-up sequence

The integrator **MUST** perform these operations in order:

1. `euicc.select_isd_r_applet_id(applet_id)`
2. `euicc.setup_es10x_mss(mss)`
3. `euicc.init()`

### Business sequence

After initialization, business operations **MUST** follow [SGP.22 v2.2.2].

The API does not impose additional ordering restrictions on those operations.

[SGP.22 v2.2.2]: https://www.gsma.com/solutions-and-impact/technologies/esim/wp-content/uploads/2020/06/SGP.22-v2.2.2.pdf

### Power-down sequence

Before shutting down, the integrator **MUST** call `euicc.finalize()`.

## WebAssembly reactor

> [!NOTE]
> **No WASI runtime required.** This is a reactor, not a WASI command; the host needs no WASI support.
> The host **MUST** call the Emscripten export `_initialize` once, then **MUST** call `lpac_rpc_init` to initialize LPAC
> before exchanging JSON-RPC messages using the listed exports and the single imported `lpac_rpc_client` host function.
> The host calls `lpac_rpc_server` to send requests to LPAC, and LPAC calls `lpac_rpc_client` for requests to the host.

Build the JSON-RPC API as a WebAssembly reactor with Emscripten. `CMAKE_BUILD_TYPE` accepts the following
configurations:

- `Debug`: uses `-O0` for debugging.
- `Release`: uses `-O3` for performance.
- `MinSizeRel`: uses `-Oz` for smaller output.

Choose one configuration when configuring the build; this example uses `Release`:

```bash
emcmake cmake -S . -B cmake-build-emscripten -DLPAC_BUILD_RPC_WASM=ON -DBUILD_TESTING=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build cmake-build-emscripten --target lpac-rpc-wasm
```

The resulting module is `lpac-rpc.wasm`. Its interface is:

- **Import:** `env.lpac_rpc_client`. The module has no WASI imports.
- **Host API exports:** `lpac_rpc_init`, `lpac_rpc_server`, `lpac_rpc_alloc`, and `lpac_rpc_free`.
- **Initialization:** The host **MUST** call the Emscripten export `_initialize` once before `lpac_rpc_init`.
- **Memory:** 3 WebAssembly pages (192 KiB equivalent RAM).
- **Server responses:** `lpac_rpc_server` invokes its response callback only for requests, not notifications. The
  response string is valid only during that callback; the host **MUST NOT** use it after the callback returns.
- **Client callback:** The `lpac_rpc_client` import is synchronous. The host **MUST** return `NULL` for notifications;
  otherwise, it **MUST** return a response string allocated with `malloc`.
- **Memory management:** LPAC takes ownership of returned response strings and frees them after parsing. The host
  **MUST** use `free` for allocations it does not return to LPAC.

WebAssembly-specific limitations:

- `euicc.list_apdu_driver`, `euicc.list_http_driver`, `euicc.setup_apdu_driver`, `euicc.setup_http_driver`, and
  `rpc.discover` are unavailable.
- Built-in APDU and HTTP requests use `lpac_rpc_client`.
