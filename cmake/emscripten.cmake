set(EMSCRIPTEN_CMAKE_CANDIDATES
        "$ENV{EMSDK}/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake"
        "/usr/share/emscripten/cmake/Modules/Platform/Emscripten.cmake"
        "/usr/lib/emscripten/cmake/Modules/Platform/Emscripten.cmake")

find_program(BREW_EXEC brew)
if (BREW_EXEC)
    execute_process(
            COMMAND "${BREW_EXEC}" --prefix emscripten
            OUTPUT_VARIABLE BREW_PREFIX OUTPUT_STRIP_TRAILING_WHITESPACE
            RESULT_VARIABLE BREW_RESULT)
    if (BREW_RESULT EQUAL 0 AND BREW_PREFIX)
        list(APPEND EMSCRIPTEN_CMAKE_CANDIDATES "${BREW_PREFIX}/libexec/cmake/Modules/Platform/Emscripten.cmake")
    endif ()
endif ()

foreach (EMSCRIPTEN_PLATFORM_CMAKE IN LISTS EMSCRIPTEN_CMAKE_CANDIDATES)
    if (EXISTS "${EMSCRIPTEN_PLATFORM_CMAKE}")
        include("${EMSCRIPTEN_PLATFORM_CMAKE}")
        return()
    endif ()
endforeach ()

message(FATAL_ERROR "Unable to find Emscripten.cmake. Set EMSDK or install Emscripten with Homebrew.")
