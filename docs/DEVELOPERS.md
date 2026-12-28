# Developer Guide

## Build and test

lpac is written in C99 and uses CMake 3.28 or newer. A C compiler and Git are required. By default, CMake fetches cJSON; to use an installed copy, configure with `-DUSE_SYSTEM_DEPS=ON`.

The PC/SC and cURL backends are enabled by default and require their development libraries on the build platform. Disable either backend with `-DLPAC_WITH_APDU_PCSC=OFF` or `-DLPAC_WITH_HTTP_CURL=OFF` if it is not needed. Other optional backends may require additional platform libraries.

```bash
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```

Tests are enabled by default and require the Criterion test framework. To build without tests, configure with `-DBUILD_TESTING=OFF`.

## Windows cross-compilation

To cross-compile for Windows from Linux, install a MinGW-w64 toolchain and use `cmake/linux-mingw.cmake`. For ARM64:

```bash
cmake -S . -B build-windows -DCMAKE_TOOLCHAIN_FILE=cmake/linux-mingw.cmake -DTOOLCHAIN_PREFIX=aarch64-w64-mingw32 -DBUILD_TESTING=OFF
cmake --build build-windows
```

For other targets, set `TOOLCHAIN_PREFIX` to the corresponding compiler prefix. On Windows, the cURL backend requires `libcurl.dll` at runtime.

## Install

To create a relocatable standalone layout, configure with `-DSTANDALONE_MODE=ON`, then build and install:

```bash
cmake -S . -B build -DSTANDALONE_MODE=ON
cmake --build build
DESTDIR=output cmake --install build
```

## Code and debugging

Keep changes compatible with C99. See [debug environment variables](ENVVARS.md) for runtime diagnostics.
