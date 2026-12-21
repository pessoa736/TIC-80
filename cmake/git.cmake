################################
# git (libgit2), for the editor's git screen
################################

# On a PC and on Android. The browser has no libgit2; the 3DS, the Switch and
# the bare-metal Pi have no network or file system the way it needs them.
if((WIN32 OR APPLE OR ANDROID OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    AND NOT EMSCRIPTEN AND NOT NINTENDO_3DS AND NOT NINTENDO_SWITCH AND NOT BAREMETALPI)
    set(BUILD_GIT_DEFAULT ON)
else()
    set(BUILD_GIT_DEFAULT OFF)
endif()

option(BUILD_GIT "git in the editor, with libgit2" ${BUILD_GIT_DEFAULT})

# A checkout without these submodules (some CI jobs fetch only the ones they
# need) builds without git rather than failing.
if(BUILD_GIT AND NOT (EXISTS ${CMAKE_SOURCE_DIR}/vendor/libgit2/CMakeLists.txt
    AND (WIN32 OR APPLE OR EXISTS ${CMAKE_SOURCE_DIR}/vendor/mbedtls/framework/CMakeLists.txt)))
    message(WARNING "vendor/libgit2 or vendor/mbedtls is not checked out (git submodule update --init --recursive): building without git")
    set(BUILD_GIT OFF)
endif()

message("BUILD_GIT: ${BUILD_GIT}")

if(BUILD_GIT)

    # The options of libgit2 and mbedTLS are set as plain variables for their
    # directories, and put back after: BUILD_TESTS and BUILD_SHARED_LIBS are
    # names the engine uses too.
    set(GIT_SAVED_BUILD_TESTS ${BUILD_TESTS})
    set(GIT_SAVED_BUILD_SHARED_LIBS ${BUILD_SHARED_LIBS})
    set(GIT_SAVED_MODULE_PATH ${CMAKE_MODULE_PATH})

    # libgit2 asks for CMake 3.5: without these, its option() and
    # set(... CACHE) would drop the values set here
    set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
    set(CMAKE_POLICY_DEFAULT_CMP0126 NEW)
    set(BUILD_SHARED_LIBS OFF)
    set(BUILD_TESTS OFF)
    list(PREPEND CMAKE_MODULE_PATH ${CMAKE_SOURCE_DIR}/cmake/find)

    # HTTPS: the system's on Windows and macOS, mbedTLS in the build elsewhere.
    if(WIN32)
        set(USE_HTTPS WinHTTP)
    elseif(APPLE)
        set(USE_HTTPS SecureTransport)
    else()
        set(USE_HTTPS mbedTLS)
        set(ENABLE_PROGRAMS OFF)
        set(ENABLE_TESTING OFF)
        set(MBEDTLS_FATAL_WARNINGS OFF)
        set(USE_STATIC_MBEDTLS_LIBRARY ON)
        set(USE_SHARED_MBEDTLS_LIBRARY OFF)
        set(GEN_FILES OFF)
        add_subdirectory(${CMAKE_SOURCE_DIR}/vendor/mbedtls ${CMAKE_BINARY_DIR}/mbedtls EXCLUDE_FROM_ALL)
    endif()

    # libgit2 makes CMAKE_C_EXTENSIONS an option, OFF: as a cache entry it
    # would turn off strdup and friends in every target of the engine. A
    # plain variable keeps it inside libgit2's directory.
    set(CMAKE_C_EXTENSIONS OFF)

    set(BUILD_CLI OFF)
    set(BUILD_EXAMPLES OFF)
    set(BUILD_FUZZERS OFF)
    set(USE_SSH OFF)
    set(USE_GSSAPI OFF)
    set(USE_NTLMCLIENT OFF)
    set(USE_BUNDLED_ZLIB OFF)
    set(REGEX_BACKEND builtin)
    set(USE_HTTP_PARSER builtin)
    set(USE_ICONV OFF)
    # nanosecond file times are for working folders, and the carts' repos are
    # bare; libgit2's check for them also fails on some Linux toolchains
    set(USE_NSEC OFF)

    add_subdirectory(${CMAKE_SOURCE_DIR}/vendor/libgit2 ${CMAKE_BINARY_DIR}/libgit2 EXCLUDE_FROM_ALL)

    set(BUILD_TESTS ${GIT_SAVED_BUILD_TESTS})
    set(BUILD_SHARED_LIBS ${GIT_SAVED_BUILD_SHARED_LIBS})
    set(CMAKE_MODULE_PATH ${GIT_SAVED_MODULE_PATH})
    unset(CMAKE_C_EXTENSIONS)
    unset(CMAKE_C_EXTENSIONS CACHE)

    # the library and its headers, as one target for the studio
    add_library(git INTERFACE)
    target_link_libraries(git INTERFACE libgit2package)
    target_include_directories(git INTERFACE ${CMAKE_SOURCE_DIR}/vendor/libgit2/include)
    target_compile_definitions(git INTERFACE TIC_BUILD_WITH_GIT=1)
endif()
