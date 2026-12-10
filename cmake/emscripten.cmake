set(EMSCRIPTEN_PLATFORM_CMAKE "$ENV{EMSDK}/upstream/emscripten/cmake/Modules/Platform/Emscripten.cmake")
if(EXISTS "${EMSCRIPTEN_PLATFORM_CMAKE}")
  include("${EMSCRIPTEN_PLATFORM_CMAKE}")
  return()
endif()

find_program(BREW_EXEC brew)
if(BREW_EXEC)
  execute_process(
    COMMAND "${BREW_EXEC}" --prefix emscripten
    OUTPUT_VARIABLE BREW_PREFIX OUTPUT_STRIP_TRAILING_WHITESPACE
    RESULT_VARIABLE BREW_RESULT)
  if(BREW_RESULT EQUAL 0 AND BREW_PREFIX)
    set(EMSCRIPTEN_PLATFORM_CMAKE "${BREW_PREFIX}/libexec/cmake/Modules/Platform/Emscripten.cmake")
    if(EXISTS "${EMSCRIPTEN_PLATFORM_CMAKE}")
      include("${EMSCRIPTEN_PLATFORM_CMAKE}")
      return()
    endif()
  endif()
endif()

message(FATAL_ERROR "Unable to find Emscripten.cmake. Set EMSDK or install Emscripten with Homebrew.")
