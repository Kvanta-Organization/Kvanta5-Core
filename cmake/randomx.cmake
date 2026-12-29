include_guard(GLOBAL)

add_library(kvanta5_randomx INTERFACE)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
  target_link_options(kvanta5_randomx INTERFACE
    -Wl,-z,noexecstack
  )
endif()

if(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY STREQUAL "ONLY")
  # Release builds use the pinned static depends package.
  find_file(KV5_RANDOMX_LIBRARY
    NAMES librandomx.a
    PATHS ${CMAKE_FIND_ROOT_PATH}
    PATH_SUFFIXES lib
    NO_DEFAULT_PATH
    NO_CMAKE_FIND_ROOT_PATH
    REQUIRED
  )

  find_path(KV5_RANDOMX_INCLUDE_DIR
    NAMES randomx.h
    PATHS ${CMAKE_FIND_ROOT_PATH}
    PATH_SUFFIXES include
    NO_DEFAULT_PATH
    NO_CMAKE_FIND_ROOT_PATH
    REQUIRED
  )

  # Verify that the depends API header matches the vendored header.
  file(SHA256
    "${KV5_RANDOMX_INCLUDE_DIR}/randomx.h"
    randomx_depends_header_hash
  )

  file(SHA256
    "${PROJECT_SOURCE_DIR}/src/crypto/randomx/src/randomx.h"
    randomx_vendored_header_hash
  )

  if(NOT randomx_depends_header_hash STREQUAL randomx_vendored_header_hash)
    message(FATAL_ERROR "RandomX depends header does not match vendored source")
  endif()

  # Locate the consensus configuration used to build the static library.
  find_file(KV5_RANDOMX_CONFIGURATION
    NAMES configuration.h
    PATHS ${CMAKE_FIND_ROOT_PATH}
    PATH_SUFFIXES share/kvanta5/randomx
    NO_DEFAULT_PATH
    NO_CMAKE_FIND_ROOT_PATH
    REQUIRED
  )

  # Verify that the depends consensus configuration matches
  # the vendored configuration, including Kvanta5's unique salt.
  file(SHA256
    "${KV5_RANDOMX_CONFIGURATION}"
    randomx_depends_config_hash
  )

  file(SHA256
    "${PROJECT_SOURCE_DIR}/src/crypto/randomx/src/configuration.h"
    randomx_vendored_config_hash
  )

  if(NOT randomx_depends_config_hash STREQUAL randomx_vendored_config_hash)
    message(FATAL_ERROR "RandomX consensus configuration mismatch")
  endif()

  target_include_directories(kvanta5_randomx INTERFACE
    "${KV5_RANDOMX_INCLUDE_DIR}"
  )

  target_link_libraries(kvanta5_randomx INTERFACE
    "${KV5_RANDOMX_LIBRARY}"
  )

  message(STATUS "RandomX static library: ${KV5_RANDOMX_LIBRARY}")
  message(STATUS "RandomX consensus configuration verified: ${randomx_depends_config_hash}")

else()
  # Preserve builds performed without the depends toolchain.
  function(kv5_build_vendored_randomx)
    set(BUILD_SHARED_LIBS OFF)
    set(ARCH default)

    add_subdirectory(
      "${PROJECT_SOURCE_DIR}/src/crypto/randomx"
      "${PROJECT_BINARY_DIR}/randomx"
      EXCLUDE_FROM_ALL
    )
  endfunction()

  kv5_build_vendored_randomx()

  target_include_directories(kvanta5_randomx INTERFACE
    "${PROJECT_SOURCE_DIR}/src/crypto/randomx/src"
  )

  target_link_libraries(kvanta5_randomx INTERFACE randomx)
endif()
