cmake_minimum_required(VERSION 3.24)

project(herculoids_capture
  VERSION 0.7.0
  DESCRIPTION "Hydra21 Herculoids-Capture — I/Q signal acquisition, lifecycle, limits, persistence, integrity & interoperability"
  LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(HERCULOIDS_BUILD_TESTS "Build unit and acceptance tests" ON)
option(HERCULOIDS_ENABLE_SANITIZERS "Enable AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
option(HERCULOIDS_ENABLE_TSAN "Enable ThreadSanitizer (mutually exclusive with ASan)" OFF)
option(HERCULOIDS_ENABLE_RTLSDR "Enable optional librtlsdr hardware driver support" OFF)
option(HERCULOIDS_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

# Pinned dependency versions
set(HERCULOIDS_NLOHMANN_JSON_VERSION "3.11.3" CACHE STRING "Pinned nlohmann/json version")
set(HERCULOIDS_GTEST_VERSION "1.14.0" CACHE STRING "Pinned GoogleTest version")

include(FetchContent)

find_package(OpenSSL 3.0 REQUIRED)

# nlohmann/json v3.11.3 (header-only)
find_package(nlohmann_json ${HERCULOIDS_NLOHMANN_JSON_VERSION} EXACT QUIET)
if(NOT nlohmann_json_FOUND)
  FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v${HERCULOIDS_NLOHMANN_JSON_VERSION}/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  set(JSON_BuildTests OFF CACHE INTERNAL "")
  set(JSON_Install OFF CACHE INTERNAL "")
  FetchContent_MakeAvailable(nlohmann_json)
endif()

# Core library (no hardware / librtlsdr dependency)
add_library(herculoids_core STATIC
  src/domain/path_security.cpp
  src/domain/sample_format.cpp
  src/domain/session_state.cpp
  src/domain/time_validation.cpp
  src/application/replay_session_service.cpp
  src/application/verify_session_service.cpp
  src/infrastructure/file_iq_sample_source.cpp
  src/infrastructure/sha_hasher.cpp
  src/infrastructure/sigmf_session_repository.cpp
  src/infrastructure/sigmf_session_verifier.cpp
  src/infrastructure/sources/rtlsdr/rtlsdr_driver.cpp
  src/infrastructure/sources/rtlsdr/rtlsdr_sample_source.cpp
  src/infrastructure/system_clock.cpp
  src/presentation/cli_parser.cpp
)

target_include_directories(herculoids_core
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
)

find_package(Threads REQUIRED)

target_link_libraries(herculoids_core
  PUBLIC
    nlohmann_json::nlohmann_json
  PRIVATE
    OpenSSL::Crypto
    Threads::Threads
)

if(HERCULOIDS_ENABLE_RTLSDR)
  find_package(PkgConfig REQUIRED)
  pkg_check_modules(RTLSDR REQUIRED IMPORTED_TARGET librtlsdr)
  target_link_libraries(herculoids_core PRIVATE PkgConfig::RTLSDR)
  target_compile_definitions(herculoids_core PRIVATE HERCULOIDS_WITH_RTLSDR=1)
endif()

function(herculoids_apply_compile_options target_name)
  if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(${target_name} PRIVATE
      -Wall
      -Wextra
      -Wpedantic
      -Wconversion
      -Wsign-conversion
      -Wshadow
    )
    if(HERCULOIDS_WARNINGS_AS_ERRORS)
      target_compile_options(${target_name} PRIVATE -Werror)
    endif()
    if(HERCULOIDS_ENABLE_SANITIZERS AND HERCULOIDS_ENABLE_TSAN)
      message(FATAL_ERROR "HERCULOIDS_ENABLE_SANITIZERS (ASan/UBSan) and HERCULOIDS_ENABLE_TSAN cannot be enabled together.")
    endif()
    if(HERCULOIDS_ENABLE_SANITIZERS)
      target_compile_options(${target_name} PRIVATE -fsanitize=address,undefined -fno-omit-frame-pointer)
      target_link_options(${target_name} PRIVATE -fsanitize=address,undefined)
    elseif(HERCULOIDS_ENABLE_TSAN)
      target_compile_options(${target_name} PRIVATE -fsanitize=thread -fno-omit-frame-pointer)
      target_link_options(${target_name} PRIVATE -fsanitize=thread)
    endif()
  endif()
endfunction()

herculoids_apply_compile_options(herculoids_core)

# CLI executable
add_executable(herculoids-capture
  src/presentation/main.cpp
)

target_link_libraries(herculoids-capture
  PRIVATE
    herculoids_core
)

herculoids_apply_compile_options(herculoids-capture)

# Tests (GoogleTest + CTest)
if(HERCULOIDS_BUILD_TESTS)
  enable_testing()

  find_package(GTest ${HERCULOIDS_GTEST_VERSION} EXACT QUIET)
  if(NOT GTest_FOUND)
    FetchContent_Declare(
      googletest
      URL https://github.com/google/googletest/archive/refs/tags/v${HERCULOIDS_GTEST_VERSION}.tar.gz
      URL_HASH SHA256=8ad598c73ad796e0d8280b082cebd82a630d73e73cd3c70057938a6501bba5d7
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    )
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(googletest)
  endif()

  add_executable(herculoids_unit_tests
    tests/unit/test_sha_hasher.cpp
    tests/unit/test_path_security.cpp
    tests/unit/test_session_state.cpp
    tests/unit/test_file_iq_sample_source.cpp
    tests/unit/test_replay_session_service.cpp
    tests/unit/test_sigmf_session_repository.cpp
    tests/unit/test_sigmf_session_verifier.cpp
    tests/unit/test_cli_parser.cpp
    tests/unit/test_acceptance_hc001.cpp
    tests/unit/test_acceptance_hc002.cpp
    tests/unit/test_acceptance_hc003.cpp
    tests/unit/test_resilience_hc004.cpp
    tests/unit/test_hc006_cf32_time_pointing.cpp
    tests/unit/test_hc007_rtlsdr.cpp
  )

  target_link_libraries(herculoids_unit_tests
    PRIVATE
      herculoids_core
      GTest::gtest_main
  )

  target_compile_definitions(herculoids_unit_tests
    PRIVATE
      HERCULOIDS_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures"
      HERCULOIDS_CLI_BIN="$<TARGET_FILE:herculoids-capture>"
  )

  herculoids_apply_compile_options(herculoids_unit_tests)

  include(GoogleTest)
  gtest_discover_tests(herculoids_unit_tests)
endif()

# Instalação e empacotamento offline (CPack TGZ)
include(GNUInstallDirs)
install(TARGETS herculoids-capture
  RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
install(FILES
  README.md
  CHANGELOG.md
  docs/RELEASE_v0.7.0.md
  docs/CONTRACT_PYTHON_PROVISIONAL.md
  docs/PHYSICAL_HOMOLOGATION_PLAN.md
  DESTINATION ${CMAKE_INSTALL_DOCDIR}
)
install(FILES
  schemas/manifest.capture-v1.schema.json
  schemas/manifest.v0.1.0-provisional.schema.json
  DESTINATION ${CMAKE_INSTALL_DATADIR}/herculoids-capture/schemas
)

set(CPACK_PACKAGE_NAME "herculoids-capture")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_GENERATOR "TGZ")
set(CPACK_SYSTEM_NAME "${CMAKE_SYSTEM_NAME}-${CMAKE_SYSTEM_PROCESSOR}")
set(CPACK_PACKAGE_FILE_NAME "${CPACK_PACKAGE_NAME}-${CPACK_PACKAGE_VERSION}-${CPACK_SYSTEM_NAME}")
include(CPack)
