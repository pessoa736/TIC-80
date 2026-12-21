# libgit2 asks for mbedTLS with find_package(mbedTLS): cmake/git.cmake builds
# vendor/mbedtls, and this answers with its targets.
set(MBEDTLS_FOUND TRUE)
set(MBEDTLS_INCLUDE_DIR ${CMAKE_SOURCE_DIR}/vendor/mbedtls/include)
# BUILD_INTERFACE: libgit2 installs an export set, and these are in another
set(MBEDTLS_LIBRARIES $<BUILD_INTERFACE:mbedtls> $<BUILD_INTERFACE:mbedx509> $<BUILD_INTERFACE:mbedcrypto>)
