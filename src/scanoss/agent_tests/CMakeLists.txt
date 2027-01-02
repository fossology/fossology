#[=======================================================================[
SPDX-License-Identifier: GPL-2.0-only
SPDX-FileCopyrightText: © 2026 Vishal
#]=======================================================================]
if(NOT TARGET focunit)
    add_subdirectory(${FO_TESTDIR}/lib/c ctestlib EXCLUDE_FROM_ALL)
endif()

add_executable(test_scanoss_rebuild_upload Unit/test_rebuild_upload.c)
target_compile_features(test_scanoss_rebuild_upload PRIVATE c_std_99)
target_include_directories(test_scanoss_rebuild_upload PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/../agent
    ${FO_TESTDIR}/lib/c
    ${FO_CLIB_SRC}
    ${cunit_INCLUDE_DIRS}
    ${glib_INCLUDE_DIRS}
    ${PostgreSQL_INCLUDE_DIRS})
target_link_libraries(test_scanoss_rebuild_upload PRIVATE
    focunit ${cunit_LIBRARIES} fossology ${json-c_LIBRARIES})

add_test(NAME scanoss_rebuild_upload_unit_test COMMAND test_scanoss_rebuild_upload)
set_tests_properties(scanoss_rebuild_upload_unit_test PROPERTIES TIMEOUT 60)
