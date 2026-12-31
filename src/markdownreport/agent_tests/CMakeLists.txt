#[=======================================================================[
SPDX-License-Identifier: GPL-2.0-only
SPDX-FileCopyrightText: © 2026 Ananya Singh <ananya.singh@siemens-healthineers.com>
#]=======================================================================]

if(NOT TARGET phpunit)
    prepare_phpunit()
endif()

add_test(NAME markdownreport_unit_test
    COMMAND ${PHPUNIT} --bootstrap ${PHPUNIT_BOOTSTRAP} ${CMAKE_CURRENT_LIST_DIR}/Unit/MarkdownReportWriterTest.php)

add_test(NAME markdownreport_functional_test
    COMMAND ${CMAKE_COMMAND} -E env "FOSS_REPORT_TEST_BUILD_DIR=${CMAKE_BINARY_DIR}"
        ${PHPUNIT} --bootstrap ${PHPUNIT_BOOTSTRAP} ${CMAKE_CURRENT_LIST_DIR}/Functional/ReportWorkflowTest.php)
