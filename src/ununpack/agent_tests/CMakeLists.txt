#[=======================================================================[
SPDX-License-Identifier: GPL-2.0-only
SPDX-FileCopyrightText: © 2021 Avinal Kumar <avinal.xlvii@gmail.com>
#]=======================================================================]

set(FO_CWD ${CMAKE_CURRENT_SOURCE_DIR})

if(NOT TARGET fodbreposysconf)
    add_subdirectory(${FO_TESTDIR}/db/c ctestdb EXCLUDE_FROM_ALL)
endif()

if(NOT TARGET focunit)
    add_subdirectory(${FO_TESTDIR}/lib/c ctestlib EXCLUDE_FROM_ALL)
endif()

if(NOT TARGET phpunit)
    prepare_phpunit()
endif()

file(COPY testdata DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

foreach(TEST_FILES "fossI16L335U29.tar.bz2" "fossI16L518.7z")
	file(COPY ${FO_TESTDIR}/dataFiles/TestData/archives/${TEST_FILES}
		DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/testdata/)
endforeach()

file(ARCHIVE_EXTRACT INPUT ${CMAKE_CURRENT_BINARY_DIR}/testdata/testdata.tar.bz2
    DESTINATION ${CMAKE_CURRENT_BINARY_DIR}/testdata)
# The tests read ../testdata and write ./test-result, so they run in Unit/
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Unit)

add_executable(test_ununpack "")
target_sources(test_ununpack
    PRIVATE
    ${FO_CWD}/Unit/run_tests.c
    ${FO_CWD}/Unit/test_CopyFile.c
    ${FO_CWD}/Unit/test_FindCmd.c
    ${FO_CWD}/Unit/test_Prune.c
    ${FO_CWD}/Unit/test_RunCommand.c
    ${FO_CWD}/Unit/test_Traverse.c
    ${FO_CWD}/Unit/test_ununpack-ar.c
    ${FO_CWD}/Unit/test_ununpack-lzip.c
    ${FO_CWD}/Unit/test_ununpack-zstd.c
    ${FO_CWD}/Unit/test_TraverseChild.c
    ${FO_CWD}/Unit/test_TraverseStart.c
    ${FO_CWD}/Unit/test_ununpack-disk.c
    ${FO_CWD}/Unit/test_ununpack-iso.c
    ${FO_CWD}/Unit/test_TaintString.c
    ${FO_CWD}/Unit/test_IsFunctions.c
    ${FO_CWD}/Unit/test_ContainerInfo.c
    ${FO_CWD}/Unit/test_Checksum.c
    ${FO_CWD}/Unit/test_PathCheck.c
    ${FO_CWD}/Unit/test_DBInsert.c)
# The library's definitions: _FILE_OFFSET_BITS sizes the struct stat in
# ContainerInfo, UPX_SUPPORT the command table
target_compile_definitions(test_ununpack PRIVATE
    $<TARGET_PROPERTY:ununpack,COMPILE_DEFINITIONS>)
target_include_directories(test_ununpack
    PRIVATE ${FO_TESTDIR}/lib/c ${FO_TESTDIR}/db/c ${FO_CWD}/../agent
    ${glib_INCLUDE_DIRS} ${PostgreSQL_INCLUDE_DIRS} ${FO_CWD}/Unit ${FO_CLIB_SRC})
target_link_libraries(test_ununpack PRIVATE ${cunit_LIBRARIES} fodbreposysconf focunit ununpack magic)

add_test(NAME ununpack_unit_test COMMAND test_ununpack
    WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/Unit)

add_test(NAME ununpack_functional_test
    COMMAND ${PHPUNIT} --log-junit ${CMAKE_CURRENT_BINARY_DIR}/ununpack-Xunit.xml --configuration ${FO_CWD}/Functional/tests.xml
    WORKING_DIRECTORY ${FO_CWD})
