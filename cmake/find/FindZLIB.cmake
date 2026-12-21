# libgit2 asks for zlib with find_package(ZLIB): the zlib target of
# cmake/zlib.cmake answers, so the engine links one zlib, not two.
set(ZLIB_FOUND TRUE)
set(ZLIB_INCLUDE_DIRS ${THIRDPARTY_DIR}/zlib)
set(ZLIB_INCLUDE_DIR ${THIRDPARTY_DIR}/zlib)
# BUILD_INTERFACE: libgit2 installs an export set, and the engine's zlib is in none
set(ZLIB_LIBRARIES $<BUILD_INTERFACE:zlib>)
set(ZLIB_VERSION_STRING "1.3")
