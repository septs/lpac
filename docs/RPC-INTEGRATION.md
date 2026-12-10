# JSON-RPC Integration

LPAC provides a duplex JSON-RPC 2.0 API: the host can call LPAC methods, and LPAC can call back into the host.

This guide covers LPAC-specific integration; for protocol details, see the [JSON-RPC Specification].

The keywords **MUST**, **MUST NOT**, **REQUIRED**, **SHALL**, **SHALL NOT**, **SHOULD**, **SHOULD NOT**,
**RECOMMENDED**, **NOT RECOMMENDED**, **MAY**, and **OPTIONAL** in this document are to be interpreted as described in
[RFC 2119].

Starting the JSON-RPC service does not initialize the eUICC or perform operations;
the user controls the [eUICC lifecycle].

LPAC is cacheless for JSON-RPC calls and their results. Users **MUST** implement any required caching, including its
lifetime and invalidation.

Users **MUST** serialize calls into the JSON-RPC API. Calls **MUST NOT** run concurrently or re-enter the API while
another call is in progress; callers **MUST** protect access with a mutex or an equivalent synchronization mechanism.

## Native cFFI library and WebAssembly reactor

For building and using LPAC as a native cFFI library or WebAssembly reactor, see [FFI integration] and
[WebAssembly reactor integration], respectively.

## Command line utility

### Discover the API

```bash
# Discover methods that the host can call on LPAC.
lpac rpc discover server > openrpc-server.json
# Discover callbacks that LPAC can call on the host.
lpac rpc discover client > openrpc-client.json
```

Together, the documents describe both directions of the duplex API. For example, with `lpac rpc serve`, the host sends
API requests to LPAC, and LPAC may call host callbacks such as `apdu_interface.transmit`.

Native builds embed the documents when schema generation is supported. `rpc.discover` accepts `server` or `client`;
other types return an error. View the documents in the [OpenRPC Playground].

### Serve JSON-RPC over standard I/O

```console
$ lpac rpc serve
LPAC JSON-RPC server: read one request per line from stdin; responses are written to stdout.
> {"jsonrpc":"2.0","id":1,"method":"rpc.lpac_version"}
{"jsonrpc":"2.0","id":1,"result":"2.3.0.r470.fe991b334191"}
> {"jsonrpc":"2.0","id":2,"method":"euicc.list_apdu_driver"}
{"jsonrpc":"2.0","id":2,"result":["duplex-rpc","pcsc"]}
> {"jsonrpc":"2.0","id":3,"method":"euicc.list_http_driver"}
{"jsonrpc":"2.0","id":3,"result":["duplex-rpc","curl"]}
>
```

In this example, the host starts the service and sends requests through *stdin*; responses are written to *stdout*. The
requests retrieve the LPAC version and list the available APDU and HTTP drivers.

The service exchanges one JSON-RPC message per line. LPAC can also send requests to host callbacks, such as
`apdu_interface.transmit`; the host **MUST** process each callback and return its response before LPAC can continue.
Keep *stdout* reserved for JSON-RPC messages. The interactive `> ` prompt is written to *stderr* and is not shown when
input is redirected or piped.

`lpac rpc serve` runs only the message loop: it does not initialize the eUICC or perform business operations. The host
**MUST** send the required lifecycle calls before business operations; see [eUICC lifecycle]. The command provides no
access control, so the host **MUST** restrict *stdin* to trusted callers.

## eUICC lifecycle

The host **MUST** complete the power-up sequence before performing business operations.

### Power-up sequence

The user **MUST** perform these operations in order:

1. Call `euicc.setup_es10x_mss(mss)`
2. Call `euicc.select_isd_r_applet_id(applet_id)`
3. Call `euicc.init()`

### Business sequence

After initialization, business operations **MUST** follow [SGP.22 v2.2.2].

The API does not impose additional ordering restrictions on those operations.

### Power-down sequence

Before shutting down, the user **MUST** call `euicc.finalize()`.
Finalization clears the eUICC session state while retaining its configured transport interfaces; the same RPC instance can
start another session by repeating the [power-up sequence].

[FFI integration]: RPC-FFI-INTEGRATION.md
[WebAssembly reactor integration]: RPC-WASM-INTEGATION.md
[eUICC lifecycle]: #euicc-lifecycle
[power-up sequence]: #power-up-sequence
[OpenRPC Playground]: https://playground.open-rpc.org
[JSON-RPC Specification]: https://www.jsonrpc.org/specification
[RFC 2119]: https://www.rfc-editor.org/info/rfc2119/
[SGP.22 v2.2.2]: https://www.gsma.com/solutions-and-impact/technologies/esim/wp-content/uploads/2020/06/SGP.22-v2.2.2.pdf
