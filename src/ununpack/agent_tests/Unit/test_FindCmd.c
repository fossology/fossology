/*
 SPDX-FileCopyrightText: © 2010-2014 Hewlett-Packard Development Company, L.P.

 SPDX-License-Identifier: GPL-2.0-only
*/
#include "run_tests.h"

/**
 * \file
 * \brief Unit test cases for FindCmd()
 *
 * FindCmd() returns the index of the matching entry in CMD[]. For formats with
 * a stable MIME type the expected index is looked up with cmdIndex() by that
 * type, so the test stays correct when the table or UPX_SUPPORT shifts it.
 * Formats whose MIME type libmagic has renamed over time (rar, exe, msi, deb)
 * and filesystem images (claimed by 7z or sleuthkit, whichever is installed)
 * only assert that a real extractor is chosen, which is host independent.
 */

extern cmdlist CMD[];

/**
 * \brief Check FindCmd() maps a file to the command for a MIME type
 * \param file Path of the test file
 * \param mime MIME type whose CMD[] entry is expected
 */
static void assertFindCmd(const char *file, const char *mime)
{
  int result = FindCmd((char *) file);
  FO_ASSERT_EQUAL(result, cmdIndex(mime));
}

/**
 * \brief Check FindCmd() routes a file to some real extractor
 *
 * Filesystem images are claimed by whichever of 7z or the sleuthkit disk
 * handler is present, so the exact command depends on the host. This only
 * asserts the file is recognized (not left as the default/plain type).
 * \param file Path of the test file
 */
static void assertRecognized(const char *file)
{
  int result = FindCmd((char *) file);
  FO_ASSERT_TRUE(result >= 0 && CMD[result].Type != CMD_DEFAULT);
}

void testFindCmdNormal()        { assertFindCmd("../testdata/test.7z", "application/x-7z-compressed"); }
void testFindCmd4DscFile()      { assertFindCmd("../testdata/test_1-1.dsc", "application/x-debian-source"); }
void testFindCmd4CabFile()      { assertFindCmd("../testdata/test.cab", "application/x-7z-w-compressed"); }
void testFindCmd4MsiFile()      { assertRecognized("../testdata/test.msi"); }
void testFindCmd4RpmFile()      { assertFindCmd("../testdata/test.rpm", "application/x-rpm"); }
void testFindCmd4IsoFile()      { assertFindCmd("../testdata/test.iso", "application/x-iso"); }
void testFindCmd4ZipFile()      { assertFindCmd("../testdata/test.zip", "application/zip"); }
void testFindCmd4RarFile()      { assertRecognized("../testdata/test.rar"); }
void testFindCmd4CpioFile()     { assertFindCmd("../testdata/test.cpio", "application/x-cpio"); }
void testFindCmd4DebFile()      { assertRecognized("../testdata/test.deb"); }
void testFindCmd4ArchiveLibFile() { assertFindCmd("../testdata/test.ar", "application/x-archive"); }
void testFindCmd4TarFile()      { assertFindCmd("../testdata/emptydirs.tar", "application/x-tar"); }
void testFindCmd4ZFile()        { assertFindCmd("../testdata/test.z", "application/x-compress"); }
void testFindCmd4ExeFile()      { assertRecognized("../testdata/test.exe"); }
void testFindCmd4Bz2File()      { assertFindCmd("../testdata/fossI16L335U29.tar.bz2", "application/x-bzip"); }
void testFindCmd4Ext2File()     { assertRecognized("../testdata/ext2file.fs"); }
void testFindCmd4Ext3File()     { assertRecognized("../testdata/ext3file.fs"); }
void testFindCmd4FatFile()      { assertRecognized("../testdata/fatfile.fs"); }
void testFindCmd4NtfsFile()     { assertRecognized("../testdata/ntfsfile.fs"); }

/* ************************************************************************** */
/* **** cunit test cases **************************************************** */
/* ************************************************************************** */

CU_TestInfo FindCmd_testcases[] =
{
  {"FindCmd: 7z", testFindCmdNormal},
  {"FindCmd: dsc", testFindCmd4DscFile},
  {"FindCmd: cab", testFindCmd4CabFile},
  {"FindCmd: msi", testFindCmd4MsiFile},
  {"FindCmd: rpm", testFindCmd4RpmFile},
  {"FindCmd: iso", testFindCmd4IsoFile},
  {"FindCmd: zip", testFindCmd4ZipFile},
  {"FindCmd: rar", testFindCmd4RarFile},
  {"FindCmd: cpio", testFindCmd4CpioFile},
  {"FindCmd: deb", testFindCmd4DebFile},
  {"FindCmd: archive lib", testFindCmd4ArchiveLibFile},
  {"FindCmd: tar", testFindCmd4TarFile},
  {"FindCmd: Z", testFindCmd4ZFile},
  {"FindCmd: exe", testFindCmd4ExeFile},
  {"FindCmd: bz2", testFindCmd4Bz2File},
  {"FindCmd: ext2 file system", testFindCmd4Ext2File},
  {"FindCmd: ext3 file system", testFindCmd4Ext3File},
  {"FindCmd: fat file system", testFindCmd4FatFile},
  {"FindCmd: ntfs file system", testFindCmd4NtfsFile},
  CU_TEST_INFO_NULL
};
