# JSON-RPC FFI Integration

The native library exposes LPAC's duplex JSON-RPC API through a C ABI. See [JSON-RPC integration] for protocol details,
available methods, and eUICC lifecycle requirements.

The keywords **MUST**, **MUST NOT**, **REQUIRED**, **SHALL**, **SHALL NOT**, **SHOULD**, **SHOULD NOT**,
**RECOMMENDED**, **NOT RECOMMENDED**, **MAY**, and **OPTIONAL** in this document are to be interpreted as described in
[RFC 2119].

## Build

Build the native shared library with:

```bash
cmake --preset lpac-rpc-cffi
cmake --build --preset lpac-rpc-cffi
cmake --install cmake-build-rpc-cffi --component lpac-rpc-cffi
```

This builds `liblpac-rpc-cffi` with the platform's shared-library suffix and statically links its internal dependencies.
Installation places the library under `cmake-build-rpc-cffi/lib` and `cffi.h` under
`cmake-build-rpc-cffi/include/lpac-rpc`.

## API and memory ownership

- `lpac_version()` returns the version string.
- The host **MUST** call `lpac_rpc_init(callback, userdata)` once before invoking methods. A nonzero return indicates
  failure; the callback handles requests LPAC sends to the host.
- Requests passed to `lpac_rpc_invoke(request)` **MUST** be NUL-terminated JSON-RPC strings. The function returns a
  response string, or `NULL` if initialization, parsing, or serialization fails.
- Strings returned by `lpac_rpc_invoke()` **MUST** be released with `lpac_rpc_free()` and **MUST NOT** be released with
  the host runtime's allocator.
- The callback's JSON-RPC response string **MUST** be allocated with `lpac_rpc_alloc()`. LPAC releases it after
  processing; return `NULL` for notifications or when the callback cannot provide a response.

Declarations **MUST** match the signatures in [`cffi.h`]. The host **MUST** keep the callback and its dependencies alive
until `lpac_rpc_fini()` returns.

## Threading and lifecycle

Calls **MUST** be serialized; do not re-enter the API from the callback. If the eUICC was initialized, call
`euicc.finalize` through the API before `lpac_rpc_fini()`. Call `lpac_rpc_fini()` when finished.

[JSON-RPC integration]: RPC-INTEGRATION.md
[RFC 2119]: https://www.rfc-editor.org/info/rfc2119/
[`cffi.h`]: ../json-rpc/ffi_lib.h