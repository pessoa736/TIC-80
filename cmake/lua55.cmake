################################
# LUA 5.5
################################

# Lua 5.5 next to the 5.3 every cart runs on. A cart opts in with a
# "-- lua: 5.5" line in its header (script.c); without the line it stays on
# 5.3. The whole runtime is one translation unit with static symbols
# (src/api/lua55.c), so it links next to the 5.3 library without clashing.

option(BUILD_WITH_LUA55 "Lua 5.5 Enabled" ${BUILD_WITH_ALL})
message("BUILD_WITH_LUA55: ${BUILD_WITH_LUA55}")

if(BUILD_WITH_LUA55)

    add_library(lua55 ${TIC_RUNTIME} ${CMAKE_SOURCE_DIR}/src/api/lua55.c)

    if(NOT BUILD_STATIC)
        set_target_properties(lua55 PROPERTIES PREFIX "")
    else()
        target_compile_definitions(lua55 INTERFACE TIC_BUILD_WITH_LUA55)
    endif()

    target_link_libraries(lua55 PRIVATE runtime)

    # BEFORE: the 5.5 headers win over any 5.3 directory a linked target adds.
    target_include_directories(lua55 BEFORE
        PRIVATE
            ${THIRDPARTY_DIR}/lua55
            ${CMAKE_SOURCE_DIR}/include
            ${CMAKE_SOURCE_DIR}/src
            ${CMAKE_SOURCE_DIR}/src/api
    )

    # The runtime is one translation unit already, so link-time optimization
    # adds little; without it, GCC does not repeat at link time the Lua warnings
    # that lua55.c silences for the compile.
    if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_compile_options(lua55 PRIVATE -fno-lto)
    endif()

    # MSVC reports unreachable code and maybe-unset locals in the Lua sources
    # from its optimizer, past the warning(push, 0) of lua55.c.
    if(MSVC)
        target_compile_options(lua55 PRIVATE /wd4702 /wd4701 /wd4703)
    endif()

    if(NINTENDO_3DS)
        target_compile_definitions(lua55 PRIVATE LUA_32BITS)
    endif()

endif()
