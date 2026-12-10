# Developer Manual

## Coding Standard

lpac is written with C99 and compatible with [SGP.22 version 2.2.2](https://www.gsma.com/solutions-and-impact/technologies/esim/wp-content/uploads/2020/06/SGP.22-v2.2.2.pdf).

## How to Compile

### CMake

lpac uses CMake as its build system. Common build steps for all OSs look as follows:

``` bash
# clone this repo in the top-level folder
git clone https://github.com/estkme-group/lpac.git
cd lpac

# configuration (this step can also include options -DOPTION=VALUE)
cmake -B build

# compilation
cmake --build build
```

To run unit tests, run `test` target.

If you want to package lpac in a relocatable directory, please build with `-DSTANDALONE_MODE=ON`,
and then run command below to install files in directory.

```bash
DESTDIR=output cmake --install build
```

The resulting binary can then be found under `build/output/executables` folder.

### Linux

#### Droidian

Same as normal Debian/Ubuntu, however, in order to build the GBinder backends, you will need `libgbinder-dev`, `glib2.0-dev`, and you will have to pass `-DLPAC_WITH_APDU_GBINDER=ON` when invoking `cmake`.

---

### macOS

Install [Homebrew](https://brew.sh/).  
Execute the same commands as you would do in Debian.  

---

### Windows(x86_64)

Windows needs libcurl.dll to run.  
Download libcurl from <https://curl.se/download.html> and place it as `libcurl.dll` aside `lpac.exe`.  

Install prerequisites and run CMake commands.  

#### Build on Linux(MINGW)

Require `build-essential` `cmake` `git` `g++` `libpcsclite-dev` `libcurl4-openssl-dev` `gcc-mingw-w64` `g++-mingw-w64` installed.  

#### Build on Windows(MSYS2)

Require `mingw-w64-x86_64-cmake` `mingw-w64-x86_64-gcc` installed.  

#### Build on Windows(Cygwin)

Require `gcc-core` `gcc-g++` `make` `cmake` `unzip` `wget` installed.  

To run it outside Cygwin shell, you need copy `cygwin1.dll` to the program folder to distribute.  
`cygwin1.dll` is located in `C:\cygwin64\bin\cygwin1.dll` (Default Cygwin installation location)

---

### Windows on ARM

#### Cross compile on Windows/Linux host (arm64, x86_64 and more architecture) with zig

See [aarch64-windows-zig.cmake](../cmake/aarch64-windows-zig.cmake)

#### Cross compile on Linux x86_64 host (GNU toolchain)

See [linux-mingw.cmake](../cmake/linux-mingw.cmake) and select the `lpac-windows-arm64-mingw` configure preset.

#### Build on Native Windows on ARM (MSYS2)

It is possible to build on **WoA devices** with [MSYS2 ARM64 Support](https://www.msys2.org/wiki/arm64/)

You may need to install `mingw-w64-clang-aarch64-cmake`, `mingw-w64-clang-aarch64-clang` and modify `cmake/linux-mingw.cmake` (replace the toolchain).

Download prebuilt curl dll is also needed. Refer to the previous compilation steps.

## JSON-RPC integration

LPAC provides a duplex JSON-RPC 2.0 API: the host can call LPAC methods, and LPAC can call back into the host. Calls
**MUST** be serialized, and integrations **MUST** follow the eUICC lifecycle described in the general [JSON-RPC
integration guide](RPC-INTEGRATION.md). The guide also covers API discovery and serving JSON-RPC over standard I/O with
`lpac rpc serve`.

LPAC can be integrated in three ways:

- Use the command-line utility and standard I/O interface described in the [JSON-RPC integration guide](RPC-INTEGRATION.md).
- Build a native shared library with a C ABI by following the [FFI integration guide](RPC-FFI-INTEGRATION.md).
- Build a standalone WebAssembly reactor by following the [WebAssembly integration guide](RPC-WASM-INTEGATION.md).

## Debug

Please see [debug environment variables](ENVVARS.md)
