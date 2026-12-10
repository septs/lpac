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
- `lpac_rpc_invoke(request, request_len, &response, &response_len)` processes a request buffer readable for
  `request_len` bytes. The length excludes an optional NUL terminator, must be nonzero, and **MUST NOT** exceed 16 KiB;
  embedded NUL bytes are rejected. The function returns zero on success and nonzero on failure. On success, the response
  is NUL-terminated and `response_len` excludes that terminator. The output pointers **MUST** refer to separate writable
  objects.
- Responses returned by `lpac_rpc_invoke()` **MUST** be released with `lpac_rpc_free()` and **MUST NOT** be released with
  the host runtime's allocator. If both output pointers are valid, they are cleared on failure.
- The callback receives request bytes and their length, and returns a status plus response bytes and their length. For
  notifications it **MUST** set the response to `NULL` and its length to zero. Otherwise it **MUST** provide the exact
  JSON response bytes in a buffer allocated with `lpac_rpc_alloc()`; the length excludes an optional NUL terminator and
  embedded NUL bytes are not allowed. LPAC releases a non-NULL response after processing it. A nonzero callback status
  indicates failure.

Declarations **MUST** match the signatures in [`cffi.h`]. The host **MUST** keep the callback and its dependencies alive
until `lpac_rpc_fini()` returns.

## Threading and lifecycle

Calls **MUST** be serialized; do not re-enter the API from the callback. Reentrant invoke/init calls fail, and
`lpac_rpc_fini()` is ignored while an invoke is active. If the eUICC was initialized, call `euicc.finalize` through the
API before `lpac_rpc_fini()`. Call `lpac_rpc_fini()` when finished.

[JSON-RPC integration]: RPC-INTEGRATION.md
[RFC 2119]: https://www.rfc-editor.org/info/rfc2119/
[`cffi.h`]: ../json-rpc/ffi_lib.h