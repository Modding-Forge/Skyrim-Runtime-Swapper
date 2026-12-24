cmake_minimum_required(VERSION 3.25)

project(SkyrimRuntimeSwapper VERSION 1.4.3 LANGUAGES C CXX)

option(SKYRIM_RUNTIME_BUILD_FUZZER
  "Build the Linux libFuzzer target for the handle-bound HDiffPatch adapter" OFF)

set(SKYRIM_RUNTIME_RELEASE_VERSION "1.4.3")
if(SKYRIM_RUNTIME_RELEASE_VERSION MATCHES "-")
  set(SKYRIM_RUNTIME_VERSION_FLAGS "VS_FF_PRERELEASE")
else()
  set(SKYRIM_RUNTIME_VERSION_FLAGS "0x0L")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(MSVC)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

function(srs_harden_compile TARGET)
  if(MSVC)
    target_compile_options(${TARGET} PRIVATE /guard:cf)
  else()
    target_compile_options(${TARGET} PRIVATE
      -fstack-protector-strong
      $<$<CONFIG:Release,RelWithDebInfo>:-D_FORTIFY_SOURCE=2>)
  endif()
endfunction()

function(srs_harden_binary TARGET)
  srs_harden_compile(${TARGET})
  if(MSVC)
    target_link_options(${TARGET} PRIVATE
      /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /guard:cf)
  else()
    target_compile_options(${TARGET} PRIVATE -fPIE)
    target_link_options(${TARGET} PRIVATE -pie -Wl,-z,relro,-z,now)
  endif()
endfunction()

set(SKYRIM_RUNTIME_PATCH_MANIFEST "" CACHE FILEPATH "Verified patch manifest to embed in this build")
set(SKYRIM_RUNTIME_BUILD_PROFILE "" CACHE STRING "Runtime package profile: bobw, boaw, or boaw-clean")
if(NOT SKYRIM_RUNTIME_PATCH_MANIFEST OR NOT EXISTS "${SKYRIM_RUNTIME_PATCH_MANIFEST}")
  message(FATAL_ERROR "SKYRIM_RUNTIME_PATCH_MANIFEST must point to a generated and verified manifest.json")
endif()
if(NOT SKYRIM_RUNTIME_BUILD_PROFILE MATCHES "^(bobw|boaw|boaw-clean)$")
  message(FATAL_ERROR "SKYRIM_RUNTIME_BUILD_PROFILE must be bobw, boaw, or boaw-clean")
endif()

file(READ "${SKYRIM_RUNTIME_PATCH_MANIFEST}" PATCH_MANIFEST_JSON)
string(JSON SOURCE_VERSION GET "${PATCH_MANIFEST_JSON}" sourceVersion)
string(JSON TARGET_VERSION GET "${PATCH_MANIFEST_JSON}" targetVersion)
string(JSON PATCH_FORMAT GET "${PATCH_MANIFEST_JSON}" format)
string(JSON PATCH_ALGORITHM GET "${PATCH_MANIFEST_JSON}" algorithm)
string(JSON HDIFFPATCH_VERSION GET "${PATCH_MANIFEST_JSON}" hdiffPatchVersion)
string(JSON CATALOG_VARIANT GET "${PATCH_MANIFEST_JSON}" variant)
if(SKYRIM_RUNTIME_BUILD_PROFILE STREQUAL "boaw-clean")
  if(NOT CATALOG_VARIANT STREQUAL "boaw-clean")
    message(FATAL_ERROR "BoAW-Clean requires its dedicated cleaned catalog")
  endif()
elseif(CATALOG_VARIANT STREQUAL "boaw-clean")
  message(FATAL_ERROR "A cleaned catalog must not be packaged as normal BoAW/BoBW")
endif()
if(NOT PATCH_FORMAT EQUAL 3)
  message(FATAL_ERROR "Patch manifest format 3 is required")
endif()
if(NOT PATCH_ALGORITHM STREQUAL "hdiffpatch-hdiffw26-zstd")
  message(FATAL_ERROR "Unsupported patch algorithm: ${PATCH_ALGORITHM}")
endif()
if(NOT HDIFFPATCH_VERSION STREQUAL "5.1.3")
  message(FATAL_ERROR "The native patch library requires HDiffPatch 5.1.3 assets")
endif()
if(NOT SOURCE_VERSION STREQUAL "1.7.104" OR
   NOT TARGET_VERSION MATCHES "^(1\.6\.640|1\.6\.1170|1\.5\.97)$")
  message(FATAL_ERROR "Only Skyrim 1.7.104 <-> 1.6.640/1.6.1170/1.5.97 is currently supported")
endif()

include(cmake/runtime_profiles.cmake)
runtime_profile_files("${SKYRIM_RUNTIME_BUILD_PROFILE}" "${TARGET_VERSION}" PROFILE_FILES)

function(split_runtime_version VERSION PREFIX)
  string(REPLACE "." ";" PARTS "${VERSION}")
  list(LENGTH PARTS PART_COUNT)
  if(PART_COUNT LESS 3 OR PART_COUNT GREATER 4)
    message(FATAL_ERROR "Invalid runtime version in manifest: ${VERSION}")
  endif()
  list(GET PARTS 0 ${PREFIX}_MAJOR)
  list(GET PARTS 1 ${PREFIX}_MINOR)
  list(GET PARTS 2 ${PREFIX}_PATCH)
  if(PART_COUNT EQUAL 4)
    list(GET PARTS 3 ${PREFIX}_REVISION)
  else()
    set(${PREFIX}_REVISION 0)
  endif()
  foreach(PART MAJOR MINOR PATCH REVISION)
    set(${PREFIX}_${PART} "${${PREFIX}_${PART}}" PARENT_SCOPE)
  endforeach()
endfunction()

split_runtime_version("${SOURCE_VERSION}" SOURCE)
split_runtime_version("${TARGET_VERSION}" TARGET)

string(JSON PATCH_FILE_COUNT LENGTH "${PATCH_MANIFEST_JSON}" files)
if(PATCH_FILE_COUNT LESS 1)
  message(FATAL_ERROR "At least one patch file is required")
endif()
math(EXPR PATCH_FILE_LAST "${PATCH_FILE_COUNT} - 1")
set(PATCH_PLAN_ENTRIES "")
set(SELECTED_PATCH_FILES "")
foreach(INDEX RANGE 0 ${PATCH_FILE_LAST})
  string(JSON RELATIVE_FILE GET "${PATCH_MANIFEST_JSON}" files ${INDEX} path)
  if(NOT RELATIVE_FILE IN_LIST PROFILE_FILES)
    continue()
  endif()
  string(JSON SOURCE_PRESENT GET "${PATCH_MANIFEST_JSON}" files ${INDEX} sourcePresent)
  string(JSON TARGET_PRESENT GET "${PATCH_MANIFEST_JSON}" files ${INDEX} targetPresent)
  string(JSON OPTIONAL_IF_MISSING ERROR_VARIABLE OPTIONAL_ERROR
    GET "${PATCH_MANIFEST_JSON}" files ${INDEX} optionalIfMissing)
  set(OPTIONAL_CPP false)
  if(NOT OPTIONAL_ERROR AND OPTIONAL_IF_MISSING)
    if(NOT SKYRIM_RUNTIME_BUILD_PROFILE STREQUAL "boaw-clean" OR
       NOT RELATIVE_FILE STREQUAL "Data/ccvsvsse004-beafarmer.esl" OR NOT SOURCE_PRESENT)
      message(FATAL_ERROR "Unsupported optional runtime entry: ${RELATIVE_FILE}")
    endif()
    set(OPTIONAL_CPP true)
  endif()
  if(NOT TARGET_PRESENT)
    message(FATAL_ERROR "Profile targets must contain every managed file: ${RELATIVE_FILE}")
  endif()
  string(JSON SOURCE_SHA256 GET "${PATCH_MANIFEST_JSON}" files ${INDEX} sourceSha256)
  string(JSON TARGET_SHA256 GET "${PATCH_MANIFEST_JSON}" files ${INDEX} targetSha256)
  string(JSON SOURCE_SIZE GET "${PATCH_MANIFEST_JSON}" files ${INDEX} sourceSize)
  string(JSON TARGET_SIZE GET "${PATCH_MANIFEST_JSON}" files ${INDEX} targetSize)
  string(JSON FORWARD_PATCH GET "${PATCH_MANIFEST_JSON}" files ${INDEX} forwardPatch)
  string(JSON REVERSE_PATCH GET "${PATCH_MANIFEST_JSON}" files ${INDEX} reversePatch)
  string(JSON FORWARD_PATCH_SHA256 GET "${PATCH_MANIFEST_JSON}" files ${INDEX} forwardPatchSha256)
  string(JSON REVERSE_PATCH_SHA256 GET "${PATCH_MANIFEST_JSON}" files ${INDEX} reversePatchSha256)
  string(TOLOWER "${SOURCE_SHA256}" SOURCE_SHA256)
  string(TOLOWER "${TARGET_SHA256}" TARGET_SHA256)
  string(REPLACE "\\" "/" RELATIVE_FILE "${RELATIVE_FILE}")
  string(REPLACE "\\" "/" FORWARD_PATCH_CPP "${FORWARD_PATCH}")
  string(REPLACE "\\" "/" REVERSE_PATCH_CPP "${REVERSE_PATCH}")
  if(SOURCE_PRESENT)
    set(SOURCE_PRESENT_CPP true)
  else()
    set(SOURCE_PRESENT_CPP false)
  endif()
  if(TARGET_PRESENT)
    set(TARGET_PRESENT_CPP true)
  else()
    set(TARGET_PRESENT_CPP false)
  endif()
  string(APPEND PATCH_PLAN_ENTRIES
    "    PatchPlanEntry{\"${RELATIVE_FILE}\", ${SOURCE_PRESENT_CPP}, ${TARGET_PRESENT_CPP}, \"${SOURCE_SHA256}\", \"${TARGET_SHA256}\", ${SOURCE_SIZE}ULL, ${TARGET_SIZE}ULL, \"${FORWARD_PATCH_CPP}\", \"${REVERSE_PATCH_CPP}\", \"${FORWARD_PATCH_SHA256}\", \"${REVERSE_PATCH_SHA256}\", ${OPTIONAL_CPP}},\n")
  list(APPEND SELECTED_PATCH_FILES "${FORWARD_PATCH}" "${REVERSE_PATCH}")
endforeach()

foreach(REQUIRED_FILE IN LISTS PROFILE_FILES)
  string(REPLACE "\\" "/" REQUIRED_FILE_CPP "${REQUIRED_FILE}")
  string(FIND "${PATCH_PLAN_ENTRIES}" "\"${REQUIRED_FILE_CPP}\"" REQUIRED_FILE_POSITION)
  if(REQUIRED_FILE_POSITION EQUAL -1)
    message(FATAL_ERROR "The asset catalog does not contain required ${SKYRIM_RUNTIME_BUILD_PROFILE} file: ${REQUIRED_FILE}")
  endif()
endforeach()
list(LENGTH PROFILE_FILES PROFILE_FILE_COUNT)

include(cmake/legacy_storage_plan.cmake)
generate_legacy_storage_plan_entries(LEGACY_STORAGE_PLAN_ENTRIES)

set(GENERATED_INCLUDE "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(MAKE_DIRECTORY "${GENERATED_INCLUDE}/runtime_swapper")
string(SHA256 SKYRIM_RUNTIME_PATCH_PLAN_HASH
  "${PATCH_MANIFEST_JSON};${SKYRIM_RUNTIME_BUILD_PROFILE}")
configure_file(cmake/runtime_version.hpp.in "${GENERATED_INCLUDE}/runtime_swapper/runtime_version.hpp" @ONLY)
configure_file(cmake/patch_plan.hpp.in "${GENERATED_INCLUDE}/runtime_swapper/patch_plan.hpp" @ONLY)
configure_file(cmake/legacy_storage_plan.hpp.in
  "${GENERATED_INCLUDE}/runtime_swapper/legacy_storage_plan.hpp" @ONLY)
configure_file(cmake/release_version.hpp.in
  "${GENERATED_INCLUDE}/runtime_swapper/release_version.hpp" @ONLY)

set(SKYRIM_RUNTIME_POSIX_SIDECAR "" CACHE FILEPATH
  "Prebuilt native ELF sidecar whose SHA-256 is embedded in the Windows helper")
set(SKYRIM_RUNTIME_POSIX_SIDECAR_SHA256 "")
if(SKYRIM_RUNTIME_POSIX_SIDECAR)
  if(NOT EXISTS "${SKYRIM_RUNTIME_POSIX_SIDECAR}")
    message(FATAL_ERROR "SKYRIM_RUNTIME_POSIX_SIDECAR does not exist")
  endif()
  file(SHA256 "${SKYRIM_RUNTIME_POSIX_SIDECAR}"
    SKYRIM_RUNTIME_POSIX_SIDECAR_SHA256)
endif()
configure_file(cmake/posix_sidecar_hash.hpp.in
  "${GENERATED_INCLUDE}/runtime_swapper/posix_sidecar_hash.hpp" @ONLY)

function(add_windows_version_resource TARGET_NAME BINARY_NAME DESCRIPTION INTERNAL_NAME FILE_TYPE)
  set(BINARY_FILENAME "${BINARY_NAME}")
  set(BINARY_DESCRIPTION "${DESCRIPTION}")
  set(BINARY_INTERNAL_NAME "${INTERNAL_NAME}")
  set(BINARY_FILE_TYPE "${FILE_TYPE}")
  set(RESOURCE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/resources")
  file(MAKE_DIRECTORY "${RESOURCE_DIRECTORY}")
  set(RESOURCE_FILE "${RESOURCE_DIRECTORY}/${TARGET_NAME}_version.rc")
  configure_file(cmake/windows_version.rc.in "${RESOURCE_FILE}" @ONLY)
  target_sources(${TARGET_NAME} PRIVATE "${RESOURCE_FILE}")
endfunction()

set(HDIFFPATCH5_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/third_party/HDiffPatch5")
set(HDIFFPATCH_ROOT "${HDIFFPATCH5_ROOT}/HDiffPatch")
if(NOT EXISTS "${HDIFFPATCH_ROOT}/libHDiffPatch/HPatch/patch.c" OR
   NOT EXISTS "${HDIFFPATCH5_ROOT}/zstd/lib/zstd.h" OR
   NOT EXISTS "${HDIFFPATCH5_ROOT}/xxHash/xxh3.h")
  message(FATAL_ERROR
    "HDiffPatch5 is missing. Initialize third_party/HDiffPatch5 recursively before building")
endif()

set(HDIFFPATCH_WINDOW_DIFF 1)

add_library(hdiffpatch_native STATIC
  src/core/native_hpatch_adapter.c
  "${HDIFFPATCH_ROOT}/file_for_patch.c"
  "${HDIFFPATCH_ROOT}/libHDiffPatch/HPatch/patch.c"
  "${HDIFFPATCH_ROOT}/libHDiffPatch/HDiff/private_diff/limit_mem_diff/adler_roll.c"
  "${HDIFFPATCH_ROOT}/libHDiffPatch/HPatch/hpatch_mt/_hcache_old_mt.c"
  "${HDIFFPATCH_ROOT}/libHDiffPatch/HPatch/hpatch_mt/_hcache_window_old_mt.c"
  "${HDIFFPATCH_ROOT}/libHDiffPatch/HPatch/hpatch_mt/_hinput_mt.c"
  "${HDIFFPATCH_ROOT}/libHDiffPatch/HPatch/hpatch_mt/_houtput_mt.c"
  "${HDIFFPATCH_ROOT}/libHDiffPatch/HPatch/hpatch_mt/_hpatch_mt.c"
  "${HDIFFPATCH_ROOT}/libHDiffPatch/HPatch/hpatch_mt/hpatch_mt.c"
  "${HDIFFPATCH_ROOT}/libParallel/parallel_import_c.c"
  "${HDIFFPATCH5_ROOT}/zstd/lib/common/debug.c"
  "${HDIFFPATCH5_ROOT}/zstd/lib/common/entropy_common.c"
  "${HDIFFPATCH5_ROOT}/zstd/lib/common/error_private.c"
  "${HDIFFPATCH5_ROOT}/zstd/lib/common/fse_decompress.c"
  "${HDIFFPATCH5_ROOT}/zstd/lib/common/xxhash.c"
  "${HDIFFPATCH5_ROOT}/zstd/lib/common/zstd_common.c"
  "${HDIFFPATCH5_ROOT}/zstd/lib/decompress/huf_decompress.c"
  "${HDIFFPATCH5_ROOT}/zstd/lib/decompress/zstd_ddict.c"
  "${HDIFFPATCH5_ROOT}/zstd/lib/decompress/zstd_decompress.c"
  "${HDIFFPATCH5_ROOT}/zstd/lib/decompress/zstd_decompress_block.c"
)
target_include_directories(hdiffpatch_native PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/src/include"
  "${HDIFFPATCH_ROOT}"
  "${HDIFFPATCH5_ROOT}/zstd/lib"
  "${HDIFFPATCH5_ROOT}/zstd/lib/common"
  "${HDIFFPATCH5_ROOT}/zstd/lib/decompress"
  "${HDIFFPATCH5_ROOT}/xxHash"
)
target_compile_definitions(hdiffpatch_native PRIVATE
  _CRT_SECURE_NO_WARNINGS
  _IS_NEED_MAIN=0
  _IS_NEED_CMDLINE=0
  _IS_NEED_PRINT_LOG=0
  _IS_NEED_PRINT_PROGRESS=0
  _IS_NEED_DIR_DIFF_PATCH=0
  _IS_NEED_WINDOW_DIFF=${HDIFFPATCH_WINDOW_DIFF}
  _IS_NEED_BSDIFF=0
  _IS_NEED_VCDIFF=0
  _IS_NEED_SFX=0
  _IS_NEED_DEFAULT_CompressPlugin=0
  _IS_NEED_DEFAULT_ChecksumPlugin=0
  _CompressPlugin_zstd
  _ChecksumPlugin_xxh128
)
if(NOT WIN32)
  target_compile_definitions(hdiffpatch_native PRIVATE
    _GNU_SOURCE
    _FILE_OFFSET_BITS=64
    ZSTD_DISABLE_ASM)
endif()
if(MSVC)
  set_target_properties(hdiffpatch_native PROPERTIES VS_GLOBAL_WarningLevel TurnOffAllWarnings)
endif()

if(WIN32)
  set(RUNTIME_SWAPPER_PLATFORM_SOURCES
    src/core/sha256.cpp
    src/core/windows_transaction_backend.cpp
    src/core/windows_file_diagnostics.cpp
    src/core/windows_storage_probe.cpp
    src/core/windows_private_directory.cpp
    src/core/windows_storage_access.cpp
  )
else()
  set(RUNTIME_SWAPPER_PLATFORM_SOURCES
    src/core/posix_sha256.cpp
    src/core/posix_transaction_backend.cpp
    src/core/posix_storage_probe.cpp
  )
endif()

add_library(runtime_swapper_core STATIC
  src/core/downgrade.cpp
  src/core/file_identity.cpp
  src/core/file_operations.cpp
  src/core/fault_injection.cpp
  src/core/hdiff_patch.cpp
  src/core/legacy_storage_cleanup.cpp
  src/core/source_recovery.cpp
  src/core/source_recovery_cleanup.cpp
  src/core/path_presentation.cpp
  src/core/persistent_runtime.cpp
  src/core/progress.cpp
  src/core/prepared_storage.cpp
  src/core/recovery_vault.cpp
  src/core/recovery_lifecycle.cpp
  src/core/restore.cpp
  src/core/runtime_backup.cpp
  src/core/runtime_layout.cpp
  src/core/runtime_transaction_support.cpp
  src/core/runtime_activation.cpp
  src/core/runtime_transform.cpp
  src/core/storage_probe_common.cpp
  src/core/storage_probe.cpp
  src/core/storage_classification.cpp
  src/core/storage_entry_policy.cpp
  src/core/transaction_workspace.cpp
  src/core/transaction_journal.cpp
  src/core/vault_store.cpp
  ${RUNTIME_SWAPPER_PLATFORM_SOURCES}
)

target_include_directories(runtime_swapper_core BEFORE
  PUBLIC "${GENERATED_INCLUDE}" src/include
  PRIVATE src/core
)
srs_harden_compile(runtime_swapper_core)
if(WIN32)
  target_compile_definitions(runtime_swapper_core PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(runtime_swapper_core PUBLIC bcrypt PRIVATE
    hdiffpatch_native shell32 advapi32 rstrtmgr)
else()
  target_compile_definitions(runtime_swapper_core PRIVATE _FILE_OFFSET_BITS=64)
  target_link_libraries(runtime_swapper_core PRIVATE hdiffpatch_native)
endif()

include(CTest)

if(BUILD_TESTING)
  add_executable(storage_policy_tests src/tests/storage_policy_tests.cpp)
  target_include_directories(storage_policy_tests PRIVATE src/core)
  target_link_libraries(storage_policy_tests PRIVATE runtime_swapper_core)
  srs_harden_compile(storage_policy_tests)
  add_test(NAME storage_policy_tests COMMAND storage_policy_tests)

  add_executable(storage_probe_tests src/tests/storage_probe_tests.cpp)
  target_include_directories(storage_probe_tests PRIVATE src/core)
  target_link_libraries(storage_probe_tests PRIVATE runtime_swapper_core)
  srs_harden_compile(storage_probe_tests)
  add_test(NAME storage_probe_tests COMMAND storage_probe_tests)
  foreach(TEST_TARGET storage_policy_tests storage_probe_tests)
    if(MSVC)
      target_compile_options(${TEST_TARGET} PRIVATE /W4 /permissive- /EHsc /utf-8)
    else()
      target_compile_options(${TEST_TARGET} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    endif()
  endforeach()

  add_executable(storage_restore_tests
    src/tests/storage_restore_tests.cpp
    src/app/storage_restore.cpp
    src/core/recovery_lifecycle.cpp)
  target_include_directories(storage_restore_tests PRIVATE src/app src/include)
  if(MSVC)
    target_compile_options(storage_restore_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  else()
    target_compile_options(storage_restore_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  endif()
  add_test(NAME storage_restore_tests COMMAND storage_restore_tests)

  add_executable(target_pass_through_tests
    src/tests/target_pass_through_tests.cpp
    src/app/storage_operations.cpp
    src/core/recovery_lifecycle.cpp)
  target_include_directories(target_pass_through_tests BEFORE PRIVATE
    "${GENERATED_INCLUDE}" src/include src/app src/core)
  if(MSVC)
    target_compile_options(target_pass_through_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  else()
    target_compile_options(target_pass_through_tests PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  endif()
  add_test(NAME target_pass_through_tests COMMAND target_pass_through_tests)
  # Real-depot regression probe; never included in release packages.
  if(SKYRIM_RUNTIME_BUILD_PROFILE STREQUAL "boaw-clean")
    add_executable(optional_recovery_probe src/tests/optional_recovery_probe.cpp)
    target_include_directories(optional_recovery_probe PRIVATE src/core)
    target_link_libraries(optional_recovery_probe PRIVATE runtime_swapper_core)
  endif()

  add_executable(recovery_selection_tests src/tests/recovery_selection_tests.cpp)
  add_executable(source_recovery_tests src/tests/source_recovery_tests.cpp)
  add_executable(source_recovery_probe src/tests/source_recovery_probe.cpp)
  target_include_directories(source_recovery_probe PRIVATE src/core)
  target_link_libraries(source_recovery_probe PRIVATE runtime_swapper_core)
  target_include_directories(source_recovery_tests PRIVATE src/core)
  target_link_libraries(source_recovery_tests PRIVATE runtime_swapper_core)
  srs_harden_compile(source_recovery_tests)
  add_test(NAME source_recovery_tests COMMAND source_recovery_tests)
  target_include_directories(recovery_selection_tests PRIVATE src/core)
  target_link_libraries(recovery_selection_tests PRIVATE runtime_swapper_core)
  srs_harden_compile(recovery_selection_tests)
  add_test(NAME recovery_selection_tests COMMAND recovery_selection_tests)

  add_executable(progress_tests src/tests/progress_tests.cpp)
  target_include_directories(progress_tests BEFORE PRIVATE
    "${GENERATED_INCLUDE}" src/include)
  target_link_libraries(progress_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(progress_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  else()
    target_compile_options(progress_tests PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  endif()
  add_test(NAME progress_tests COMMAND progress_tests)

  add_executable(prepared_storage_tests src/tests/prepared_storage_tests.cpp)
  target_include_directories(prepared_storage_tests BEFORE PRIVATE
    "${GENERATED_INCLUDE}" src/include src/core src/tests)
  target_link_libraries(prepared_storage_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(prepared_storage_tests PRIVATE
      /W4 /permissive- /EHsc /utf-8)
  else()
    target_compile_options(prepared_storage_tests PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  endif()
  add_test(NAME prepared_storage_tests COMMAND prepared_storage_tests)

  add_executable(runtime_layout_tests src/tests/runtime_layout_tests.cpp)
  target_include_directories(runtime_layout_tests BEFORE PRIVATE
    "${GENERATED_INCLUDE}" src/include)
  target_link_libraries(runtime_layout_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(runtime_layout_tests PRIVATE
      /W4 /permissive- /EHsc /utf-8)
  else()
    target_compile_options(runtime_layout_tests PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  endif()
  add_test(NAME runtime_layout_tests COMMAND runtime_layout_tests)

  add_executable(legacy_storage_cleanup_tests
    src/tests/legacy_storage_cleanup_tests.cpp)
  target_include_directories(legacy_storage_cleanup_tests BEFORE PRIVATE
    "${GENERATED_INCLUDE}" src/include src/core)
  target_link_libraries(legacy_storage_cleanup_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(legacy_storage_cleanup_tests PRIVATE
      /W4 /permissive- /EHsc /utf-8)
  else()
    target_compile_options(legacy_storage_cleanup_tests PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  endif()
  add_test(NAME legacy_storage_cleanup_tests
    COMMAND legacy_storage_cleanup_tests)
endif()

add_executable(storage_backend_probe src/tools/storage_backend_probe.cpp)
target_include_directories(storage_backend_probe PRIVATE src/include)
target_link_libraries(storage_backend_probe PRIVATE runtime_swapper_core)
if(MSVC)
  target_compile_options(storage_backend_probe PRIVATE /W4 /permissive- /EHsc /utf-8)
else()
  target_compile_options(storage_backend_probe PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
endif()

if(WIN32)
add_library(version_proxy SHARED
  src/proxy/bootstrap.cpp
  src/core/file_identity.cpp
  src/proxy/version_proxy.cpp
  src/proxy/version_proxy.def
)
target_include_directories(version_proxy PRIVATE src/include src/proxy)
target_compile_definitions(version_proxy PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
set_target_properties(version_proxy PROPERTIES OUTPUT_NAME version PREFIX "")
srs_harden_compile(version_proxy)
target_link_options(version_proxy PRIVATE
  /DYNAMICBASE /HIGHENTROPYVA /NXCOMPAT /guard:cf)
add_windows_version_resource(version_proxy "version.dll"
  "Skyrim Runtime Swapper Version API Proxy" "version" "VFT_DLL")

add_executable(runtime_swapper_helper WIN32
  src/main.cpp
  src/app/application.cpp
  src/app/command_line.cpp
  src/app/content_catalog.cpp
  src/app/content_catalog_location_windows.cpp
  src/app/creation_club.cpp
  src/app/creation_club_inventory.cpp
  src/app/diagnostic_log_store.cpp
  src/app/diagnostic_run.cpp
  src/app/diagnostics.cpp
  src/app/fixed_runtime.cpp
  src/app/manual_gui.cpp
  src/app/path_display.cpp
  src/app/persistent_dialog.cpp
  src/app/progress_console.cpp
  src/app/runtime_version_reader.cpp
  src/app/session.cpp
  src/app/storage_access_repair.cpp
  src/app/storage_operations.cpp
  src/app/source_recovery.cpp
  src/app/storage_restore.cpp
  src/app/wine_sidecar.cpp
  src/app/wine_sidecar_protocol.cpp
)
target_include_directories(runtime_swapper_helper BEFORE PRIVATE
  "${GENERATED_INCLUDE}"
  src/include
  src/app
  src/core
)
target_compile_definitions(runtime_swapper_helper PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(runtime_swapper_helper PRIVATE runtime_swapper_core version shell32 comctl32 ole32)
set_target_properties(runtime_swapper_helper PROPERTIES OUTPUT_NAME SkyrimRuntimeSwapper)
srs_harden_binary(runtime_swapper_helper)
add_windows_version_resource(runtime_swapper_helper "SkyrimRuntimeSwapper.exe"
  "Skyrim Runtime Swapper" "SkyrimRuntimeSwapper" "VFT_APP")
if(SKYRIM_RUNTIME_POSIX_SIDECAR)
  add_custom_command(TARGET runtime_swapper_helper POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
      "${SKYRIM_RUNTIME_POSIX_SIDECAR}"
      "$<TARGET_FILE_DIR:runtime_swapper_helper>/SkyrimRuntimeSwapper.Native")
endif()

add_executable(patch_validator src/tools/patch_validator.cpp)
target_include_directories(patch_validator BEFORE PRIVATE "${GENERATED_INCLUDE}" src/include)
target_compile_definitions(patch_validator PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_link_libraries(patch_validator PRIVATE runtime_swapper_core shell32)
set_target_properties(patch_validator PROPERTIES OUTPUT_NAME SkyrimRuntimePatchValidator)
srs_harden_binary(patch_validator)
add_windows_version_resource(patch_validator "SkyrimRuntimePatchValidator.exe"
  "Skyrim Runtime Swapper Patch Validator" "SkyrimRuntimePatchValidator" "VFT_APP")

if(MSVC)
  foreach(target runtime_swapper_core version_proxy runtime_swapper_helper patch_validator)
    target_compile_options(${target} PRIVATE /W4 /permissive- /EHsc /utf-8 /FS)
  endforeach()
  # Profile-generated constexpr branches intentionally compile Creation Club support
  # out of products that do not need it.
  target_compile_options(runtime_swapper_helper PRIVATE /wd4702)
endif()

if(BUILD_TESTING)
  add_executable(runtime_version_tests src/tests/runtime_version_tests.cpp)
  add_executable(windows_file_diagnostics_tests src/tests/windows_file_diagnostics_tests.cpp)
  target_include_directories(windows_file_diagnostics_tests PRIVATE src/core src/tests)
  target_link_libraries(windows_file_diagnostics_tests PRIVATE runtime_swapper_core)
  target_compile_definitions(windows_file_diagnostics_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_compile_options(windows_file_diagnostics_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  add_test(NAME windows_file_diagnostics_tests COMMAND windows_file_diagnostics_tests)
  add_executable(windows_private_directory_tests src/tests/windows_private_directory_tests.cpp)
  target_include_directories(windows_private_directory_tests PRIVATE src/core src/tests)
  target_link_libraries(windows_private_directory_tests PRIVATE runtime_swapper_core)
  target_compile_options(windows_private_directory_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  add_test(NAME windows_private_directory_tests COMMAND windows_private_directory_tests)
  add_executable(windows_filesystem_compatibility_tests
    src/tests/windows_filesystem_compatibility_tests.cpp)
  target_include_directories(windows_filesystem_compatibility_tests PRIVATE
    src/core src/tests)
  target_link_libraries(windows_filesystem_compatibility_tests PRIVATE runtime_swapper_core)
  target_compile_options(windows_filesystem_compatibility_tests PRIVATE
    /W4 /permissive- /EHsc /utf-8)
  add_test(NAME windows_filesystem_compatibility_tests
    COMMAND windows_filesystem_compatibility_tests)
  add_executable(proxy_bootstrap_tests src/tests/proxy_bootstrap_tests.cpp
    src/proxy/bootstrap.cpp src/core/file_identity.cpp)
  target_include_directories(proxy_bootstrap_tests PRIVATE src/include src/proxy)
  target_compile_definitions(proxy_bootstrap_tests PRIVATE UNICODE _UNICODE)
  target_compile_options(proxy_bootstrap_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  add_test(NAME proxy_bootstrap_tests COMMAND proxy_bootstrap_tests)
  target_include_directories(runtime_version_tests BEFORE PRIVATE "${GENERATED_INCLUDE}" src/include)
  if(MSVC)
    target_compile_options(runtime_version_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  endif()
  add_test(NAME runtime_version_tests COMMAND runtime_version_tests)

  add_executable(recovery_lifecycle_tests
    src/tests/recovery_lifecycle_tests.cpp)
  target_include_directories(recovery_lifecycle_tests BEFORE PRIVATE
    "${GENERATED_INCLUDE}" src/include)
  target_link_libraries(recovery_lifecycle_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(recovery_lifecycle_tests PRIVATE
      /W4 /permissive- /EHsc /utf-8)
  endif()
  add_test(NAME recovery_lifecycle_tests COMMAND recovery_lifecycle_tests)

  add_windows_version_resource(runtime_version_tests "runtime_version_tests.exe"
    "Skyrim Runtime Swapper Runtime Version Tests" "runtime_version_tests" "VFT_APP")
  add_windows_version_resource(runtime_layout_tests "runtime_layout_tests.exe"
    "Skyrim Runtime Swapper Runtime Layout Tests" "runtime_layout_tests" "VFT_APP")

  add_executable(command_line_tests
    src/tests/command_line_tests.cpp
    src/app/command_line.cpp
    src/app/diagnostic_run.cpp
  )
  target_include_directories(command_line_tests PRIVATE src/app)
  target_compile_definitions(command_line_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(command_line_tests PRIVATE ole32)
  if(MSVC)
    target_compile_options(command_line_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  endif()
  add_test(NAME command_line_tests COMMAND command_line_tests)
  add_windows_version_resource(command_line_tests "command_line_tests.exe"
    "Skyrim Runtime Swapper Command Line Tests" "command_line_tests" "VFT_APP")

  add_executable(diagnostic_log_store_tests
    src/tests/diagnostic_log_store_tests.cpp
    src/app/diagnostic_log_store.cpp
  )
  target_include_directories(diagnostic_log_store_tests PRIVATE src/app)
  target_compile_definitions(diagnostic_log_store_tests PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  if(MSVC)
    target_compile_options(diagnostic_log_store_tests PRIVATE
      /W4 /permissive- /EHsc /utf-8)
  endif()
  add_test(NAME diagnostic_log_store_tests COMMAND diagnostic_log_store_tests)
  add_windows_version_resource(diagnostic_log_store_tests
    "diagnostic_log_store_tests.exe"
    "Skyrim Runtime Swapper Diagnostic Log Tests"
    "diagnostic_log_store_tests" "VFT_APP")

  add_executable(diagnostic_run_tests
    src/tests/diagnostic_run_tests.cpp
    src/app/diagnostic_run.cpp
  )
  target_include_directories(diagnostic_run_tests PRIVATE src/app)
  target_compile_definitions(diagnostic_run_tests PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(diagnostic_run_tests PRIVATE ole32)
  if(MSVC)
    target_compile_options(diagnostic_run_tests PRIVATE
      /W4 /permissive- /EHsc /utf-8)
  endif()
  add_test(NAME diagnostic_run_tests COMMAND diagnostic_run_tests)
  add_windows_version_resource(diagnostic_run_tests
    "diagnostic_run_tests.exe"
    "Skyrim Runtime Swapper Diagnostic Run Tests"
    "diagnostic_run_tests" "VFT_APP")

  add_executable(core_storage_tests src/tests/core_storage_tests.cpp)
  add_executable(windows_storage_access_tests src/tests/windows_storage_access_tests.cpp)
  target_include_directories(windows_storage_access_tests PRIVATE src/core)
  target_compile_definitions(windows_storage_access_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(windows_storage_access_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(windows_storage_access_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  endif()
  add_test(NAME windows_storage_access_tests COMMAND windows_storage_access_tests)
  add_test(NAME windows_storage_space_access_tests
    COMMAND windows_storage_access_tests --space-access-only)
  add_test(NAME windows_catalog_storage_access_tests
    COMMAND windows_storage_access_tests --catalog-acl-only)
  target_include_directories(core_storage_tests PRIVATE src/core)
  target_compile_definitions(core_storage_tests PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(core_storage_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(core_storage_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  endif()
  add_test(NAME core_storage_tests COMMAND core_storage_tests)
  add_windows_version_resource(core_storage_tests "core_storage_tests.exe"
    "Skyrim Runtime Swapper Core Storage Tests" "core_storage_tests" "VFT_APP")

  add_executable(vault_store_tests src/tests/vault_store_tests.cpp)
  target_include_directories(vault_store_tests PRIVATE src/core)
  target_compile_definitions(vault_store_tests PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(vault_store_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(vault_store_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  endif()
  add_test(NAME vault_store_tests COMMAND vault_store_tests)
  add_windows_version_resource(vault_store_tests "vault_store_tests.exe"
    "Skyrim Runtime Swapper Vault Tests" "vault_store_tests" "VFT_APP")

  add_executable(fault_injection_tests src/tests/fault_injection_tests.cpp)
  target_include_directories(fault_injection_tests PRIVATE src/core)
  target_compile_definitions(fault_injection_tests PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(fault_injection_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(fault_injection_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  endif()
  add_test(NAME fault_injection_tests COMMAND fault_injection_tests)
  add_windows_version_resource(fault_injection_tests "fault_injection_tests.exe"
    "Skyrim Runtime Swapper Fault Injection Tests" "fault_injection_tests" "VFT_APP")

  add_executable(content_catalog_tests
    src/tests/content_catalog_tests.cpp
    src/app/content_catalog.cpp
    src/app/content_catalog_location_windows.cpp
  )
  target_include_directories(content_catalog_tests PRIVATE src/app src/tests)
  target_compile_definitions(content_catalog_tests PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(content_catalog_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(content_catalog_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  endif()
  add_test(NAME content_catalog_tests COMMAND content_catalog_tests)
  add_windows_version_resource(content_catalog_tests "content_catalog_tests.exe"
    "Skyrim Runtime Swapper Content Catalog Tests" "content_catalog_tests" "VFT_APP")

  add_executable(path_display_tests
    src/tests/path_display_tests.cpp
    src/app/path_display.cpp)
  target_include_directories(path_display_tests BEFORE PRIVATE
    "${GENERATED_INCLUDE}" src/include src/app)
  target_compile_definitions(path_display_tests PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(path_display_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(path_display_tests PRIVATE
      /W4 /permissive- /EHsc /utf-8)
  endif()
  add_test(NAME path_display_tests COMMAND path_display_tests)
  add_windows_version_resource(path_display_tests "path_display_tests.exe"
    "Skyrim Runtime Swapper Path Display Tests" "path_display_tests" "VFT_APP")

  add_executable(creation_club_tests
    src/tests/creation_club_tests.cpp
    src/app/creation_club.cpp
    src/app/creation_club_inventory.cpp
  )
  target_include_directories(creation_club_tests PRIVATE src/app src/core)
  target_compile_definitions(creation_club_tests PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(creation_club_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(creation_club_tests PRIVATE
      /W4 /permissive- /EHsc /utf-8 /wd4702)
  endif()
  add_test(NAME creation_club_tests COMMAND creation_club_tests)
  add_windows_version_resource(creation_club_tests "creation_club_tests.exe"
    "Skyrim Runtime Swapper Creation Club Tests" "creation_club_tests" "VFT_APP")

  add_executable(fixed_runtime_tests
    src/tests/fixed_runtime_tests.cpp
    src/app/fixed_runtime.cpp
  )
  target_include_directories(fixed_runtime_tests PRIVATE src/app)
  target_compile_definitions(fixed_runtime_tests PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(fixed_runtime_tests PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(fixed_runtime_tests PRIVATE /W4 /permissive- /EHsc /utf-8)
  endif()
  add_test(NAME fixed_runtime_tests COMMAND fixed_runtime_tests)
  add_windows_version_resource(fixed_runtime_tests "fixed_runtime_tests.exe"
    "Skyrim Runtime Swapper Fixed Runtime Tests" "fixed_runtime_tests" "VFT_APP")

  add_executable(preload_probe src/tests/preload_probe.cpp)
  target_compile_definitions(preload_probe PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  set_target_properties(preload_probe PROPERTIES OUTPUT_NAME PreloadProbe)
  add_windows_version_resource(preload_probe "PreloadProbe.exe"
    "Skyrim Runtime Swapper Preload Probe" "PreloadProbe" "VFT_APP")
  if(MSVC)
    target_compile_options(preload_probe PRIVATE /W4 /permissive- /EHsc /utf-8 /FS)
  endif()

  add_executable(runtime_transaction_probe src/tests/runtime_transaction_probe.cpp)
  add_executable(external_ntfs_probe src/tests/external_ntfs_probe.cpp)
  target_include_directories(external_ntfs_probe BEFORE PRIVATE
    "${GENERATED_INCLUDE}" src/include src/core)
  target_compile_definitions(external_ntfs_probe PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(external_ntfs_probe PRIVATE runtime_swapper_core)
  if(MSVC)
    target_compile_options(external_ntfs_probe PRIVATE /W4 /permissive- /EHsc /utf-8)
  endif()
  target_include_directories(runtime_transaction_probe BEFORE PRIVATE
    "${GENERATED_INCLUDE}" src/include)
  target_compile_definitions(runtime_transaction_probe PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(runtime_transaction_probe PRIVATE runtime_swapper_core)
  set_target_properties(runtime_transaction_probe PROPERTIES OUTPUT_NAME RuntimeTransactionProbe)
  add_windows_version_resource(runtime_transaction_probe "RuntimeTransactionProbe.exe"
    "Skyrim Runtime Swapper Transaction Probe" "RuntimeTransactionProbe" "VFT_APP")
  if(MSVC)
    target_compile_options(runtime_transaction_probe PRIVATE /W4 /permissive- /EHsc /utf-8)
  endif()

  if(SKYRIM_RUNTIME_POSIX_SIDECAR)
    add_executable(wine_sidecar_probe
      src/tests/wine_sidecar_probe.cpp
      src/app/wine_sidecar.cpp
      src/app/wine_sidecar_protocol.cpp
      src/app/path_display.cpp)
    target_include_directories(wine_sidecar_probe BEFORE PRIVATE
      "${GENERATED_INCLUDE}" src/include src/app)
    target_compile_definitions(wine_sidecar_probe PRIVATE
      UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(wine_sidecar_probe PRIVATE runtime_swapper_core)
    set_target_properties(wine_sidecar_probe PROPERTIES OUTPUT_NAME WineSidecarProbe)
    if(MSVC)
      target_compile_options(wine_sidecar_probe PRIVATE /W4 /permissive- /EHsc /utf-8)
    endif()
  endif()
endif()

install(TARGETS version_proxy runtime_swapper_helper
  RUNTIME DESTINATION .
  LIBRARY DESTINATION .
)
if(SKYRIM_RUNTIME_POSIX_SIDECAR)
  install(PROGRAMS "${SKYRIM_RUNTIME_POSIX_SIDECAR}" DESTINATION .
    RENAME SkyrimRuntimeSwapper.Native)
endif()
else()
  if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux" OR
     NOT CMAKE_SIZEOF_VOID_P EQUAL 8 OR
     NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
    message(FATAL_ERROR
      "The native Wine/Proton sidecar currently requires 64-bit x86 Linux")
  endif()
  add_executable(runtime_swapper_native
    src/sidecar/posix_sidecar.cpp
    src/app/content_catalog.cpp
    src/app/content_catalog_location_posix.cpp
    src/app/creation_club.cpp
    src/app/creation_club_inventory.cpp
    src/app/fixed_runtime.cpp
    src/app/storage_operations.cpp
    src/app/source_recovery.cpp
    src/app/storage_restore.cpp
  )
  target_include_directories(runtime_swapper_native BEFORE PRIVATE
    "${GENERATED_INCLUDE}" src/include src/app src/core)
  target_compile_definitions(runtime_swapper_native PRIVATE _FILE_OFFSET_BITS=64)
  target_link_libraries(runtime_swapper_native PRIVATE runtime_swapper_core)
  set_target_properties(runtime_swapper_native PROPERTIES
    OUTPUT_NAME SkyrimRuntimeSwapper.Native)
  srs_harden_binary(runtime_swapper_native)
  target_compile_options(runtime_swapper_native PRIVATE
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

  if(SKYRIM_RUNTIME_BUILD_FUZZER)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
      message(FATAL_ERROR "SKYRIM_RUNTIME_BUILD_FUZZER requires Clang")
    endif()
    add_executable(hdiff_adapter_fuzz src/fuzz/hdiff_adapter_fuzz.cpp)
    target_include_directories(hdiff_adapter_fuzz PRIVATE src/include)
    target_link_libraries(hdiff_adapter_fuzz PRIVATE hdiffpatch_native)
    target_compile_options(hdiff_adapter_fuzz PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow -fsanitize=fuzzer)
    target_link_options(hdiff_adapter_fuzz PRIVATE -fsanitize=fuzzer)
  endif()

  if(BUILD_TESTING)
    add_executable(posix_storage_tests src/tests/posix_storage_tests.cpp)
    add_executable(posix_storage_resolution_tests src/tests/posix_storage_resolution_tests.cpp)
    target_link_libraries(posix_storage_resolution_tests PRIVATE runtime_swapper_core)
    target_compile_options(posix_storage_resolution_tests PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME posix_storage_resolution_tests COMMAND posix_storage_resolution_tests)
    target_include_directories(posix_storage_tests BEFORE PRIVATE
      "${GENERATED_INCLUDE}" src/include src/core src/tests)
    target_link_libraries(posix_storage_tests PRIVATE runtime_swapper_core)
    target_compile_options(posix_storage_tests PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME posix_storage_tests COMMAND posix_storage_tests)

    add_executable(posix_fault_injection_tests
      src/tests/posix_fault_injection_tests.cpp)
    target_include_directories(posix_fault_injection_tests BEFORE PRIVATE
      "${GENERATED_INCLUDE}" src/include src/core src/tests)
    target_link_libraries(posix_fault_injection_tests PRIVATE runtime_swapper_core)
    target_compile_options(posix_fault_injection_tests PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME posix_fault_injection_tests COMMAND posix_fault_injection_tests)

    add_executable(posix_creation_club_tests
      src/tests/posix_creation_club_tests.cpp
      src/app/creation_club.cpp
      src/app/creation_club_inventory.cpp)
    target_include_directories(posix_creation_club_tests BEFORE PRIVATE
      "${GENERATED_INCLUDE}" src/include src/app src/core src/tests)
    target_link_libraries(posix_creation_club_tests PRIVATE runtime_swapper_core)
    target_compile_options(posix_creation_club_tests PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME posix_creation_club_tests COMMAND posix_creation_club_tests)

    add_executable(posix_content_catalog_tests
      src/tests/content_catalog_tests.cpp
      src/app/content_catalog.cpp
      src/app/content_catalog_location_posix.cpp)
    target_include_directories(posix_content_catalog_tests BEFORE PRIVATE
      "${GENERATED_INCLUDE}" src/include src/app src/core src/tests)
    target_link_libraries(posix_content_catalog_tests PRIVATE runtime_swapper_core)
    target_compile_options(posix_content_catalog_tests PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    add_test(NAME posix_content_catalog_tests COMMAND posix_content_catalog_tests)

    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
    add_test(NAME sidecar_protocol_tests
        COMMAND "${Python3_EXECUTABLE}"
          "${CMAKE_CURRENT_SOURCE_DIR}/tools/tests/test-sidecar-protocol.py"
          "$<TARGET_FILE:runtime_swapper_native>")
    endif()

    add_executable(runtime_transaction_probe
      src/tests/runtime_transaction_probe.cpp)
    target_include_directories(runtime_transaction_probe BEFORE PRIVATE
      "${GENERATED_INCLUDE}" src/include)
    target_link_libraries(runtime_transaction_probe PRIVATE runtime_swapper_core)
    set_target_properties(runtime_transaction_probe PROPERTIES
      OUTPUT_NAME RuntimeTransactionProbe)
    target_compile_options(runtime_transaction_probe PRIVATE
      -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
  endif()

  install(TARGETS runtime_swapper_native RUNTIME DESTINATION .)
endif()
