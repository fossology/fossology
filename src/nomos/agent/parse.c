/*
 SPDX-FileCopyrightText: © 2006-2015 Hewlett-Packard Development Company, L.P.
 SPDX-FileCopyrightText: © 2017-2019 Bittium Wireless Ltd.

 SPDX-License-Identifier: GPL-2.0-only
*/
/* Equivalent to version 1.83 of Core Nomos code. */
#include <ctype.h>

#include "nomos.h"

#include "parse.h"
#include "list.h"
#include "util.h"
#include "nomos_regex.h"
#include "nomos_utils.h"
#include "doctorBuffer_utils.h"
#include <_autodefs.h>

/* DEBUG
#define DOCTOR_DEBUG 1
#define PROC_TRACE 1
   DEBUG */

/**
 * \file
 * \brief searches for licenses
 *
 * The main workhorse of nomos. This file contains most of the logic for finding
 * licenses in nomos.
 */

/**
 * \name license definitions
 * Instead of keeping a potentially-growing list of variables used to
 * recall specific flags/text, etc., manage it in an array.  A little
 * slower, sure, but it keeps the number of variables we allocate to
 * a more-reasonable minimum.
 */
//@{
#define _mGPL            0
#define _mLGPL           1
#define _mGFDL           2
#define _mQPL            3
#define _mPYTHON         4
#define _mPYTH_TEXT      5
#define _mAPACHE         6
#define _mHP             7
#define _mPHP            8
#define _mMIT            9
#define _mXOPEN         10
#define _mREDHAT        11
#define _mISC           12
#define _mCMU           13
#define _mOSF           14
#define _mSUN           15
#define _mALADDIN       16
#define _mCUPS          17
#define _fOPENLDAP      18
#define _fBSD           19
#define _fGPL           20
#define _mCDDL          21
#define _mLIBRE         22
#define _mGSOAP         23
#define _mMPL           24
#define _fATTRIB        25
#define _fREAL          26
#define _fIETF          27
#define _fDOC           28
#define _fMSCORP        29
#define _fW3C           30
#define _mAPTANA        31
#define _tOPENLDAP      32
#define _mNTP           33 // To avoid W3C-style detection
#define _fIP            34
#define _fANTLR         35
#define _fCCBY          36
#define _fZPL           37
#define _fCLA           38
#define _fODBL          39
#define _fPDDL          40
#define _fRUBY          41
#define _fSAX           42
#define _fAPL           43
#define _fARTISTIC      44
#define _fCITRIX        45
#define _fPURDUE        46
#define _fUNICODE       47
#define _fOFL           48
#define _mAPACHE10      49
#define _mAPACHE11      50
#define _mWORDNET       51
#define _fNCSA          52
#define _fTCL           53
#define _fIJG           54
#define _fSSH           55
#define _msize          _fSSH+1
//@}

/**
 * Regex match related data
 */
static struct {
  char *base;
  int sso;
  int seo;
  int index;
} kludge;


#ifdef  PRECHECK
extern void preloadResults(char *filetext, char *ltsr);
#endif  /* PRECHECK */

/**
 * \name local static functions
 * Local (static) Functions
 */
//@{
int findPhrase(int, char *,int, int, int, int);
int famOPENLDAP(char *, int ,int, int);
int checkUnclassified(char *, int, int, int, int, int);
int checkPublicDomain(char *, int, int, int, int, int);
static int dbgIdxGrep(int, char *, int);
#ifdef  LTSR_DEBUG
void showLTCache(char *);
#endif  /* LTSR_DEBUG */
void checkCornerCases(char *, int, int, int, int, int, int, int);
void checkFileReferences(char *, int, int, int, int, int);
void  addRef(char *, int);
#ifdef DOCTOR_DEBUG
void dumpMatch(char *, char *);
#endif /* DOCTOR_DEBUG */
void locateRegex(char *, item_t *, int, int, int, int);
void saveRegexLocation(int, int, int, int);
void saveUnclBufLocation(int);
void saveLicenseParagraph(char *, int , int , int , int , int );
char *cplVersion(char *, int, int, int);
static char *gplVersion(char *, int, int, int);
char *lgplVersion(char *, int, int, int);
char *agplVersion(char *, int, int, int);
char *gfdlVersion(char *, int, int, int);
char *lpplVersion(char *, int, int, int);
char *mplNplVersion(char *, int, int, int);
char *pythonVersion(char *, int, int, int);
static char *realVersion(char *, int, int, int, int);
static char *sisslVersion(char *, int, int, int);
static char *unicodeVersion(char *, int, int, int);
static char *cmuVersion(char *, int, int, int);
char *aslVersion(char *, int, int, int);
char *cddlVersion(char *, int, int, int);
char *ccVersion(char *, int, int, int);
static char *hpndVariant(char *, int, int, int);
char *oslVersion(char *, int, int, int);
char *aflVersion(char *, int, int, int);
static int match3(int, char *, int, int, int, int);
void spdxReference(char *, int, int, int);
void copyleftExceptions(char *, int, int, int);
//@}

/**
 * \name local variables
 * File local variables
 */
//@{
/**
 * Detected licenses are stored here in a form ',BSD,MIT' etc
 */
static char licStr[myBUFSIZ];

static char ltsr[NFOOTPRINTS]; /**< License Text Search Results,
           a bytemask for each possible match string */
static char name[256];
static char lmem[_msize];
static list_t searchList;
static list_t whereList;
static list_t whCacheList;
static int refOffset;
static int maxInterest;
static int pd; /**< Flag for whether we've checked for a
          public domain "license" */
static int crCheck;
static int checknw;
static int lDebug = 0; /**< set this to non-zero for more debugging */
static int lDiags = 0; /**< set this to non-zero for printing diagnostics */
//@}

/**
 * \name micro function definitions
 * These #define's save a LOT of typing and indentation... :)
 */
//@{
#define PARSE_ARGS      filetext, size, isML, isPS  ///< Arguments to parse
#define LVAL(x)         (ltsr[x] & LTSR_RMASK)      ///< Check LTSR_RMASK on lstr[x]
#define SEEN(x)         (ltsr[x] & LTSR_SMASK)      ///< Check LTSR_SMASK on lstr[x]
#define INFILE(x)       fileHasPatt(x, PARSE_ARGS, 0) ///< Calls fileHasPatt()
#define NOT_INFILE(x)   !( fileHasPatt(x, PARSE_ARGS, 0) && clearLastElementOfLicenceBuffer() ) ///< Calls fileHasPatt()
/* An exception names its licence; only a real grant reports that licence too */
#define GPL_UNLESS_GRANTED() do { if (NOT_INFILE(_PHR_GPL_ONLY_GRANT_NOTICE)) lmem[_mGPL] = 1; } while (0)
#define LGPL_UNLESS_GRANTED() do { if (NOT_INFILE(_PHR_LGPL_GRANT_NOTICE)) lmem[_mLGPL] = 1; } while (0)
/* The OpenSSL license alone, without the SSLeay terms */
#define OPENSSL_NAME() (INFILE(_PHR_OPENSSL_STANDALONE) && NOT_INFILE(_LT_SSLEAY) ? "OpenSSL-standalone" : "OpenSSL")
/* The PNG license with the 0.5 to 1.6.35 history has its own id */
#define LIBPNG_NAME() (INFILE(_TITLE_LIBPNG_1635) ? "libpng-1.6.35" : "Libpng")
/* A family name, unless the wording names an HPND or MIT variant */
#define VARIANT_OR(x) ((cp = hpndVariant(PARSE_ARGS)) != NULL ? cp : (x))
#define RM_INFILE(x)    fileHasPatt(x, PARSE_ARGS, 1) ///< Calls fileHasPatt() with qType 1
#define GPL_INFILE(x)   fileHasPatt(x, PARSE_ARGS, 2) ///< Calls fileHasPatt() with qType 2
#define PERL_INFILE(x)  fileHasPatt(x, PARSE_ARGS, 3) ///< Calls fileHasPatt() with qType 3
#define NY_INFILE(x)    fileHasPatt(x, PARSE_ARGS, 4) ///< Calls fileHasPatt() with qType 4
#define X_INFILE(x, y)  fileHasPatt(x, PARSE_ARGS, y) ///< Calls fileHasPatt() with qType y
#define DEBUG_INFILE(x) printf(" Regex[%d] = \"%s\"\nINFILE(%d) = %d\n", x, _REGEX(x), x, INFILE(x)); ///< Debug print
#define HASREGEX(x, cp) idxGrep(x, cp, REG_ICASE|REG_EXTENDED)  ///< Calls idxGrep()
#define HASREGEX_RI(x, cp) idxGrep_recordIndex(x, cp, REG_ICASE|REG_EXTENDED) ///< Calls idxGrep_recordIndex()
#define HASTEXT(x, fl)  idxGrep_recordIndex(x, filetext, REG_ICASE|fl)  ///< Calls idxGrep_recordIndex()
#define URL_INFILE(x)   (INFILE(x) || fileHasPatt(x, PARSE_ARGS, -1)) ///< Check in file with qType 0|1
#define CANSKIP(i,x,y,z)        ((i >= y) && (i <= z) && !(kwbm & (1 << (x - _KW_first))))
#define HASKW(x, y)     (x & (1 << (y - _KW_first)))
#define TRYGROUP(x)     x(PARSE_ARGS)
#define LOWINTEREST(x)  addRef(x, IL_LOW)
#define MEDINTEREST(x)  addRef(x, IL_MED)
//#define INTERESTING(x)  printf("INTERESTING: %s, %d, %s\n", __FILE__, __LINE__, x);addRef(x, IL_HIGH)
#define INTERESTING(x)  addRef(x, IL_HIGH)
#define ASLVERS()       aslVersion(PARSE_ARGS)
#define CCVERS()        ccVersion(PARSE_ARGS)
#define AFLVERS()       aflVersion(PARSE_ARGS)
#define OSLVERS()       oslVersion(PARSE_ARGS)
#define CPLVERS()       cplVersion(PARSE_ARGS)
#define GPLVERS()       gplVersion(PARSE_ARGS)
#define LGPLVERS()      lgplVersion(PARSE_ARGS)
#define AGPLVERS()      agplVersion(PARSE_ARGS)
#define GFDLVERS()      gfdlVersion(PARSE_ARGS)
#define CDDLVERS()      cddlVersion(PARSE_ARGS)
#define LPPLVERS()      lpplVersion(PARSE_ARGS)
#define MPLVERS()       mplNplVersion(PARSE_ARGS)
#define PYTHVERS()      pythonVersion(PARSE_ARGS)
#define SISSLVERS()     sisslVersion(PARSE_ARGS)
#define UNICODEVERS()   unicodeVersion(PARSE_ARGS)
#define CMUVERS()       cmuVersion(PARSE_ARGS)
#define REALVERS(x)     realVersion(PARSE_ARGS, x)
#define PR_REGEX(x)     printf("check %d = %s\n", x, _REGEX(x));
#define mCR_CMU()       (INFILE(_CR_CMU_1) || INFILE(_CR_CMU_2))
#define mCR_EDIN()      (INFILE(_CR_EDINBURGH_1) || INFILE(_CR_EDINBURGH_2))
#define mCR_FSF()       (INFILE(_CR_FSF1) || INFILE(_CR_FSF2))
#define mCR_HP()        (INFILE(_CR_HP_1)|| INFILE(_CR_HP_2) || INFILE(_CR_DEC) || INFILE(_CR_EDS))
#define mCR_IETF()      (INFILE(_CR_IETF_1) || INFILE(_CR_IETF_2))
#define mCR_MIT()       (INFILE(_CR_MIT1) || INFILE(_CR_MIT2))
#define mCR_X11()       (INFILE(_CR_X11) || INFILE(_CR_XFREE86))
#define mCR_IPTC()      (INFILE(_CR_IPTC1) || INFILE(_CR_IPTC2))
#define SPDXREF()       spdxReference(PARSE_ARGS)
#define EXCEPTIONS()    copyleftExceptions(PARSE_ARGS)
//@}

/**
 * \brief Checks for a phrase in a file
 * \param licTextIdx  Index of phrase to look
 * \param filetext    Content of file
 * \param size        File size
 * \param isML        File content is HTML/XML
 * \param isPS        File content is a post script
 * \param qType       <0, look at raw text. >=0 look in doctored buffers
 * \return True if pattern found
 */
static int fileHasPatt(int licTextIdx, char *filetext, int size,
    int isML, int isPS, int qType)
{
  int ret = 0;
  int show = 0;
  item_t *ip;

#ifdef PROC_TRACE
  traceFunc("== fileHasPatt(size=%d, isML=%d, isPS=%d, qType=%d, idx=%d)\n",
      size, isML, isPS, qType, licTextIdx);

#endif  /* PROC_TRACE */

  /*
   * If qType is negative, then we should call idxGrep to look at the
   * raw text of the file; non-negative value means look in the doctored
   * text buffers...
   */
  if ((qType >= 0) && (qType & FL_SHOWMATCH)) {
    qType &= ~FL_SHOWMATCH;
    show = FL_SHOWMATCH;
  }
  if (qType < 0) {
    ret = idxGrep_recordPosition(licTextIdx, filetext, REG_ICASE | REG_EXTENDED | show);
    if (lDiags && ret) {
#ifdef  DOCTOR_DEBUG
      dumpMatch(filetext, "RAW-Text");
#endif  /* DEBUG */
      printRegexMatch(licTextIdx, NO);
      saveRegexLocation(licTextIdx, cur.regm.rm_so,
          cur.regm.rm_eo - cur.regm.rm_so, YES);
#ifdef  DEBUG
      printf("WINDOW-RAW: offset %d, length %d\n",
          cur.regm.rm_so, cur.regm.rm_eo - cur.regm.rm_so);
#endif  /* DEBUG */
    }
    return(ret);
  }
  if (SEEN(licTextIdx)) {
#ifdef  LTSR_DEBUG
    printf("Cache hit: ltsr[%d] = 0x%x\n", licTextIdx, ltsr[licTextIdx]);
#endif  /* LTSR_DEBUG */
    if (lDiags && (ltsr[licTextIdx] & LTSR_YES) == LTSR_YES) {
      printRegexMatch(licTextIdx, YES);
      (void) sprintf(name, "reg%04d", licTextIdx);
      ip = listGetItem(&whCacheList, name);
      if (ip->bIndex != licTextIdx) {
        listDump(&whCacheList, NO);
        LOG_FATAL("Offset-cache (\"%s\") == %d, not %d!", name, ip->bIndex, licTextIdx)
        Bail(-__LINE__);
      }
      saveRegexLocation(licTextIdx, ip->bStart, ip->bLen, NO);
    }
    return(ltsr[licTextIdx] & LTSR_RMASK);
  }
  /* Entries with no seed cannot use findPhrase(); fall back to direct regex search. */
  if (licText[licTextIdx].tseed == NULL_STR) {
    return idxGrep_recordPosition(licTextIdx, filetext, REG_ICASE | REG_EXTENDED);
  }
  return(findPhrase(licTextIdx, PARSE_ARGS, qType));
}

/**
 * \brief Debugging call for idxGrep()
 *
 * Function calls idxGrep() and print the regex match using printRegexMatch()
 * \param licTextIdx  license index
 * \param buf
 * \param show
 * \return -1 on regex-compile failure, 1 if regex search fails, and 0 if
 * regex search is successful.
 */
static int dbgIdxGrep(int licTextIdx, char *buf, int show)
{
  int ret;
  int flags = REG_ICASE|REG_EXTENDED;

  if (SEEN(licTextIdx)) {
    return(ltsr[licTextIdx] & LTSR_RMASK);
  }

  if (show) {
    flags |= FL_SHOWMATCH;
  }
  ret = idxGrep(licTextIdx, buf, flags);
  if (lDiags && ret) {
    printRegexMatch(licTextIdx, NO);
    saveRegexLocation(licTextIdx, cur.regm.rm_so,
        cur.regm.rm_eo - cur.regm.rm_so, YES);
  }
  ltsr[licTextIdx] |= ret;
  return ret;
}

/**
 * \brief Parse a file to check all the possible licenses and add them to
 * matches
 *
 * The function calls fileHasPatt() if the file contains a pattern defined in
 * STRINGS.in. If a match is found, then it can call idxGrep_recordIndex() to
 * check if the file has some additional text and finally adds the license
 * using addRef(). The results found are also stored in licStr as a comma
 * separated list.
 *
 * The function first check if a file contains an interesting string which can
 * denote a license. If it is found then the heuristics are done in detail to
 * find the exact license match. For more info please refer to
 * [nomos wiki](https://github.com/fossology/fossology/wiki/Nomos#step-2-change-the-scanner---parsec)
 * \param filetext  File content
 * \param size      File size
 * \param[out] scp  Scan results
 * \param isML      Source is HTML/XML
 * \param isPS      Source is PostScript
 * \return  Next index in licStr
 */
char *parseLicenses(char *filetext, int size, scanres_t *scp,
    int isML, int isPS)
{
  static int first = 1;
  char *cp;
  /* CPython's LICENSE mentions the GPL as history, not as a grant */
  int cnriGplHistory = 0;
  int i;
  int j;
  int nw = 0;
  int score = scp->score;
  int kwbm = scp->kwbm;
#ifdef  PRECHECK
  extern void preloadResults(char *, char *);
#endif  /* PRECHECK */

#if     defined(PROC_TRACE) || defined(DOCTOR_DEBUG)
  traceFunc("== parseLicenses(%p, %d, [%d, 0x%x], %d, %d)\n",
      filetext, size, score, kwbm, isML, isPS );
#endif  /* PROC_TRACE || DOCTOR_DEBUG */

  if (size == 0) {
    LOWINTEREST("Empty-file-no-data");
    return(licStr+1);
  }
  blankLicenceTables(filetext);

  if (first) {
    if (optionIsSet(OPTS_DEBUG)) {
      lDebug = 1;
      lDiags = 1;
    }
    listInit(&searchList, 0, "pattern-search list");
    listInit(&whereList, 0, "regex-match locations list");
    listInit(&whCacheList, 0, "regex-cache-match list");
    first = 0;
  }
  crCheck = 0;
  kludge.base = NULL_STR;
  /*
   * Interestingly enough, the headers for Nomos-generated file (e.g., the
   * page containing the keywords found, file attributes and file text, etc.)
   * contain enough data to confuse the parser in multiple ways...  in the
   * rare event we encounter a data file we generated, skip the header.
   *****
   * AND, not all nomos-created files have the same header(s).
   */
  pd = -1;        /* unchecked */
  cp = filetext;
  maxInterest = IL_INIT;
  cur.licPara = NULL_STR;  /* unclassified license data */
  gl.flags &= ~FL_FRAGMENT;
#ifdef FLAG_NO_COPYRIGHT
  gl.flags &= ~FL_NOCOPYRIGHT;
#endif /* FLAG_NO_COPYRIGHT */
  if (scp->dataOffset && lDiags) {
    LOG_NOTICE("%s-generated link, ignore header (%d bytes)!",
        gl.progName, scp->dataOffset);
  }

  /*
   * It's been observed over time that the file-magic() stuff doesn't always
   * identify everything correctly.  One case in particular is PostScript files
   * when the "%%PS" directive isn't the first line in a file... but the rest
   * of the data really IS PostScript
   */
  if (!isPS && (strncasecmp(filetext, "%%page:", 7) == 0 || strncasecmp(filetext, "{\\rtf", 5) == 0)) {
#if defined(DEBUG) || defined(DOCTOR_DEBUG)
    printf("File is really postscript, %s filetext !\n", filetext);
#endif  /* DEBUG || DOCTOR_DEBUG */
    isPS = 1;
  }

  *licStr = NULL_CHAR;
  refOffset = 0;
  (void) memset(ltsr, 0, sizeof(ltsr));
  (void) memset(lmem, 0, sizeof(lmem));
#if defined(DEBUG) && defined(LTSR_DEBUG)
  showLTCache("LTSR-results START:");
#endif  /* DEBUG && LTSR_DEBUG */
#ifdef  PRECHECK
  preloadResults(/*PARSE_ARGS*/filetext, ltsr);
#endif  /* PRECHECK */
#ifdef  MEMSTATS
  memStats("parseLicenses: BOP");
#endif  /* MEMSTATS */
  lmem[_mPYTH_TEXT] = HASTEXT(_TEXT_PYTHON, 0);
  lmem[_tOPENLDAP] = HASTEXT(_TEXT_OPENLDAP, 0);
  (void) INFILE(_TEXT_GNU_LIC_INFO);
#ifdef  LTSR_DEBUG
  showLTCache("LTSR-results INIT-SCAN:");
#endif  /* LTSR_DEBUG */
  /*
   * MySQL.FLOSS exception
   */
  if (INFILE(_LT_MYSQL_EXCEPT) || INFILE(_PHR_FREE_LIBRE)) {
    if (INFILE(_TITLE_ALFRESCO)) {
      INTERESTING("Alfresco-FLOSS");
    }
    else if (HASTEXT(_TEXT_ALFRESCO, 0)) {
      INTERESTING("Alfresco");
    }
    else if (INFILE(_CR_MYSQL) || INFILE(_TITLE_mysql_floss_exception)) {
      if (INFILE(_TITLE_MYSQL_V03)) {
        INTERESTING("MySQL-0.3");
      }
      else {
        INTERESTING("mysql-floss-exception");
      }
    }
    else {
      INTERESTING("MySQL-style");
    }
    lmem[_mLIBRE] = 1;
  }
  /*
   * Some RealNetworks licenses included a list of "compatible" licenses that
   * can confuse the license-detection algorithms within.  Look for these early
   * in the process, and ignore the known (false) matches when we detect the
   * RPSL/RCSL licenses.
   */
  if (HASTEXT(_TEXT_REALNET, REG_EXTENDED)) {
    /*
     * List of other licenses should be excluded only if full license text is found
     */
    if (INFILE(_LT_RPSL_COMPATIBLE)) {
      lmem[_fREAL] = 1;
    }
    if (INFILE(_LT_REAL_RPSL)) {
      cp = REALVERS(_TITLE_RPSL);
      INTERESTING(lDebug ? "RPSL" : cp);
    }
    else if (INFILE(_LT_REAL_RPSLref)) {
      cp = REALVERS(_TITLE_RPSL);
      INTERESTING(lDebug ? "Real-RPSL(ref)" : cp);
    }
    if (INFILE(_LT_REAL_RCSL)) {
      cp = REALVERS(_TITLE_RCSL);
      INTERESTING(lDebug ? "RCSL" : cp);
    }
    else if (INFILE(_LT_REAL_RCSLref)) {
      cp = REALVERS(_TITLE_RCSL);
      INTERESTING(lDebug ? "Real-RCSL(ref)" : cp);
    }
    if (INFILE(_TITLE_REAL_EULA)) {
      INTERESTING("RealNetworks-EULA");
    }
    else if (INFILE(_LT_HELIX_TITLE)) {
      INTERESTING("Helix.RealNetworks-EULA");
    }
  }
  cleanLicenceBuffer();
  /*
   * Zope - this license is explicitly listed (by title) in several other
   * licenses...
   */
  if (!lmem[_mLIBRE] && !lmem[_fREAL] && INFILE(_TITLE_ZOPE)) {
    if (INFILE(_TITLE_ZOPE_V21)) {
      INTERESTING("ZPL-2.1");
      lmem[_fZPL] = 1;
    }
    else if (INFILE(_TITLE_ZOPE_V20)) {
      INTERESTING("ZPL-2.0");
      lmem[_fZPL] = 1;
    }
    else if (INFILE(_TITLE_ZOPE_V10)) {
      INTERESTING("ZPL-1.0");
      lmem[_fZPL] = 1;
    }
    else if (INFILE(_TITLE_ZOPE_V11)) {
      INTERESTING("ZPL-1.1");
      lmem[_fZPL] = 1;
    }
    else if (INFILE(_SPDX_ZPL_11)) {
      INTERESTING("ZPL-1.1");
      lmem[_fZPL] = 1;
    }
    else if (INFILE(_SPDX_ZPL_20)) {
      INTERESTING("ZPL-2.0");
      lmem[_fZPL] = 1;
    }
    else if (INFILE(_SPDX_ZPL_21)) {
      INTERESTING("ZPL-2.1");
      lmem[_fZPL] = 1;
    }
    else if (INFILE(_TITLE_ZIMBRA_14)) {
      INTERESTING("Zimbra-1.4");
    }
    else if (INFILE(_TITLE_ZIMBRA_13)) {
      INTERESTING("Zimbra-1.3");
    }
    else if (INFILE(_TITLE_ZIMBRA_12)) {
      INTERESTING("Zimbra-1.2");
    }
    else {
      INTERESTING(lDebug ? "Zope(ref)" : "ZPL");
      lmem[_fZPL] = 1;
    }
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ANTI_CAPITALIST_1_4)) {
    INTERESTING("ACSL-v.-1.4");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ANU_LICENSE)) {
    INTERESTING("ANU");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ATKINSON_HYPERLEGIBLE_FONT)) {
    INTERESTING("Atkinson-Hyperlegible-Font");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BLOOMBERG_BLPAPI)) {
    INTERESTING("Bloomberg-BLPAPI");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BOOST_ORIGINAL)) {
    INTERESTING("Boost-Original");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CARNEGIE_MELLON_CONTRIBUTORS) || INFILE(_LT_CMU_MACH_RETURN)) {
    INTERESTING("CMU-Mach");
    lmem[_mMIT] = 1;
    /* blocks the generic CMU chain */
    lmem[_mCMU] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CMR_NO)) {
    INTERESTING("CMR");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CMU_MIT)) {
    INTERESTING("CMU-MIT-style");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CMU_TEMPLATE)) {
    INTERESTING("CMU-style");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CORPORATE_ACCOUNTABILITY_1_1)) {
    INTERESTING("CAL-Software");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DMALLOC)) {
    INTERESTING("dmalloc");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DOCBOOK_2)) {
    INTERESTING("Docbook");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DR_JOHN_MADDOCK)) {
    INTERESTING("Dr-John-Maddock");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DROPBEAR)) {
    INTERESTING("Dropbear");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FACEBOOK_SOFTWARE_LICENSE)) {
    INTERESTING("Facebook-Software");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GITLAB_EE)) {
    INTERESTING("GitLab-EE");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GOOGLE_MAPS_TOS_2020_05_06)) {
    INTERESTING("Google-Maps-Platform-ToS-2020-05-06");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GPL_2_0_PLUS_GEOSERVER)) {
    INTERESTING("geoserver-exception-2.0-or-later");
    GPL_UNLESS_GRANTED();
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GPL_3_0_APTANA_title) && INFILE(_LT_GPL_3_0_APTANA)) {
    INTERESTING("Aptana-exception-3.0");
    GPL_UNLESS_GRANTED();
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HDF4)) {
    INTERESTING("HDF4");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HDF5)) {
    INTERESTING("HDF5");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HIPPOCRATIC_2_0)) {
    INTERESTING("Hippocratic-2.0");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_IBPP)) {
    INTERESTING("IBPP");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_IC_1_0)) {
    INTERESTING("IC-1.0");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_IC_SHARED_1_0)) {
    INTERESTING("IC-Shared-1.0");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ILMID)) {
    INTERESTING("ilmid");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_JASPER_1_0)) {
    INTERESTING("Jasper-1.0");
    lmem[_mAPACHE] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_KERBEROS)) {
    INTERESTING("Kerberos");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_KEVLIN_HENNEY)) {
    INTERESTING("HPND-Kevlin-Henney");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_KREATIVE_RELAY_FONTS_FREE_USE_1_2F)) {
    INTERESTING("Kreative-Software-Relay-Fonts-Free-Use-1.2f");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LIBMIB)) {
    INTERESTING("LibMib");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LUMISOFT_MAIL_SERVER)) {
    INTERESTING("LumiSoft-Mail-Server");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LUXI)) {
    INTERESTING("Bigelow-and-Holmes-Luxi-fonts");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MIT_NO_TRADEMARKS)) {
    INTERESTING("MIT-No-Commercial-Use-of-Trademarks");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MIT_OLD_STYLE_SPARSE)) {
    INTERESTING("MIT-Old-Style-Spare");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MIT_TAYLOR_VARIANT)) {
    INTERESTING("pkgconf");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MIT_XFIG)) {
    INTERESTING("Xfig");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_CL)) {
    INTERESTING("MS-CL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_VISUAL_STUDIO_CODE_2022)) {
    INTERESTING("MS-Visual-Studio-Code-2022");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MULLE_KYBERNETIK)) {
    INTERESTING("Mulle-Kybernetik");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MX4J_2)) {
    INTERESTING("MX4J");
    lmem[_mAPACHE] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NEWTON_KING_CLA)) {
    INTERESTING("Newton-King-CLA");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NICE)) {
    INTERESTING("Nice");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NONEXCLUSIVE)) {
    INTERESTING("Nonexclusive");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NRL_PERMISSION)) {
    INTERESTING("CMU-Mach-nodoc");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NXP_MICROCONTROLLER_PROPRIETARY)) {
    INTERESTING("NXP-Microcontroller-Proprietary");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPENSSL_EXCEPTION_AGPL_3_0_PLUS)) {
    INTERESTING("OpenSSL-exception");
    GPL_UNLESS_GRANTED();
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ORACLE_MYSQL_FOSS_EXCEPTION_2_0)) {
    INTERESTING("Oracle-foss-exception");
    GPL_UNLESS_GRANTED();
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PASSIVE_AGGRESSIVE)) {
    INTERESTING("Passive-Aggressive");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PPP)) {
    INTERESTING("ppp");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PROSPERITY_3_0)) {
    INTERESTING("Prosperity-Public-3.0");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PYBENCH)) {
    INTERESTING("pybench");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PYGRES_2_2)) {
    INTERESTING("PyGres-2.2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_REPORTBUG)) {
    INTERESTING("Debian-reportbug");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SCINTILLA)) {
    INTERESTING("Scintilla");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SECRET_LABS_2011) && INFILE(_LT_SECRET_LABS_NAME)) {
    INTERESTING("Secret-Labs-2011");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_STLPORT_2000)) {
    INTERESTING("STLport-2000");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TTYP0)) {
    INTERESTING("TTYP0");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_UPL_1_0)) {
    INTERESTING("UPL-1.0");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_WESTHAWK)) {
    INTERESTING("Westhawk");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_X11_DEC2) && INFILE(_LT_HPND_DEC_COMMITMENT)) {
    INTERESTING("HPND-DEC");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_X11_DOC)) {
    INTERESTING("X11-Documentation");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_X11_DSC)) {
    INTERESTING("X11-Style-DSC-Technologies");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_X11_HANSON)) {
    INTERESTING("X11-Style-David-R.-Hanson");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_X11_OPENGL)) {
    INTERESTING("SGI-OpenGL");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_X11_QUARTERDECK)) {
    INTERESTING("X11-Style-Quarterdeck");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_X11R5_AUTHORS)) {
    INTERESTING("X11-R5-Authors");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_X11_X11R5)) {
    INTERESTING("X11-R5");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BSD_3_CLAUSE_LBNL)) {
    INTERESTING("BSD-3-Clause-LBNL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BLAS_2017)) {
    INTERESTING("BLAS-2017");
  }
  cleanLicenceBuffer();
  /*
   * Check Apache licenses before BSD
   */
  if (HASTEXT(_PHR_Apache_ref0, REG_EXTENDED) || INFILE(_PHR_Apache_ref7) || INFILE(_TITLE_Apache)) {
    /* Exceptions modify an Apache grant rather than replacing it, so
       record them and still resolve the base Apache version below. */
    if (INFILE(_LT_APACHE_2_0_LINKING_EXCEPTION)) {
      INTERESTING("Apache-linking-exception");
    }
    else if (INFILE(_LT_SWIFT_EXCEPTION)) {
      INTERESTING("Swift-exception");
    }
    if (INFILE(_LT_QUICKFIX_1_0)) {
      INTERESTING("QuickFix-1.0");
      lmem[_mAPACHE] = 1;
    }
    else if (INFILE(_LT_CLOUDERA_EXPRESS)) {
      INTERESTING("Cloudera-Express");
      lmem[_mAPACHE] = 1;
    }
    else if (INFILE(_LT_COCKROACH)) {
      INTERESTING("CockroachDB-BSL-1.1");
    }
    else if (INFILE(_LT_COCKROACHDB_USE_GRANT_FOR_BSL_1_1)) {
      INTERESTING("CockroachDB-Use-Grant-for-BSL-1.1");
    }
    else if (INFILE(_LT_DGRAPH_CLA)) {
      INTERESTING("Dgraph-Community");
    }
    else if (INFILE(_LT_ELASTIC_LICENSE_2018)) {
      INTERESTING("Elastic-2018");
      lmem[_mAPACHE] = 1;
    }
    else if (INFILE(_LT_GCEL_2022)) {
      INTERESTING("GCEL-2022");
    }
    else if (INFILE(_LT_JYTHON)) {
      INTERESTING("Jython");
      lmem[_mAPACHE] = 1;
    }
    else if (INFILE(_LT_LEAP_MOTION_SDK_2019)) {
      INTERESTING("Leap-Motion-SDK-2019");
      lmem[_mAPACHE] = 1;
    }
    else if (INFILE(_LT_PHORUM_2_0)) {
      INTERESTING("Phorum-2.0");
      lmem[_mAPACHE] = 1;
    }
    else if (INFILE(_LT_SHL_0_5)) {
      INTERESTING("SHL-0.5");
      lmem[_mAPACHE] = 1;
    }
    else if (INFILE(_LT_SHL_0_51)) {
      INTERESTING("SHL-0.51");
      lmem[_mAPACHE] = 1;
    }
    else if (INFILE(_LT_SHL_2_0)) {
      INTERESTING("SHL-2.0");
      lmem[_mAPACHE] = 1;
    }
    else if (INFILE(_LT_SHL_2_1)) {
      INTERESTING("SHL-2.1");
      lmem[_mAPACHE] = 1;
    }
    else if (INFILE(_LT_SYMPHONYSOFT)) {
      INTERESTING("Symphonysoft");
      lmem[_mAPACHE] = 1;
    }
    else if (INFILE(_LT_TSL_2018)) {
      INTERESTING("TSL");
    }
    else if (INFILE(_LT_TSL_2020)) {
      INTERESTING("TSL-2020");
    }
    else if (INFILE(_LT_UCL_1_0)) {
      INTERESTING("UCL-1.0");
      lmem[_mAPACHE] = 1;
    }
    else {
      cp = ASLVERS();
      INTERESTING(cp);
    }
  }
  cleanLicenceBuffer();
  /* outside the Apache guard: these only reference Apache */
  if (INFILE(_LT_COCKROACH)) {
    INTERESTING("CockroachDB-BSL-1.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_COCKROACHDB_USE_GRANT_FOR_BSL_1_1)) {
    INTERESTING("CockroachDB-Use-Grant-for-BSL-1.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DGRAPH_CLA)) {
    INTERESTING("Dgraph-Community");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GCEL_2022)) {
    INTERESTING("GCEL-2022");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TSL_2018)) {
    INTERESTING("TSL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TSL_2020)) {
    INTERESTING("TSL-2020");
  }
  cleanLicenceBuffer();
  /*
   * BSD and all the variant 'flavors'.  BSD licenses are kind of like
   * the cooking concept of 'the mother sauces' -- MANY things are derived
   * from the wordings of these licenses.  There are still many more, for
   * certain, but LOTS of licenses are based on ~10 originally-BSD-phrases.
   */
  if (INFILE(_LT_WHITECAT)) {
    INTERESTING("Whitecat");
  }
  else if (INFILE(_LT_TWISTED_SNMP)) {
    INTERESTING("TwistedSNMP");
  }
  else if (INFILE(_LT_TTF2PT1)) {
    INTERESTING("TTF2PT1-Project");
  }
  else if (INFILE(_LT_STMICROELECTRONICS_CENTRALLABS)) {
    INTERESTING("STMicroelectronics-CentralLabs");
  }
  else if (INFILE(_LT_ST_BSD_RESTRICTED)) {
    INTERESTING("STMicro-BSD-Restricted");
  }
  else if (INFILE(_LT_SPARKY)) {
    INTERESTING("Sparky");
  }
  else if (INFILE(_LT_SPEECHWORKS_1_1)) {
    INTERESTING("SpeechWorks-Public-1.1");
  }
  else if (INFILE(_LT_SCANSOFT_1_2)) {
    INTERESTING("ScanSoft-Public-1.2");
  }
  else if (INFILE(_LT_RICEBSD)) {
    INTERESTING("RiceBSD");
  }
  else if (INFILE(_LT_RED_HAT_BSD_SIMPLIFIED)) {
    INTERESTING("Red-Hat-BSD-Simplified");
  }
  else if (INFILE(_LT_QUALCOMM_TURING)) {
    INTERESTING("Qualcomm-Turing");
  }
  else if (INFILE(_LT_PROTOBUF)) {
    INTERESTING("Protobuf");
  }
  else if (INFILE(_LT_PAUL_MACKERRAS_NEW)) {
    INTERESTING("Mackerras-3-Clause");
  }
  else if (INFILE(_LT_ORACLE_CODE_SAMPLES_BSD)) {
    INTERESTING("Oracle-Code-Samples-BSD-Style");
  }
  else if (INFILE(_LT_OPENSAML_1_0)) {
    INTERESTING("OpenSAML-v1");
  }
  else if (INFILE(_LT_OPENORB_1_0)) {
    INTERESTING("OpenORB-Community-1.0");
  }
  else if (INFILE(_LT_MINPACK)) {
    INTERESTING("Minpack");
  }
  else if (INFILE(_LT_LIBZIP)) {
    INTERESTING("libzip");
  }
  else if (INFILE(_LT_JGRAPH)) {
    INTERESTING("JGraph");
  }
  else if (INFILE(_LT_INDIANA_EXTREME)) {
    INTERESTING("Indiana-Extreme-1.1.1");
  }
  else if (INFILE(_LT_GEOFF_KUENNING_1993)) {
    INTERESTING("Geoff-Kuenning-1993");
  }
  else if (INFILE(_LT_FAR_MANAGER_EXCEPTION) && NOT_INFILE(_LT_BSD_NEW_FAR_MANAGER)) {
    INTERESTING("Far-Manager-exception");
  }
  else if (INFILE(_LT_FLEX_2_5)) {
    INTERESTING("BSD-3-Clause-flex");
  }
  else if (INFILE(_LT_ENERGYPLUS_BSD)) {
    INTERESTING("EnergyPlus-BSD-Style");
  }
  else if (INFILE(_LT_DOS32A_EXTENDER)) {
    INTERESTING("DOS32A-Extender");
  }
  else if (INFILE(_LT_COMPONENTACE_JCRAFT)) {
    INTERESTING("ComponentAce-JCraft");
  }
  else if (INFILE(_LT_CHICKEN_DL_0_2)) {
    INTERESTING("Chicken-Dance-v0.2");
  }
  else if (INFILE(_LT_BSD_UNMODIFIED)) {
    INTERESTING("BSD-Unmodified");
  }
  else if (INFILE(_LT_BSD_UNCHANGED)) {
    INTERESTING("BSD-Unchanged");
  }
  else if (INFILE(_LT_BSD_PLUS_MOD_NOTICE)) {
    INTERESTING("BSD-plus-modification-notice");
  }
  else if (INFILE(_LT_BSD_INTEL)) {
    INTERESTING("BSD-Intel");
  }
  /* The footprint is plain BSD-3-Clause; the exception is its own clause */
  else if (INFILE(_LT_BSD_NEW_FAR_MANAGER)) {
    INTERESTING("BSD-3-Clause");
    if (INFILE(_LT_FAR_MANAGER_EXCEPTION)) {
      INTERESTING("Far-Manager-exception");
    }
  }
  else if (INFILE(_LT_BSD_NEW_NOMOD)) {
    INTERESTING("BSD-3-Clause-without-notice-modification");
  }
  else if (INFILE(_LT_BSD_ACK_CARROT2)) {
    INTERESTING("BSD-Acknowledgment-Carrot2");
  }
  else if (INFILE(_LT_BSD_EXPORT)) {
    INTERESTING("BSD-Export");
  }
  else if (INFILE(_LT_BSD_3_CLAUSE_NO_TRADEMARK)) {
    INTERESTING("BSD-3-Clause-no-trademark");
  }
  else if (INFILE(_LT_BSD_2_CLAUSE_PLUS_ADVERTIZING)) {
    INTERESTING("BSD-2-Clause-plus-advertizing");
  }
  else if (INFILE(_LT_BSD_3_CLAUSE_SUN)) {
    INTERESTING("BSD-3-Clause-Sun");
  }
  else if (INFILE(_LT_ATMEL_MICROCONTROLLER)) {
    INTERESTING("Atmel-Microcontroller");
  }
  else if (INFILE(_LT_ALTERMIME)) {
    INTERESTING("alterMIME");
  }
  else if (INFILE(_LT_ALLEN_INSTITUTE_SOFTWARE_2018)) {
    INTERESTING("Allen-Institute-Software-2018");
  }
  /* Check the named BSD variants before the generic BSD checks */
  else if (INFILE(_LT_FFTPACK_2004)) {
    INTERESTING("NCL");
  }
  else if (INFILE(_LT_CLASSWORLDS)) {
    INTERESTING("Plexus");
  }
  else if (INFILE(_LT_BSD_1)) {
    if (INFILE(_TITLE_PHP301)) {
      INTERESTING(lDebug ? "PHP(v3.01#1)" : "PHP-3.01");
      lmem[_mPHP] = 1;
    }
    else if (INFILE(_TITLE_PHP30)) {
      INTERESTING(lDebug ? "PHP(v3.0#1)" : "PHP-3.0");
      lmem[_mPHP] = 1;
    }
    else if (INFILE(_TITLE_PHP202)) {
      INTERESTING(lDebug ? "PHP(v2.02#1)" : "PHP-2.02");
      lmem[_mPHP] = 1;
    }
    else if (INFILE(_CR_VOVIDA) || INFILE(_TITLE_VOVIDA)) {
      INTERESTING("VSL-1.0");
      lmem[_fBSD] = 1;
    }
    else if (INFILE(_CR_NAUMEN) || INFILE(_TITLE_NAUMEN)) {
      INTERESTING("Naumen");
    }
    else if (INFILE(_CR_ENTESSA) || INFILE(_TITLE_ENTESSA)) {
      INTERESTING("Entessa");
    }
    else if (INFILE(_LT_ATTRIB) || INFILE(_TITLE_ATTRIBUTION)) {
      INTERESTING("AAL");
      lmem[_fATTRIB] = 1;
    }
    else if (INFILE(_CR_ZOPE)) {
      INTERESTING(lDebug ? "Zope(bsd)" : "ZPL");
    }
    else if (INFILE(_LT_Oracle_Berkeley_DB)) {
      INTERESTING("Oracle-Berkeley-DB");
    }
    else if (INFILE(_CR_SLEEPYCAT) || INFILE(_LT_SLEEPYCAT_1)) {
      MEDINTEREST(lDebug ? "Sleepycat(1)" : "Sleepycat");
    }
    else if (INFILE(_TITLE_ZEND_V20)) {
      INTERESTING("Zend-2.0");
    }
    else if (!lmem[_fOPENLDAP] && !TRYGROUP(famOPENLDAP)) {
      if (INFILE(_LT_RADVD)) {
        INTERESTING("radvd");
      }
      else if (HASTEXT(_LT_OPENSSLref5, REG_EXTENDED)) {
        INTERESTING(lDebug ? "OpenSSL(ref)" : OPENSSL_NAME());
      }
      else if (INFILE(_LT_BSD_CLAUSE_0) && INFILE(_LT_BSD_CLAUSE_1) && INFILE(_LT_BSD_CLAUSE_2)) {
        if (INFILE(_LT_BSD_CLAUSE_3) && (INFILE(_LT_BSD_CLAUSE_4) || INFILE(_LT_BSD_CLAUSE_4_LONG)) && INFILE(_LT_UC)) {
          INTERESTING("BSD-4-Clause-UC");
        }
        else if (INFILE(_LT_BSD_CLAUSE_3) && (INFILE(_LT_BSD_CLAUSE_4) || INFILE(_LT_BSD_CLAUSE_4_LONG))) {
        INTERESTING("BSD-4-Clause");
        }
        else if (INFILE(_LT_BSD_CLAUSE_4) && INFILE(_LT_BSD_CLAUSE_CLEAR)) {
          INTERESTING("BSD-3-Clause-Clear");
        }
        else if (INFILE(_LT_BSD_CLAUSE_4) && INFILE(_LT_BSD_CLAUSE_OPEN_MPI)) {
          INTERESTING("BSD-3-Clause-Open-MPI");
        }
        else if (INFILE(_LT_BSD_CLAUSE_4) && HASTEXT(_KW_severability, REG_EXTENDED)) {
          INTERESTING("BSD-3-Clause-Severability");
        }
        else if (INFILE(_LT_XML_DB_V10)) {
          INTERESTING("XMLDB-1.0");
        }
        else if (INFILE(_LT_BSD_CLAUSE_4) && INFILE(_LT_ANT_BSD_RESTRICTION)) {
          INTERESTING("ANT-SharedSource");
        }
        else if (!lmem[_mAPACHE11] && INFILE(_LT_Apache_11_CLAUSE_3) && INFILE(_LT_Apache_11_CLAUSE_4) && INFILE(_LT_Apache_11_CLAUSE_5)) {
          INTERESTING(lDebug ? "BSD(Apache-1.1)" : "Apache-1.1-style");
        }
        else if(HASTEXT(_LT_Sendmail_823_title, 0)) {
           INTERESTING("Sendmail-8.23");
        }
        else if (!lmem[_mAPACHE10] && !lmem[_mAPACHE11] && INFILE(_LT_BSD_CLAUSE_ATTRIBUTION)) {
          /* The CMU variant ends with the HPND disclaimer instead of "as is" */
          if (INFILE(_LT_BSD_ATTRIBUTION_HPND_DISCLAIMER)) {
            INTERESTING("BSD-Attribution-HPND-disclaimer");
          }
          else {
            INTERESTING("BSD-3-Clause-Attribution");
          }
        }
        else if (!lmem[_mAPACHE10] && !lmem[_mAPACHE11] && INFILE(_LT_BSD_CLAUSE_4)) {
          if (INFILE(_LT_DARPA_COUGAAR_2)) {
            INTERESTING("DARPA-Cougaar");
          }
          /* A field-of-use clause after the disclaimer makes it a different license */
          else if (INFILE(_LT_BSD_NOT_FOR_NUCLEAR_WARRANTY)) {
            INTERESTING("BSD-3-Clause-No-Nuclear-Warranty");
          }
          else if (INFILE(_LT_BSD_NOT_FOR_NUCLEAR)) {
            INTERESTING(INFILE(_LT_SUN_LOST_REVENUE) ? "BSD-3-Clause-No-Nuclear-License" : "BSD-3-Clause-No-Nuclear-License-2014");
          }
          else if (INFILE(_LT_BSD_NOT_FOR_MILITARY)) {
            INTERESTING("BSD-3-Clause-No-Military-License");
          }
          else if (INFILE(_LT_UCAR_PATENT_TERMINATION) && INFILE(_LT_UCAR_UNIDATA)) {
            INTERESTING("UCAR");
          }
          else if (INFILE(_PHR_BSD_3_CLAUSE_HP)) {
            INTERESTING("BSD-3-Clause-HP");
          }
          else {
            INTERESTING("BSD-3-Clause");
          }
        }
        else if (INFILE(_LT_SSLEAY)) {
          INTERESTING("SSLeay");
        }
        else if (INFILE(_LT_TMATE)) {
          INTERESTING("TMate");
        }
        else if (INFILE(_LT_MUP)) {
          INTERESTING("Mup");
        }
        else if (INFILE(_LT_FREE_BSD)) {
          INTERESTING("BSD-2-Clause-FreeBSD");
        }
        else if (INFILE(_LT_BSD_CLAUSE_PATENT)) {
          INTERESTING("BSD-2-Clause-Patent");
        }
        else if (INFILE(_CR_NETBSD)) {
          INTERESTING("BSD-2-Clause");
        }
        else if (INFILE(_LT_MIT_0)) {
          lmem[_mMIT] = 1;
          INTERESTING("Linux-OpenIB");
        }
        else if (!lmem[_mAPACHE10] && !lmem[_mAPACHE11]) {
          INTERESTING(INFILE(_PHR_BSD_2_CLAUSE_FIRST_LINES) ? "BSD-2-Clause-first-lines" : "BSD-2-Clause");
        }
      }
      else if (INFILE(_CR_CRYPTOGAMS)) {
        INTERESTING("Cryptogams");
      }
      else if (INFILE(_LT_BSD_SHORTENED_CLAUSE_0) && INFILE(_LT_BSD_SHORTENED_CLAUSE_1) && INFILE(_LT_BSD_SHORTENED_CLAUSE_2) && INFILE(_LT_BSD_CLAUSE_3)) {
        INTERESTING("BSD-4-Clause-Shortened");
      }
      else if (INFILE(_CR_BSDCAL)) {
        INTERESTING(lDebug ? "BSD(1)" : "BSD");
      }
      /* SPDX deprecated bzip2-1.0.5: the 1.0.6 text covers every release */
      else if (HASTEXT(_TEXT_ALTERED_SOURCE, REG_EXTENDED) && HASTEXT(_TEXT_ORIGIN, 0)) {
        INTERESTING("bzip2-1.0.6");
      }
      else if (mCR_CMU()) {
        /* a CMU copyright over BSD clause text */
        INTERESTING(lDebug ? "CMU(BSD-ish)" : "BSD-style");
      }
      else if (INFILE(_LT_MTLL)) {
        INTERESTING("MTLL");
      }
      else if (INFILE(_LT_BSD_CLAUSE_1_DISCLAIMER)) {
        INTERESTING("BSD-1-Clause");
      }
      else if (INFILE(_LT_Spencer_99) && INFILE(_CR_Spencer)) {
        INTERESTING("Spencer-99");
      }
      else if (INFILE(_LT_BRIAN_CLAPPER)) {
        INTERESTING("Brian-Clapper");
      }
      else if (INFILE(_LT_BSD_1988)) {
        INTERESTING("BSD-1988");
      }
      else if (INFILE(_LT_BSD_3_CLAUSE_DEVINE)) {
        INTERESTING("BSD-3-Clause-Devine");
      }
      else if (INFILE(_LT_BSD_3_CLAUSE_FDA)) {
        INTERESTING("BSD-3-Clause-FDA");
      }
      else if (INFILE(_LT_BSD_3_CLAUSE_JTAG)) {
        INTERESTING("BSD-3-Clause-jtag");
      }
      else if (INFILE(_LT_BSD_ATMEL)) {
        INTERESTING("BSD-Atmel");
      }
      else if (INFILE(_LT_BSD_AXIS_NOMOD)) {
        INTERESTING("BSD-Axis-without-modification");
      }
      else if (INFILE(_LT_BSD_AXIS)) {
        INTERESTING("BSD-Axis");
      }
      else if (INFILE(_LT_BSD_INNOSYS)) {
        INTERESTING("BSD-InnoSys");
      }
      else if (INFILE(_LT_BSD_NEW_DERIVATIVE)) {
        INTERESTING("BSD-Derivative");
      }
      else if (INFILE(_LT_BSD_NEW_TCPDUMP)) {
        INTERESTING("BSD-3-Clause-tcpdump-variant");
      }
      else if (INFILE(_LT_BSD_NO_DISCLAIMER_UNMODIFIED)) {
        INTERESTING("BSD-2-Clause-no-disclaimer-Unmod");
      }
      else if (INFILE(_LT_BSD_NO_DISCLAIMER)) {
        INTERESTING("BSD-2-Clause-no-disclaimer");
      }
      else if (INFILE(_LT_BSD_ORIGINAL_UC_1986)) {
        INTERESTING("BSD-4.3RENO");
      }
      else if (INFILE(_LT_BSD_SIMPLIFIED_DARWIN)) {
        INTERESTING("BSD-2-Clause-Darwin");
      }
      else if (INFILE(_LT_BSD_SIMPLIFIED_INTEL)) {
        INTERESTING("BSD-Simplified-Intel");
      }
      else if (INFILE(_LT_BSD_SIMPLIFIED_SOURCE)) {
        INTERESTING("BSD-Simplified-source");
      }
      else if (INFILE(_LT_BSD_SOURCE_CODE)) {
        INTERESTING("BSD-Source-Code");
      }
      else if (INFILE(_LT_BSD_TOP)) {
        INTERESTING("BSD-Source-beginning-file");
      }
      else if (INFILE(_LT_BSLA_NO_ADVERT)) {
        INTERESTING("BSLA-no-advertizing");
      }
      /* NOTE: bsla text is identical to bsd-original-uc-1990; unreachable in this else-if chain */
      else if (INFILE(_LT_BSLA)) {
        INTERESTING("BSD-4.3TAHOE");
      }
      else if (INFILE(_LT_FREEBSD_FIRST)) {
        INTERESTING("FreeBSD-unmodified-first-lines");
      }
      else if (INFILE(_LT_HOMEBREWED)) {
        INTERESTING("Homebrewed");
      }
      else if (INFILE(_LT_XPP)) {
        INTERESTING("xpp");
      }
      else if (INFILE(_LT_INTEL_BSD_2_CLAUSE)) {
        INTERESTING("Intel-BSD-2-Clause");
      }
      else if (INFILE(_LT_KALLE_KAUKONEN)) {
        INTERESTING("Kalle-Kaukonen");
      }
      else if (INFILE(_LT_MENTALIS)) {
        INTERESTING("Mentalis");
      }
      else if (INFILE(_LT_PAUL_MACKERRAS_SIMPLIFIED)) {
        INTERESTING("Paul-Mackerras-Simplified");
      }
      else if (INFILE(_LT_PAUL_MACKERRAS)) {
        INTERESTING("Mackerras-3-Clause-acknowledgment");
      }
      else if (INFILE(_LT_SENDMAIL_8_23)) {
        INTERESTING("Sendmail-8.23");
      }
      else if (INFILE(_LT_SVNDIFF)) {
        INTERESTING("svndiff");
      }
      else if (INFILE(_LT_TCP_WRAPPERS)) {
        INTERESTING("TCP-wrappers");
      }
      else if (INFILE(_LT_WINGO)) {
        INTERESTING("wingo");
      }
      else if (INFILE(_PHR_BSD_3_CLAUSE_TSO) && INFILE(_PHR_TSO_DISCLAIMED)) {
        INTERESTING("BSD-3-Clause-Tso");
      }
      /* The ZPL adds a trademark clause to the same wording */
      else if (INFILE(_PHR_BSD_3_CLAUSE_MODIFICATION) && NOT_INFILE(_PHR_ZPL_SERVICEMARKS)) {
        INTERESTING("BSD-3-Clause-Modification");
      }
      else if (INFILE(_PHR_BSD_2_CLAUSE_PKGCONF)) {
        INTERESTING("BSD-2-Clause-pkgconf-disclaimer");
      }
      else if (!lmem[_fZPL]) {
        INTERESTING(lDebug ? "BSD-style(1)" : "BSD-style");
      }
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_CLEAR_CLAUSE_0) && INFILE(_LT_BSD_CLAUSE_1) && INFILE(_LT_BSD_CLAUSE_2)) {
    INTERESTING("BSD-3-Clause-Clear");
  }
  else if (INFILE(_PHR_Linux_OpenIB)) {
    INTERESTING("Linux-OpenIB");
  }
  else if (INFILE(_LT_BSD_2)) {
    /*
     * Python, OSF, SecretLabs, some universities, some vendors, etc., have
     * variants here.
     */
    if (INFILE(_CR_PYTHON) || INFILE(_TITLE_PYTHON)) {
      cp = PYTHVERS();
      INTERESTING(lDebug ? "Python(3)" : cp);
      lmem[_mPYTHON] = 1;
    }
    else if (INFILE(_CR_OSF)) {
      INTERESTING(lDebug ? "OSF(1)" : "OSF");
      lmem[_mOSF] = 1;
    }
    else if (INFILE(_CR_UI)) {
      INTERESTING(lDebug ? "UI(1)" : "Unix-Intl");
    }
    else if (INFILE(_CR_XOPEN)) {
      INTERESTING(lDebug ? "XOpen(1)" : "X-Open");
      lmem[_mXOPEN] = 1;
    }
    else if (INFILE(_PHR_HISTORICAL)) {
      INTERESTING("HPND");
    }
    /* HPND-export2-US is the same notice plus a second disclaimer */
    else if (INFILE(_LT_HPND_EXPORT_US) && NOT_INFILE(_LT_MIT_NO_ADVERT_EXPORT_CONTROL)) {
      if (INFILE(_LT_MIT_WITH_MODIFICATION_OBLIGATIONS)) {
        INTERESTING("HPND-export-US-modify");
      }
      else {
        INTERESTING("HPND-export-US");
      }
    }
    else if (INFILE(_TITLE_SMLNJ) || INFILE(_LT_SMLNJ_NOTICE)) {
      INTERESTING("SMLNJ");
    }
    else if (INFILE(_LT_CMU_7)) {
      cp = CMUVERS();
      INTERESTING(cp);
      lmem[_mCMU] = 1;
    }
    else if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(2)" : "BSD");
    }
    else if (INFILE(_LT_NTP)) {
      INTERESTING("NTP");
    }
    else if (INFILE(_LT_WORDNET) || INFILE(_LT_WORDNET_GRANT))
    {
      INTERESTING("WordNet-3.0");
      lmem[_mMIT] = 1;
    }
    else if (INFILE(_LT_HPND_1) && INFILE(_LT_HPND_2)) {
      INTERESTING("HPND");
      lmem[_mMIT] = 1;
    }
    else if (INFILE(_LT_MIT_1995)) {
      INTERESTING("MIT-1995");
    }
    else if (INFILE(_LT_NOT_ADVERTISING)) {
      INTERESTING(lDebug ? "BSD-style(2)" : VARIANT_OR("BSD-style"));
    }
    else if (INFILE(_PHR_NO_WARRANTY_12)) {
      INTERESTING(lDebug ? "ISC(BSD-style)" : "ISC-style");
    }
    else {
      INTERESTING(lDebug ? "BSD-style(2)-MIT" : VARIANT_OR("MIT-style"));
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_3) && NOT_INFILE(_TITLE_OPENLDAP)) {
    if (INFILE(_LT_AMPAS)) {
      INTERESTING("AMPAS");
    }
    else if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(3)" : "BSD");
    }
    else if (INFILE(_TITLE_OZPLB_10)) {
      INTERESTING("OZPLB-1.0");
    }
    /*
     * JPNIC
     */
    else if (HASTEXT(_TEXT_JPNIC, 0) && INFILE(_LT_JPNIC)) {
      INTERESTING("JPNIC");
    }
    else if (INFILE(_LT_3COM_MICROCODE)) {
      INTERESTING("3Com-Microcode");
    }
    else if (INFILE(_LT_AGERE_BSD)) {
      INTERESTING("Agere-BSD");
    }
    else if (INFILE(_LT_APACHE_DUE_CREDIT)) {
      INTERESTING("Apache-Due-Credit-Variant");
    }
    else if (INFILE(_LT_BROCADE_FIRMWARE)) {
      INTERESTING("Brocade-Firmware");
    }
    else if (INFILE(_LT_CHELSIO_LINUX_FIRMWARE)) {
      INTERESTING("Chelsio-Linux-Firmware");
    }
    else if (INFILE(_LT_ELLIS_LAB)) {
      INTERESTING("EllisLab");
    }
    else if (INFILE(_LT_FFTPACK_2004)) {
      INTERESTING("NCL");
    }
    else if (INFILE(_LT_GREG_ROELOFS)) {
      INTERESTING("Greg-Roelofs");
    }
    else if (INFILE(_LT_INFO_ZIP_2001_01)) {
      INTERESTING("Info-Zip-2001-01");
    }
    else if (INFILE(_LT_JAMON)) {
      INTERESTING("JAMon");
    }
    else if (INFILE(_LT_JDBM_1_00)) {
      INTERESTING("JDBM-v1.00");
    }
    else if (INFILE(_LT_NICTA_1_0)) {
      INTERESTING("NICTA-1.0");
    }
    else if (INFILE(_LT_OKL)) {
      INTERESTING("OKL");
    }
    else if (INFILE(_LT_OPENPBS_2_3)) {
      INTERESTING("OpenPBS-2.3");
    }
    else if (INFILE(_LT_QLOGIC_FIRMWARE)) {
      INTERESTING("QLogic-Firmware");
    }
    else if (INFILE(_LT_QLOGIC_MICROCODE)) {
      INTERESTING("QLogic-Microcode");
    }
    else if (INFILE(_LT_REALM_PLATFORM_EXTENSION_2017)) {
      INTERESTING("Realm-Platform-Extensions-2017");
    }
    else if (NOT_INFILE(_CR_XFREE86) && NOT_INFILE(_TITLE_NCSA) && NOT_INFILE(_TITLE_INNERNET200)) {
      INTERESTING(lDebug ? "BSD-style(3)" : "BSD-style");
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_4)) {
    if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(4)" : "BSD");
    }
    else {
      INTERESTING(lDebug ? "BSD-style(4)" : "BSD-style");
    }
    lmem[_fBSD] = 1;
  }
  /*
   * FIX-ME: this license text explicitly mentions "for no-profit", and as
   * such it should list it in the license-summary, yes?
   */
  else if (INFILE(_LT_BSD_5)) {
    if (!lmem[_mPYTHON] && INFILE(_CR_PYTHON)) {
      INTERESTING(lDebug ? "Python(2)" : "Python-2.0");
      lmem[_mPYTHON] = 1;
    }
    else if (INFILE(_CR_USL_EUR)) {
      INTERESTING(lDebug ? "USLE(1)" : "USL-Europe");
    }
    else if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(5)" : "BSD");
    }
    else {
      INTERESTING(lDebug ? "BSD-style(5)" : "BSD-style");
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_6)) {
    if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(6)" : "BSD");
    }
    else if (INFILE(_LT_MIT_MODERN_VARIANT)) {
      INTERESTING("MIT-Modern-Variant");
    }
    else {
      INTERESTING(lDebug ? "BSD-style(6)" : "BSD-style");
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_7)) {
    if (HASTEXT(_LT_MAKEINDEX_1, 0) && HASTEXT(_LT_MAKEINDEX_2, 0)) {
      INTERESTING("MakeIndex");
    }
    else if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(7)" : "BSD");
    }
    else {
      INTERESTING(lDebug ? "BSD-style(7)" : "BSD-style");
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_8)) {
    if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(8)" : "BSD");
    }
    /* The PostgreSQL license under any copyright holder */
    else if (INFILE(_LT_POSTGRES_BODY)) {
      INTERESTING("PostgreSQL");
    }
    else {
      INTERESTING(lDebug ? "BSD-style(8)" : "BSD-style");
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_9)) {
    if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(9)" : "BSD");
    }
    else {
      INTERESTING(lDebug ? "BSD-style(8)" : "BSD-style");
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_10)) {
    if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(10)" : "BSD");
    }
    else {
      INTERESTING(lDebug ? "BSD-style(9)" : "BSD-style");
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_11)) {
    if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(11)" : "BSD");
    }
    else if (INFILE(_LT_WHISTLE)) {
      INTERESTING("Whistle-Communications");
    }
    else {
      INTERESTING(lDebug ? "BSD-style(10)" : "BSD-style");
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_12)) {
    if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(12)" : "BSD");
    }
    else if (INFILE(_LT_SOFTFLOAT_2_0)) {
      INTERESTING("SoftFloat-Legal-Notice-2.0");
    }
    else {
      INTERESTING(lDebug ? "BSD-style(11)" : "BSD-style");
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_13)) {
    if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(13)" : "BSD");
    }
    else {
      INTERESTING(lDebug ? "BSD-style(12)" : "BSD-style");
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_NONC)) {
    if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(NonC)" : "BSD.non-commercial");
    }
    else {
      INTERESTING(lDebug ? "BSD-style(NonC)" : "Non-commercial");
    }
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_SPDX_BSD_3_Clause_Clear)) {
    INTERESTING("BSD-3-Clause-Clear");
  }
  else if (INFILE(_SPDX_BSD_3_Clause_No_Nuclear_License_2014)) {
    INTERESTING("BSD-3-Clause-No-Nuclear-License-2014");
  }
  else if (INFILE(_SPDX_BSD_3_Clause_No_Nuclear_License)) {
    INTERESTING("BSD-3-Clause-No-Nuclear-License");
  }
  else if (INFILE(_SPDX_BSD_3_Clause_No_Nuclear_Warranty)) {
    INTERESTING("BSD-3-Clause-No-Nuclear-Warranty");
  }
  else if (INFILE(_SPDX_BSD_3_Clause_Attribution)) {
    INTERESTING("BSD-3-Clause-Attribution");
  }
  else if (INFILE(_SPDX_BSD_3_Clause_LBNL)) {
    INTERESTING("BSD-3-Clause-LBNL");
  }
  else if (INFILE(_SPDX_BSD_3_Clause_Open_MPI)) {
    INTERESTING("BSD-3-Clause-Open-MPI");
  }
  else if (INFILE(_LT_BSD_3_CLAUSE_NO_MILITARY_LICENSE)) {
    INTERESTING("BSD-3-Clause-No-Military-License");
  }
  else if (INFILE(_LT_BSD_3_CLAUSE_NO_NUCLEAR_WARRANTY)) {
    INTERESTING("BSD-3-Clause-No-Nuclear-Warranty");
  }
  else if (INFILE(_LT_NET_SNMP)) {
    INTERESTING("Net-SNMP");
  }
  else if (INFILE(_LT_BSD_3_CLAUSE_NO_NUCLEAR_LICENSE_2014)) {
    INTERESTING("BSD-3-Clause-No-Nuclear-License-2014");
  }
  else if (INFILE(_LT_BSD_3_CLAUSE_NO_NUCLEAR_LICENSE)) {
    INTERESTING("BSD-3-Clause-No-Nuclear-License");
  }
  else if (INFILE(_SPDX_BSD_3_Clause)) {
    INTERESTING("BSD-3-Clause");
  }
  else if (INFILE(_PHR_BSD_3_CLAUSE_1) || INFILE(_PHR_BSD_3_CLAUSE_2) || INFILE(_PHR_BSD_3_CLAUSE_3) || INFILE(_PHR_BSD_3_CLAUSE_4)) {
    INTERESTING(lDebug ? "BSD(phr1/2)" : "BSD-3-Clause");
  }
  /* SPDX deprecated BSD-2-Clause-NetBSD as identical to BSD-2-Clause */
  else if (INFILE(_LT_BSD_2_CLAUSE_NETBSD)) {
    INTERESTING("BSD-2-Clause");
  }
  else if (INFILE(_SPDX_BSD_2_Clause_FreeBSD)) {
    INTERESTING("BSD-2-Clause-FreeBSD");
  }
  else if (INFILE(_SPDX_BSD_2_Clause_NetBSD)) {
    INTERESTING("BSD-2-Clause");
  }
  else if (INFILE(_SPDX_BSD_2_Clause_Patent)) {
    INTERESTING("BSD-2-Clause-Patent");
  }
  else if (INFILE(_SPDX_BSD_2_Clause_Views)) {
    INTERESTING("BSD-2-Clause-Views");
  }
  else if (INFILE(_SPDX_BSD_2_Clause_1)) {
    INTERESTING("BSD-2-Clause");
  }
  else if (INFILE(_SPDX_BSD_2_Clause_2)) {
    INTERESTING("BSD-2-Clause");
  }
  else if (INFILE(_PHR_BSD_2_CLAUSE_1)
        || INFILE(_PHR_BSD_2_CLAUSE_2)
        || INFILE(_PHR_BSD_2_CLAUSE_3)
        || INFILE(_PHR_BSD_2_CLAUSE_4)
        || INFILE(_PHR_BSD_2_CLAUSE_5)
        || INFILE(_PHR_BSD_2_CLAUSE_6)
        || INFILE(_PHR_BSD_2_CLAUSE_7)) {
    INTERESTING(lDebug ? "BSD(phr1/2/3/4/5/6)" : "BSD-2-Clause");
  }
  else if (INFILE(_SPDX_BSD_4_Clause_UC)) {
    INTERESTING("BSD-4-Clause-UC");
  }
  else if (INFILE(_SPDX_BSD_4_Clause)) {
    INTERESTING("BSD-4-Clause");
  }
  else if (INFILE(_PHR_BSD_4_CLAUSE_1)) {
    INTERESTING(lDebug ? "BSD-4-Clause(phr1)" : "BSD-4-Clause");
  }
  else if (INFILE(_PHR_BSD_CLEAR_1)) {
    INTERESTING(lDebug ? "BSD-Clear(phr1)" : "BSD-3-Clause-Clear");
  }
  else if (INFILE(_LT_BSD_NUMPY_TERMS)) {
    INTERESTING("BSD-3-Clause");
  }
  else if (INFILE(_PHR_BSD_3_CLAUSE_LBNL)) {
    INTERESTING("BSD-3-Clause-LBNL");
  }
  else if (INFILE(_SPDX_BSD_Protection)) {
    INTERESTING("BSD-Protection");
  }
  else if (INFILE(_SPDX_BSD_Source_Code)) {
    INTERESTING("BSD-Source-Code");
  }
  else if (INFILE(_SPDX_BSD_1_Clause)) {
    INTERESTING("BSD-1-Clause");
  }
  else if (INFILE(_PHR_0BSD)) {
    INTERESTING("0BSD");
  }
  else if (INFILE(_LT_BSDref1)) {
    INTERESTING(lDebug ? "BSD(ref1)" : "BSD");
  }
  else if (INFILE(_LT_BSDref2)) {
    INTERESTING(lDebug ? "BSD(ref2)" : "BSD");
  }
  else if (INFILE(_LT_BSDref3)) {
    INTERESTING(lDebug ? "BSD(ref3)" : "BSD");
  }
  else if (INFILE(_LT_BSDref4)) {
    INTERESTING(lDebug ? "BSD(ref4)" : "BSD");
  }
  else if (INFILE(_LT_BSDref5)) {
    INTERESTING(lDebug ? "BSD(ref5)" : "BSD");
  }
  else if (INFILE(_LT_BSDref6)) {
    INTERESTING(lDebug ? "BSD(ref6)" : "BSD");
  }
  else if (INFILE(_LT_BSDref7)) {
    INTERESTING(lDebug ? "BSD(ref7)" : "BSD");
  }
  else if (INFILE(_LT_BSDref8)) {
    INTERESTING(lDebug ? "BSD(ref8)" : "BSD");
  }
  else if (INFILE(_LT_BSDref9)) {
    INTERESTING(lDebug ? "BSD(ref9)" : "BSD");
  }
  else if (INFILE(_LT_BSDref10)) {
    INTERESTING(lDebug ? "BSD(ref10)" : "BSD");
  }
  else if (INFILE(_LT_BSDref11)) {
    INTERESTING(lDebug ? "BSD(ref11)" : "BSD");
  }
  else if (INFILE(_LT_BSDref12) || HASTEXT(_LT_BSDref13, REG_EXTENDED)) {
    INTERESTING(lDebug ? "BSD(ref12)" : "BSD-3-Clause");
  }
  else if (URL_INFILE(_URL_BSD_1) || URL_INFILE(_URL_BSD_2)) {
    INTERESTING(lDebug ? "BSD(url)" : "BSD");
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSDref14)) {
    INTERESTING(lDebug ? "BSD(ref14)" : "BSD");
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSDref15)) {
    INTERESTING(lDebug ? "BSD(ref15)" : "BSD");
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSDSTYLEref1)) {
    INTERESTING(lDebug ? "BSD-st(1)" : "BSD-style");
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSDSTYLEref2)) {
    INTERESTING(lDebug ? "BSD-st(2)" : "BSD-style");
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSDSTYLEref4)) {
    INTERESTING(lDebug ? "BSD-st(4)" : "BSD-style");
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSDSTYLEref3)) {
    INTERESTING(lDebug ? "BSD-st(3)" : "BSD-style");
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_LT_BSD_HTMLAREA_1) || INFILE(_LT_BSD_HTMLAREA_2)) {
    INTERESTING(lDebug ? "BSD-htmlArea" : "BSD-3-Clause");
    lmem[_fBSD] = 1;
  }
  else if (INFILE(_FILE_BSD1) || INFILE(_FILE_BSD2)) {
    INTERESTING(lDebug ? "BSD(deb)" : "BSD");
  }
  else if (INFILE(_CR_BSD_PERSONAL)) {
    INTERESTING("BSD");
  }
  cleanLicenceBuffer();
  /*
   * Aptana public license (based on MPL)
   */
  if (INFILE(_LT_APTANA)) {
    if (INFILE(_TITLE_APTANA_V10)) {
      INTERESTING("Aptana-1.0");
    }
    else {
      INTERESTING("Aptana");
    }
    lmem[_mMPL] = 1;
    lmem[_mAPTANA] = 1;
  }
  /*
   * PHP variants
   */
  if (!lmem[_mPHP] && (INFILE(_LT_PHP) || INFILE(_TITLE_PHP301)
      || INFILE(_TITLE_PHP30))) {
    if (INFILE(_TITLE_PHP301)) {
      INTERESTING(lDebug ? "PHP(v3.01#2)" : "PHP-3.01");
    }
    else if (INFILE(_TITLE_PHP30)) {
      INTERESTING(lDebug ? "PHP(v3.0#2)" : "PHP-3.0");
    }
    else if (INFILE(_TITLE_PHP202)) {
      INTERESTING(lDebug ? "PHP(v2.02#3)" : "PHP-2.02");
    }
    else if (INFILE(_CR_PHP)) {
      INTERESTING(lDebug ? "PHP(1)" : "PHP");
    }
    else {
      INTERESTING("PHP-style");
    }
    lmem[_mPHP] = 1;
  }
  else if (!lmem[_mPHP] && INFILE(_LT_PHP_V301_1)) {
    INTERESTING("PHP-3.01");
    lmem[_mPHP] = 1;
  }
  else if (!lmem[_mPHP] && INFILE(_LT_PHP_V30_1)) {
    INTERESTING("PHP-3.0");
    lmem[_mPHP] = 1;
  }
  else if (!lmem[_mPHP] && INFILE(_LT_PHP_V30_2)) {
    INTERESTING("PHP-3.0");
    lmem[_mPHP] = 1;
  }
  else if (!lmem[_mPHP] && INFILE(_LT_PHPref1)) {
    if (INFILE(_PHR_PHP_V301)) {
      INTERESTING(lDebug ? "PHP(ref-3.01)" : "PHP-3.01");
    }
    else if (INFILE(_PHR_PHP_V20)) {
      INTERESTING(lDebug ? "PHP(ref-2.0)" : "PHP-2.0");
    }
    else {
      INTERESTING(lDebug ? "PHP(ref)" : "PHP");
    }
    lmem[_mPHP] = 1;
  }
  else if (!lmem[_mPHP] && URL_INFILE(_URL_PHP)) {
    INTERESTING(lDebug ? "PHP(url)" : "PHP");
    lmem[_mPHP] = 1;
  }
  else if (INFILE(_LT_PHP_ref)) {
    INTERESTING(lDebug ? "PHP(2)" : "PHP");
    lmem[_mPHP] = 1;
  }
  cleanLicenceBuffer();
  /*
   * Licenses between here and all the GPL/LGPL/GFDL/FSF checks (below) MUST
   * be tested PRIOR to checking GPL/FSF and friends
   */
  if ((INFILE(_CR_EASYSW) || INFILE(_TITLE_CUPS)) && INFILE(_LT_CUPS)) {
    if (INFILE(_LT_CUPS_COMMERCIAL)) {
      INTERESTING("CUPS-EULA");
    }
    else {
      INTERESTING("CUPS");
    }
    lmem[_mCUPS] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HACKTIVISMO)) {
    INTERESTING("Hacktivismo");
    lmem[_mGPL] = 1;        /* don't look for GPL references */
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NESSUS) && INFILE(_TITLE_NESSUS)) {
    INTERESTING("NESSUS-EULA");
    lmem[_mLGPL] = 1;       /* don't look for LGPL references */
    lmem[_mGPL] = 1;
  }
  cleanLicenceBuffer();
  /*
   * Oracle
   */
  if (INFILE(_LT_ORACLE_PROTO) && INFILE(_TITLE_ORACLE_PROTO)) {
    INTERESTING(lDebug ? "Oracle(proto)" : "Oracle-EULA");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_ORACLE_DEVEL) && INFILE(_TITLE_ORACLE_DEVEL)) {
    INTERESTING(lDebug ? "Oracle(dev)" : "Oracle-Dev");
  }
  else if (URL_INFILE(_URL_ORACLE_BERKELEY_DB)) {
    INTERESTING(lDebug ? "URL_ORACLE_BERKELEY_DB" : "Oracle-Berkeley-DB");
  }
  /* "berkeley" alone falls through to _MIN_BSD */
  else if (INFILE(_TITLE_BERKELEY_DB_PRODUCT) || INFILE(_LT_BERKELEY_DB_REF)) {
    INTERESTING("Oracle-Berkeley-DB");
  }
  cleanLicenceBuffer();
  /*
   * DB License
   */
  if (INFILE(_LT_DATABRICKS_RESTRICTED)) {
    INTERESTING("Databricks-DB-License");
  }
  cleanLicenceBuffer();
  /*
   * CeCILL
   * According to digikam-0.9.4/digikam/libs/greycstoration/CImg.h:
   * The CeCILL-C (C_V1) license is close to the GNU LGPL
   * The CeCILL (V2.0) license is compatible with the GNU GPL
   */
  if (INFILE(_TITLE_CECILL_V11_2) || INFILE(_SPDX_CECILL_11)) {
    INTERESTING(lDebug ? "CeCILL_v1.1(#2)" : "CECILL-1.1");
    lmem[_mGPL] = lmem[_mLGPL] = 1;
  }
  else if (INFILE(_TITLE_CECILL_B) || INFILE(_TITLE_CECILL_B1) || INFILE(_SPDX_CECILL_B)) {
    INTERESTING("CECILL-B");
  }
  else if (INFILE(_TITLE_CECILL_C) || INFILE(_TITLE_CECILL_C1) || INFILE(_SPDX_CECILL_C)) {
    INTERESTING("CECILL-C");
  }
  else if (INFILE(_LT_CECILL_DUALref)) {
    INTERESTING("CECILL-dual");
    lmem[_mGPL] = lmem[_mLGPL] = 1;
  }
  else if (INFILE(_SPDX_CECILL_10)) {
    INTERESTING("CECILL-1.0");
  }
  else if (INFILE(_SPDX_CECILL_21)) {
    INTERESTING("CECILL-2.1");
  }
  else if (INFILE(_LT_CECILL_2_ref) || INFILE(_SPDX_CECILL_20)) {
    INTERESTING("CECILL-2.0");
  }
  else if (INFILE(_LT_CECILL_ref2)) {
    INTERESTING("CECILL");
  }
  else if (INFILE(_LT_CECILL_B_ref)) {
    INTERESTING("CECILL-B");
  }
  else if (INFILE(_LT_CECILL_ref) || INFILE(_LT_CECILL_ref1)) {
    if (URL_INFILE(_URL_CECILL_C_V11)) {
      INTERESTING(lDebug ? "CeCILL_v1.1(url)" : "CECILL-1.1");
    }
    else if (URL_INFILE(_URL_CECILL_C_V1)) {
      INTERESTING(lDebug ? "CeCILL_v1(url)" : "CECILL-1.0");
    }
    else if (URL_INFILE(_URL_CECILL_V2)) {
      INTERESTING(lDebug ? "CeCILL_v2(url)" : "CECILL-2.0");
    }
    else if (URL_INFILE(_URL_CECILL)) {
      INTERESTING(lDebug ? "CeCILL(url)" : "CECILL");
    }
    else {
      INTERESTING(lDebug ? "CeCILL(#3)" : "CECILL");
    }
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_CECILL_1)) {
    if (INFILE(_TITLE_CECILL_V10)) {
      INTERESTING(lDebug ? "CeCILL_v1.0(#1)" : "CECILL-1.0");
    }
    else if (INFILE(_TITLE_CECILL_V20)) {
      INTERESTING(lDebug ? "CeCILL_v2.0(#1)" : "CECILL-2.0");
    }
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_CECILL_2) || INFILE(_TITLE_CECILL1) || INFILE(_TITLE_CECILL2)) {
    if (INFILE(_TITLE_CECILL_V10)) {
      INTERESTING(lDebug ? "CeCILL_v1.0(#2)" : "CECILL-1.0");
    }
    else if (INFILE(_TITLE_CECILL_V11)) {
      INTERESTING(lDebug ? "CeCILL_v1.1(#1)" : "CECILL-1.1");
    }
    else if (INFILE(_TITLE_CECILL_V20)) {
      INTERESTING(lDebug ? "CeCILL_v2.0(#2)" : "CECILL-2.0");
    }
    else {
      INTERESTING(lDebug ? "CeCILL(#2)" : "CECILL");
    }
    lmem[_mGPL] = 1;
  }
  cleanLicenceBuffer();
  /*
   * Monash University
   */
  if (INFILE(_CR_UMONASH) && INFILE(_LT_UMONASH)) {
    INTERESTING("U-Monash");
    if (INFILE(_PHR_GPL_NO_MORE)) {
      lmem[_mGPL] = 1;
    }
  }
  cleanLicenceBuffer();
  /* Open Font License   */
  /* Reserved font names come from the copyright line or the font notice */
  if (INFILE(_LT_OPEN_FONT_V10) || INFILE(_LT_OPEN_FONT_V10_1))
  {
    INTERESTING(INFILE(_PHR_OFL10_RFN) || INFILE(_PHR_OFL_WITH_RFN) ? "OFL-1.0-RFN" : "OFL-1.0");
    lmem[_fOFL] = 1;
  }
  else if (INFILE(_SPDX_OFL_10_no_RFN)) {
    INTERESTING("OFL-1.0-no-RFN");
  }
  else if (INFILE(_SPDX_OFL_10_RFN)) {
    INTERESTING("OFL-1.0-RFN");
  }
  else if (INFILE(_SPDX_OFL_10)) {
    INTERESTING("OFL-1.0");
  }
  else if (INFILE(_PHR_OPEN_FONT_V10_1) || INFILE(_PHR_OPEN_FONT_V10_2))
  {
    INTERESTING(INFILE(_PHR_OFL10_RFN) || INFILE(_PHR_OFL_WITH_RFN) ? "OFL-1.0-RFN" : "OFL-1.0");
    lmem[_fOFL] = 1;
  }
  else if (INFILE(_LT_OPEN_FONT_V11) || INFILE(_LT_OPEN_FONT_V11_1))
  {
    /* Reserved font names come from the copyright line */
    INTERESTING(INFILE(_PHR_OFL_WITH_RFN) ? "OFL-1.1-RFN" : "OFL-1.1");
    lmem[_fOFL] = 1;
  }
  else if (INFILE(_SPDX_OFL_11_no_RFN)) {
    INTERESTING("OFL-1.1-no-RFN");
  }
  else if (INFILE(_SPDX_OFL_11_RFN)) {
    INTERESTING("OFL-1.1-RFN");
  }
  else if (INFILE(_SPDX_OFL_11)) {
    INTERESTING("OFL-1.1");
  }
  else if (INFILE(_PHR_OPEN_FONT_V11_1) || INFILE(_PHR_OPEN_FONT_V11_2))
  {
    INTERESTING("OFL-1.1");
    lmem[_fOFL] = 1;
  }
  else if (INFILE(_TITLE_OFL_11) || URL_INFILE(_URL_OFL))
  {
    INTERESTING("OFL-1.1");
    lmem[_fOFL] = 1;
  }
  cleanLicenceBuffer();
  /* Simple Public License 2.0 */
  if (INFILE(_TITLE_SimPL_V2)) {
    INTERESTING("SimPL-2.0");
    lmem[_mGPL] = 1;
  }
  cleanLicenceBuffer();
  /* Leptonica license */
  if (INFILE(_TITLE_LEPTONICA) && INFILE(_LT_GNU_3)) {
    INTERESTING("Leptonica");
  }
  cleanLicenceBuffer();
  if (!lmem[_mGPL]) {
  if (INFILE(_LT_SPLUNK_SLA)) {
    INTERESTING("Splunk");
  }
  else if (INFILE(_LT_SLF4J_2008)) {
    INTERESTING("SLF4J-2008");
  }
  else if (INFILE(_LT_SHAVLIK_EULA)) {
    INTERESTING("Shavlik-Technologies");
  }
  else if (INFILE(_LT_OPENSSL_EXCEPTION_LGPL)) {
    INTERESTING("OpenSSL-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_NPSL_EXCEPTION_0_93)) {
    INTERESTING("Nmap-NPSL-Exception-0.93");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_NVIDIA_CUDA_SUPPLEMENT_2020)) {
    INTERESTING("NVIDIA-CUDA-Supplement-2020");
  }
  else if (INFILE(_LT_NERO_EULA)) {
    INTERESTING("Nero");
  }
  else if (INFILE(_LT_MINI_XML)) {
    INTERESTING("mxml-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_MEDIAINFO_LIB)) {
    INTERESTING("MediaInfoLib");
  }
  else if (INFILE(_LT_LZMA_SDK_9_22)) {
    INTERESTING("LZMA-SDK-9.22");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_LIBCAP)) {
    INTERESTING("libcap");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_LGPL_3_0_CYGWIN)) {
    INTERESTING("Cygwin-linking-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_3_0_OPENBD)) {
    INTERESTING("OpenBD-exception-3.0");
    /* The project states its grant as "distributed under the GNU GPL" */
    if (NOT_INFILE(_PHR_GPL_ONLY_GRANT_NOTICE) && NOT_INFILE(_PHR_GPL_UNVERSIONED_GRANT)) {
      lmem[_mGPL] = 1;
    }
  }
  /* The mif exception text, after an older address */
  else if (INFILE(_LT_GPL_2_0_ISO_CPP) && INFILE(_PHR_LIBRARY_FILE_EXCEPTION)) {
    INTERESTING("mif-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_ICE)) {
    INTERESTING("Ice-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_DUAL_COMMERCIAL_GPL)) {
    INTERESTING("Dual-Commercial-GPL");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_COSLI)) {
    INTERESTING("COSLi");
  }
  else if (INFILE(_LT_CC_GPL_2_0_PT)) {
    INTERESTING("CC-GPL-2.0-PT");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_BACULA_EXCEPTION)) {
    INTERESTING("Bacula-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_ADA_LINKING_EXCEPTION)) {
    INTERESTING("GNAT-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_3DSLICER_1_0)) {
    INTERESTING("3D-Slicer-1.0");
  }
  else if (INFILE(_LT_AC3FILTER)) {
    INTERESTING("AC3Filter");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_ACRONAME_BDK)) {
    INTERESTING("Acroname-BDK");
  }
  else if (INFILE(_LT_ACTIVESTATE_KOMODO_EDIT)) {
    INTERESTING("ActiveState-Komodo-Edit");
  }
  else if (INFILE(_LT_ADI_BSD)) {
    INTERESTING("ADI-BSD");
  }
  else if (INFILE(_LT_ADOBE_INDESIGN_SDK)) {
    INTERESTING("Adobe-InDesign-SDK");
  }
  else if (INFILE(_LT_AGPL_3_0_BACULA)) {
    INTERESTING("Bacula-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_ALFRESCO_EXCEPTION_0_5)) {
    INTERESTING("Alfresco-FLOSS-Exception-v0.5");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_AMLOGIC_LINUX_FIRMWARE)) {
    INTERESTING("Amlogic-Linux-Firmware");
  }
  else if (INFILE(_LT_APACHE_PATENT_EXCEPTION)) {
    INTERESTING("mxml-exception");
  }
  else if (INFILE(_LT_APL_1_1)) {
    INTERESTING("APL-1.1");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_APTANA_EXCEPTION_3_0)) {
    INTERESTING("Aptana-exception-3.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_ASLP)) {
    INTERESTING("Artop-ASLP");
  }
  else if (INFILE(_LT_ASLR)) {
    INTERESTING("Artop-ASLR");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_ATMOSPHERE_0_4)) {
    INTERESTING("atmosphere");
  }
  else if (INFILE(_LT_AUTOCONF_SIMPLE_EXCEPTION)) {
    INTERESTING("Autoconf-exception-generic-3.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_AUTOOPTS_EXCEPTION_2_0)) {
    INTERESTING("AutoOpts-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_AVISYNTH_C_INTERFACE_EXCEPTION)) {
    INTERESTING("Avisynth-C-Interface-Exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_AVISYNTH_LINKING_EXCEPTION)) {
    INTERESTING("Avisynth-Linking-Exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_BASH_EXCEPTION_GPL)) {
    INTERESTING("Bash-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_BIGDIGITS)) {
    INTERESTING("BigDigits");
  }
  else if (INFILE(_LT_BOHL_0_2)) {
    INTERESTING("BOHL-0.2");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_BRIAN_GLADMAN_DUAL)) {
    INTERESTING("Brian-Gladman-3-Clause");
  }
  else if (INFILE(_LT_BROADCOM_DUAL)) {
    INTERESTING("Broadcom-Dual-GPL-Commercial");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_BROADCOM_LINKING_EXCEPTION_2_0) &&
      NOT_INFILE(_LT_GPL_2_0_BROADCOM_LINKING)) {
    INTERESTING("Broadcom-Linking-Exception-2.0");
  }
  else if (INFILE(_LT_BSD_MYLEX)) {
    INTERESTING("BSD-Mylex");
  }
  else if (INFILE(_LT_BSD_PROTECTION)) {
    INTERESTING("BSD-Protection");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_BSD_TOP_GPL_ADDITION)) {
    INTERESTING("BSD-3-Clause-with-GPL-reference");
  }
  else if (INFILE(_LT_BSL_1_0)) {
    INTERESTING("BSL-1.0");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_BUSL_1_1)) {
    INTERESTING("BUSL-1.1");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_CC_LGPL_2_1_PT)) {
    INTERESTING("CC-LGPL-2.1-PT");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_CCRC_1_0)) {
    INTERESTING("Common-Cure-Rights-Commitment-v1.0");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_CLASSWORLDS)) {
    INTERESTING("Plexus");
  }
  else if (INFILE(_LT_CLAUSE_6_EXCEPTION_LGPL_2_1)) {
    INTERESTING("polyparse-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_COLT)) {
    INTERESTING("Colt");
  }
  else if (INFILE(_LT_CONCURSIVE_PL_1_0)) {
    INTERESTING("Concursive-Public-1.0");
  }
  else if (INFILE(_LT_CUPS_APPLE_OS_EXCEPTION)) {
    INTERESTING("CUPS-Apple-OS-Exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_CUPS_2)) {
    INTERESTING("CUPS");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_CVWL)) {
    INTERESTING("Collaborative-Virtual-Workspace");
  }
  else if (INFILE(_LT_CYGWIN_EXCEPTION_LGPL_3_0_PLUS)) {
    INTERESTING("Cygwin-linking-exception");
    GPL_UNLESS_GRANTED();
    LGPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_CYPRESS_LINUX_FIRMWARE)) {
    INTERESTING("Cypress-Linux-Firmware");
  }
  else if (INFILE(_LT_DEFENSIVE_PATENT_1_1)) {
    INTERESTING("Defensive-Patent-v1.1");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_DIGIA_QT_EXCEPTION_LGPL_2_1)) {
    INTERESTING("Qt-LGPL-exception-1.1");
    GPL_UNLESS_GRANTED();
    LGPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_PLEXUS)) {
    INTERESTING("Plexus");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_DPL_1_1)) {
    INTERESTING("DPL-1.1");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_DUAL_BSD_GPL)) {
    INTERESTING("Dual-BSD-GPL");
  }
  else if (INFILE(_LT_DUNE_EXCEPTION)) {
    INTERESTING("DUNE-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_ECLIPSE_SUA_2002)) {
    INTERESTING("Eclipse-Foundation-Software-User-2002");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_ECLIPSE_SUA_2003)) {
    INTERESTING("Eclipse-Foundation-Software-User-2003");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_ECLIPSE_SUA_2004)) {
    INTERESTING("Eclipse-Foundation-Software-User-2004");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_ECLIPSE_SUA_2005)) {
    INTERESTING("Eclipse-Foundation-Software-User-2005");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_ECLIPSE_SUA_2010)) {
    INTERESTING("Eclipse-Foundation-Software-User-2010");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_ECLIPSE_SUA_2011)) {
    INTERESTING("Eclipse-Foundation-Software-User-2011");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_ECLIPSE_SUA_2014_11)) {
    INTERESTING("Eclipse-Foundation-Software-User-2014-11");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_ECLIPSE_SUA_2014)) {
    INTERESTING("Eclipse-Foundation-Software-User-2014");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_ECLIPSE_SUA_2017)) {
    INTERESTING("Eclipse-Foundation-Software-User-2017");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_EKIGA_EXCEPTION_2_0_PLUS)) {
    INTERESTING("ekiga-exception-2.0-or-later");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_ELIB_GPL)) {
    INTERESTING("GPL-Elib");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_EMIT)) {
    INTERESTING("Enhanced-MIT");
  }
  else if (INFILE(_LT_EMX_LIBRARY)) {
    INTERESTING("EMX-Library");
  }
  else if (INFILE(_LT_EPO_OSL_2005_1)) {
    INTERESTING("EPO-OSL");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_ERRBOT_EXCEPTION)) {
    INTERESTING("Errbot-exception");
  }
  else if (INFILE(_LT_OML)) {
    INTERESTING("OML");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_FLOWPLAYER_GPL_3_0)) {
    INTERESTING("Flowplayer-GPL-3.0-only");
    lmem[_mGPL] = 1;
  }
  /* This clause is copied from MPL, so the FreeImage title is required too */
  else if (INFILE(_LT_FREEIMAGE) && INFILE(_TITLE_FREEIMAGE_PL)) {
    INTERESTING("FreeImage");
    lmem[_mGPL] = 1;
    lmem[_mMPL] = 1;
  }
  else if (INFILE(_LT_FREEMARKER)) {
    INTERESTING("FreeMarker");
  }
  else if (INFILE(_LT_GCC_COMPILER_EXCEPTION_2_0)) {
    INTERESTING("GCC-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GCC_EXCEPTION_3_0)) {
    INTERESTING("GCC-exception-3.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GENODE_AGPL_3_0_EXCEPTION)) {
    INTERESTING("Genode-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GEOSERVER_EXCEPTION_2_0_PLUS)) {
    INTERESTING("geoserver-exception-2.0-or-later");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GHOSTSCRIPT_1988)) {
    INTERESTING("Ghostscript-General-Public-1988");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_GNU_EMACS_GPL_1988)) {
    INTERESTING("GNU-emacs-General-Public-1988");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_GPL_2_0_ADAPTEC)) {
    INTERESTING("GPL-2.0-plus-Adaptec-conditions");
    lmem[_mGPL] = 1;
  }
  /* the footprint is a plain GPL notice */
  else if (INFILE(_LT_GPL_2_0_AUTOOPTS) && INFILE(_TEXT_AUTOOPTS)) {
    INTERESTING("AutoOpts-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_BISON_2_2)) {
    INTERESTING("Bison-exception-2.2");
    GPL_UNLESS_GRANTED();
  }
  /* Bison-exception-1.24 is reported with the other exceptions */
  else if (INFILE(_LT_GPL_2_0_BISON)) {
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_BROADCOM_LINKING)) {
    INTERESTING("Broadcom-Linking-Exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  /* The footprint is a plain GPL notice; the exception must name libcygwin */
  else if (INFILE(_LT_GPL_2_0_CYGWIN) && INFILE(_PHR_CYGWIN_EXCEPTION_2_0)) {
    INTERESTING("Cygwin-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_DJVU)) {
    INTERESTING("GPL-2.0-with-DjVu-Patent-Grant");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_FREERTOS)) {
    INTERESTING("freertos-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_GCC_COMPILER_EXCEPTION)) {
    INTERESTING("GCC-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_GLIBC)) {
    INTERESTING("mif-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_GUILE)) {
    INTERESTING("linking-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_INDEPENDENT_MODULE_LINKING)) {
    INTERESTING("Classpath-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_IOLIB)) {
    INTERESTING("IOLib-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_JAVASCRIPT)) {
    INTERESTING("Javascript-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_KERNEL)) {
    INTERESTING("Linux-syscall-note");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_KOTEROV)) {
    INTERESTING("GPL-2.0-with-Dmitry-Koterov-additions");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_GPL_2_0_LIBGIT2)) {
    INTERESTING("GCC-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_LIBRARY)) {
    INTERESTING("Classpath-exception-2.0");
    /* The project states its grant as "distributed under the GNU GPL" */
    if (NOT_INFILE(_PHR_GPL_ONLY_GRANT_NOTICE) && NOT_INFILE(_PHR_GPL_UNVERSIONED_GRANT)) {
      lmem[_mGPL] = 1;
    }
  }
  else if (INFILE(_LT_GPL_2_0_LIBTOOL)) {
    INTERESTING("Libtool-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_LMBENCH)) {
    INTERESTING("LMBench-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_MYSQL_CONNECTOR_ODBC)) {
    INTERESTING("MySQL-Connector-ODBC-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_MYSQL_FLOSS)) {
    INTERESTING("mysql-floss-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_OPENJDK)) {
    INTERESTING("Classpath-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_ORACLE_MYSQL_FOSS)) {
    INTERESTING("Oracle-foss-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_ORACLE_OPENJDK)) {
    INTERESTING("Classpath-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_PLUS_EKIGA)) {
    INTERESTING("ekiga-exception-2.0-or-later");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_PLUS_SYNTEXT)) {
    INTERESTING("syntext-serna-exception-1.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_PROGUARD)) {
    INTERESTING("ProGuard-exception-2.0");
    /* The project states its grant as "distributed under the GNU GPL" */
    if (NOT_INFILE(_PHR_GPL_ONLY_GRANT_NOTICE) && NOT_INFILE(_PHR_GPL_UNVERSIONED_GRANT)) {
      lmem[_mGPL] = 1;
    }
  }
  /* The footprint is a plain GPL notice; the exception must name Qt */
  else if (INFILE(_LT_GPL_2_0_QT_QCA) && INFILE(_PHR_QT_QCA_LINK)) {
    INTERESTING("Qt-QCA-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_REDHAT)) {
    INTERESTING("389-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_RRDTOOL_FLOSS)) {
    INTERESTING("RRDtool-FLOSS-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_2_0_UBOOT)) {
    INTERESTING("u-boot-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_3_0_BISON)) {
    INTERESTING("Bison-exception-2.2");
    GPL_UNLESS_GRANTED();
  }
  /* The footprint is a plain GPL notice; the exception must name libcygwin */
  else if (INFILE(_LT_GPL_3_0_CYGWIN) && INFILE(_PHR_CYGWIN_EXCEPTION_3_0)) {
    INTERESTING("Cygwin-exception-3.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_3_0_FONT)) {
    INTERESTING("Font-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  /* This text fills in the linking-source template twice */
  else if (INFILE(_LT_OPENSC_OPENSSL_OPENPACE_EXCEPTION_GPL)) {
    INTERESTING("opensc-openssl-openpace-exception");
    GPL_UNLESS_GRANTED();
  }
  /* The 389 wording names OpenSSL and has its own source clause */
  else if (INFILE(_LT_GPL_3_0_389_DS_BASE)) {
    INTERESTING("GPL-3.0-389-ds-base-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_3_0_LINKING_SOURCE_EXCEPTION)
      || (INFILE(_LT_GPL_3_0_LINKING) && INFILE(_PHR_GPL_3_0_LINKING_SOURCE))) {
    INTERESTING("GPL-3.0-linking-source-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_3_0_LINKING)) {
    INTERESTING("GPL-3.0-linking-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GPL_3_0_INTERFACE)) {
    INTERESTING("GPL-3.0-interface-exception");
    GPL_UNLESS_GRANTED();
  }
  /* an Affero base is reported by the AGPL path */
  else if (INFILE(_LT_GPL_3_0_PLUS_OPENSSL) && NOT_INFILE(_TEXT_AFFERO)) {
    INTERESTING("OpenSSL-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GSTREAMER_EXCEPTION_2_0)) {
    INTERESTING("GStreamer-exception-2008");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_GSTREAMER_EXCEPTION_2005)) {
    INTERESTING("GStreamer-exception-2005");
  }
  else if (INFILE(_LT_GSTREAMER_EXCEPTION_2008)) {
    INTERESTING("GStreamer-exception-2008");
  }
  else if (INFILE(_LT_GUILE_EXCEPTION_2_0)) {
    INTERESTING("harbour-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_HACOS_1_2)) {
    INTERESTING("HACOS-1.2");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_HP_ENTERPRISE_EULA)) {
    INTERESTING("HP-Enterprise");
  }
  else if (INFILE(_LT_HP_PROLIANT_ESSENTIALS)) {
    INTERESTING("hp-proliant-essentials");
  }
  else if (INFILE(_LT_HP_SOFTWARE_EULA)) {
    INTERESTING("HP-Software");
  }
  else if (INFILE(_LT_INDEPENDENT_MODULE_LINKING_EXCEPTION)) {
    INTERESTING("Independent-modules-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_INITIAL_DEVELOPER_PUBLIC)) {
    INTERESTING("Initial-Developer-Public");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_INTEL_BSD)) {
    INTERESTING("BSD-3-Clause-acpica");
  }
  else if (INFILE(_LT_INTEL_MASTER_EULA_SW_DEV_2016)) {
    INTERESTING("Intel-Master-for-SW-Dev-2016");
  }
  else if (INFILE(_LT_JAVASCRIPT_EXCEPTION_2_0)) {
    INTERESTING("Javascript-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_JBOSS_EULA)) {
    INTERESTING("JBoss");
  }
  else if (INFILE(_LT_JELURIDA_PUBLIC_1_1)) {
    INTERESTING("Jeulurida-Public-1.1");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_JPRS_OSCL_1_1)) {
    INTERESTING("JPRS-OSCL-1.1");
  }
  else if (INFILE(_LT_KDE_ACCEPTED_GPL)) {
    INTERESTING("KDE-Accepted-GPL");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_KDE_ACCEPTED_LGPL)) {
    INTERESTING("KDE-Accepted-LGPL");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_KFQF_ACCEPTED_GPL)) {
    INTERESTING("KFQF-Accepted-GPL");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_LDPC_1994)) {
    INTERESTING("LDPC-1994");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_LDPC_1997)) {
    INTERESTING("LDPC-1997");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_LDPC_1999)) {
    INTERESTING("LDPC-1999");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_LDPM_1998)) {
    INTERESTING("LDPM-1998");
    lmem[_mGPL] = 1;
  }
  /* The footprint is the LGPL grant itself, so the LGPL is reported too */
  else if (INFILE(_LT_LGPL_2_0_FLTK)) {
    INTERESTING("FLTK-exception");
  }
  else if (INFILE(_LT_LGPL_2_1_NOKIA_QT)) {
    INTERESTING("Nokia-Qt-exception-1.1");
    GPL_UNLESS_GRANTED();
    LGPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_LGPL_2_1_PLUS_LINKING)) {
    INTERESTING("linking-exception");
    GPL_UNLESS_GRANTED();
    LGPL_UNLESS_GRANTED();
  }
  /* The Digia wording limits the incorporated material by size */
  else if (INFILE(_LT_LGPL_2_1_QT_COMPANY)) {
    INTERESTING(INFILE(_PHR_DIGIA_QT_LGPL_SIZE_LIMIT) ? "Digia-Qt-LGPL-exception-1.1" : "Qt-LGPL-exception-1.1");
    GPL_UNLESS_GRANTED();
    LGPL_UNLESS_GRANTED();
  }
  /* The footprint is a plain LGPL notice; the exception must name RXTX */
  else if (INFILE(_LT_LGPL_2_1_RXTX) && INFILE(_PHR_RXTX_EXCEPTION)) {
    INTERESTING("RXTX-exception");
    GPL_UNLESS_GRANTED();
    LGPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_LGPL_3_PLUS_LINKING)) {
    INTERESTING("LGPL-3.0-linking-exception");
    GPL_UNLESS_GRANTED();
    LGPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_LGPL_3_0_ZEROMQ)) {
    INTERESTING("ZeroMQ-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_LIBERATION_FONT_EXCEPTION)) {
    INTERESTING("Liberation-Font-Exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_LIBWEBSOCKETS_EXCEPTION)) {
    INTERESTING("libwebsockets-exception");
    GPL_UNLESS_GRANTED();
    LGPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_LILIQ_R_1_1)) {
    INTERESTING("LiLiQ-R-1.1");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_LILIQ_RPLUS_1_1)) {
    INTERESTING("LiLiQ-Rplus-1.1");
    lmem[_mGPL] = 1;
  }
  /* NOTE: linking-exception-lgpl-3.0 text is identical to lgpl-3.0-linking-exception; unreachable */
  else if (INFILE(_LT_LLGPL)) {
    INTERESTING("LLGPL");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_LOSLA)) {
    INTERESTING("LOSLA");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_LZMA_SDK_2006)) {
    INTERESTING("LZMA-SDK-2006");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_LZMA_SDK_2008)) {
    INTERESTING("LZMA-SDK-2008");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_LZMA_SDK_ORIGINAL)) {
    INTERESTING("LZMA-SDK-Original");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_MADWIFI_DUAL)) {
    INTERESTING("MadWifi-Dual-BSD-GPL");
  }
  else if (INFILE(_LT_MAGPIE_EXCEPTION_1_0)) {
    INTERESTING("Magpie-exception-1.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_MAKE_HUMAN_EXCEPTION)) {
    INTERESTING("MakeHuman");
  }
  else if (INFILE(_LT_XEROX)) {
    INTERESTING("Xerox");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_MIT_NO_ADVERT_EXPORT_CONTROL)) {
    INTERESTING("HPND-export2-US");
  }
  else if (INFILE(_LT_MONETDB_1_1)) {
    INTERESTING("MonetDB-1.1");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_MS_NUGET)) {
    INTERESTING("MS-Nuget");
  }
  else if (INFILE(_LT_MS_VISUAL_STUDIO_CODE)) {
    INTERESTING("MS-Visual-Studio-Code");
  }
  else if (INFILE(_LT_MS_WINDOWS_OS_2018)) {
    INTERESTING("MS-Windows-OS-2018");
  }
  else if (INFILE(_LT_MYSQL_FLOSS_EXCEPTION_2_0)) {
    INTERESTING("mysql-floss-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_NANT_EXCEPTION_2_0_PLUS)) {
    INTERESTING("nant-exception-2.0-or-later");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_NETCAT)) {
    INTERESTING("Netcat");
  }
  else if (INFILE(_LT_NEXB_SSLA_1_1_0)) {
    INTERESTING("nexB-SSLA-1.1.0");
  }
  else if (INFILE(_LT_NICTA_EXCEPTION)) {
    INTERESTING("NICTA-Exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_NIELS_FERGUSON)) {
    INTERESTING("Niels-Ferguson");
  }
  else if (INFILE(_LT_OCAML_LGPL_LINKING_EXCEPTION)) {
    INTERESTING("OCaml-LGPL-linking-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_OPEN_DIAMETER)) {
    INTERESTING("Open-Diameter");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_OPENJDK_EXCEPTION)) {
    INTERESTING("OpenJDK-Exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_OPENMOTIF_EXCEPTION_2_0_PLUS)) {
    INTERESTING("openmotif-exception-2.0-or-later");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_OPENSSL_EXCEPTION_GPL_2_0_PLUS)) {
    INTERESTING("OpenSSL-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_OPERA_WIDGET_1_0)) {
    INTERESTING("Opera-Widget-1.0");
  }
  else if (INFILE(_LT_ORACLE_DEVTOOLS_VSNET_DEV)) {
    INTERESTING("oracle-devtools-vsnet-dev");
  }
  else if (INFILE(_LT_ORACLE_JAVA_EE_SDK_2010)) {
    INTERESTING("OTN-Developer-for-JAVA-EE-SDK");
  }
  else if (INFILE(_LT_OSET_PL_2_1)) {
    INTERESTING("OSET-PL-2.1");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_OSSN_3_0)) {
    INTERESTING("OSSN-3.0");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_OTHER_COPYLEFT)) {
    INTERESTING("Other-Copyleft-Licenses");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_OTN_DEV_DIST_2009)) {
    INTERESTING("OTN-2009");
  }
  else if (INFILE(_LT_OTN_DEV_DIST_2014)) {
    INTERESTING("OTN-2014");
  }
  else if (INFILE(_LT_OTN_DEV_DIST)) {
    INTERESTING("OTN");
  }
  else if (INFILE(_LT_OWAL_1_0)) {
    INTERESTING("Opera-Web-Applications-1.0");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_PAINT_NET)) {
    INTERESTING("Paint.NET");
  }
  else if (INFILE(_LT_PCRE)) {
    INTERESTING("PCRE");
  }
  else if (INFILE(_LT_PFTIJAH_1_1)) {
    INTERESTING("PfTijah-Public-1.1");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_POLITEPIX_PL_1_0)) {
    INTERESTING("Politepix-Public-1.0");
  }
  else if (INFILE(_LT_PS_OR_PDF_FONT_EXCEPTION_20170817)) {
    INTERESTING("PS-or-PDF-font-exception-20170817");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_PSUTILS)) {
    INTERESTING("psutils");
  }
  else if (INFILE(_LT_PYTHON_2_0_1)) {
    INTERESTING("Python-2.0.1");
  }
  else if (INFILE(_LT_QCAD_EXCEPTION_GPL)) {
    INTERESTING("QCAD-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_QT_COMMERCIAL_1_1)) {
    INTERESTING("Qt-Commercial-v1.1");
  }
  else if (INFILE(_LT_QT_KDE_LINKING_EXCEPTION)) {
    INTERESTING("Qt-KDE-linking-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_QT_QCA_EXCEPTION_2_0)) {
    INTERESTING("Qt-QCA-exception-2.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_QWT_1_0)) {
    INTERESTING("Qwt-1.0-Deprecated");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_RH_EULA_LGPL)) {
    INTERESTING("Red-Hat-LGPL-Based");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_RH_EULA_2)) {
    INTERESTING("Red-Hat");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_SANE_EXCEPTION_2_0_PLUS)) {
    INTERESTING("sane-exception-2.0-or-later");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_SENCHA_APP_FLOSS_EXCEPTION)) {
    INTERESTING("Sencha-GPL-3.0-Exception-for-Applications");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_SENCHA_COMMERCIAL_3_17)) {
    INTERESTING("Sencha-Software-v3.17");
  }
  else if (INFILE(_LT_SENCHA_COMMERCIAL_3_9)) {
    INTERESTING("Sencha-Software-3.9");
  }
  else if (INFILE(_LT_SENCHA_COMMERCIAL)) {
    INTERESTING("Sencha-Commercial-1.1");
  }
  else if (INFILE(_LT_SENCHA_DEV_FLOSS_EXCEPTION)) {
    INTERESTING("Sencha-GPL-3.0-Exception-for-Development");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_IMATIX)) {
    INTERESTING("iMatix");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_SGLIB)) {
    INTERESTING("Sglib");
  }
  else if (INFILE(_LT_SMAIL_GPL)) {
    INTERESTING("SMAIL-GPL");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_SMPPL)) {
    INTERESTING("SMPPL");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_SNIA)) {
    INTERESTING("SNIA");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_SPELL_CHECKER_EXCEPTION_LGPL_2_1_PLUS)) {
    INTERESTING("Spelling-Provider-LGPL-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_ST_MCD_2_0)) {
    INTERESTING("STMicro-Liberty-v2");
  }
  else if (INFILE(_LT_STATEWIZARD)) {
    INTERESTING("StateWizard");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_STRONGSWAN_EXCEPTION)) {
    INTERESTING("strongSwan-exception");
    GPL_UNLESS_GRANTED();
  }
  /* the footprint is the generic "special exception" opener */
  else if (INFILE(_LT_SUBCOMMANDER_EXCEPTION_2_0_PLUS)
      && INFILE(_TEXT_SUBCOMMANDER)) {
    INTERESTING("subcommander-exception-2.0-or-later");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_SWIG)) {
    INTERESTING("SWIG-Library");
  }
  else if (INFILE(_LT_SWL)) {
    INTERESTING("SWL");
  }
  else if (INFILE(_LT_SYNTEXT_SERNA_EXCEPTION_1_0)) {
    INTERESTING("syntext-serna-exception-1.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_TANUKI_COMMUNITY_SLA_1_0)) {
    INTERESTING("Tanuki-Community-1.0");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_TANUKI_COMMUNITY_SLA_1_1)) {
    INTERESTING("Tanuki-Community-1.1");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_TANUKI_COMMUNITY_SLA_1_2)) {
    INTERESTING("Tanuki-Community-1.2");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_TANUKI_COMMUNITY_SLA_1_3)) {
    INTERESTING("Tanuki-Community-1.3");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_TAPR_OHL_1_0) && NOT_INFILE(_TITLE_TAPR_NCL)) {
    /* the Noncommercial variant shares this wording but forbids commercial use */
    INTERESTING("TAPR-OHL-1.0");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_TELERIK_EULA)) {
    INTERESTING("Telerik");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_THOR_PL)) {
    INTERESTING("TPL-1.0");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_TORQUE_1_1)) {
    INTERESTING("TORQUE-1.1");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_TPL_1_0)) {
    INTERESTING("TPL-1.0");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_TROLLTECH_GPL_EXCEPTION_1_0)) {
    INTERESTING("Trolltech-GPL-Exception-1.0");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_TROLLTECH_GPL_EXCEPTION_1_1)) {
    INTERESTING("Trolltech-GPL-Exception-1.1");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_TROLLTECH_GPL_EXCEPTION_1_2)) {
    INTERESTING("Trolltech-GPL-Exception-1.2");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_UBDL)) {
    INTERESTING("UBDL-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_UNLIMITED_LINKING_EXCEPTION_GPL)) {
    INTERESTING("linking-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_UOFU_RFPL)) {
    INTERESTING("UURF-Public");
  }
  else if (INFILE(_LT_VIEWFLOW_AGPL_3_0_EXCEPTION)) {
    INTERESTING("Viewflow-exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_VUFORIA_2013_07_29)) {
    INTERESTING("Vuforia-2013-07-29");
  }
  else if (INFILE(_LT_WINZIP_EULA)) {
    INTERESTING("WinZip");
  }
  else if (INFILE(_LT_WXWIDGETS)) {
    INTERESTING("wxWidgets");
  }
  else if (INFILE(_LT_WXWINDOWS_R_3_0)) {
    INTERESTING("wxWindows-Restricted-3.0");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_X11_REALMODE)) {
    INTERESTING("X11-Style-Realmode");
  }
  else if (INFILE(_LT_XENOMAI_GPL_EXCEPTION)) {
    INTERESTING("Xenomai-GPL-Exception");
    GPL_UNLESS_GRANTED();
  }
  else if (INFILE(_LT_XMING)) {
    INTERESTING("Xming");
  }
  else if (INFILE(_LT_ZSH)) {
    INTERESTING("zsh");
  }
  } /* end !lmem[_mGPL] guard */
  cleanLicenceBuffer();
  /* copyleft-next license
   * It has to be checked before GPL because the license has the reference
   * to GPL license which gives a false positive GPL finding.
   */
  if (INFILE(_TITLE_copyleft_next_030) && INFILE(_PHR_copyleft_next_PARA1) && INFILE(_PHR_copyleft_next_PARA3)) {
    INTERESTING("copyleft-next-0.3.0");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_TITLE_copyleft_next_031) && INFILE(_PHR_copyleft_next_PARA1) && INFILE(_PHR_copyleft_next_PARA3)) {
    INTERESTING("copyleft-next-0.3.1");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_PHR_copyleft_next_030) || INFILE(_SPDX_copyleft_next_030)) {
    INTERESTING("copyleft-next-0.3.0");
  }
  else if (INFILE(_PHR_copyleft_next_031) || INFILE(_SPDX_copyleft_next_031)) {
    INTERESTING("copyleft-next-0.3.1");
  }
  cleanLicenceBuffer();
  /*
   * GPL, LGPL, GFDL
   * QUESTION: do we need to check for the FSF copyright since we also
   * check for "GNU" or "free"?
   */
  /* CPython's LICENSE mentions the GPL only as history */
  cnriGplHistory = INFILE(_LT_CNRI_PYTHON_GPL_HISTORY) && NOT_INFILE(_LT_GPL_GRANT_NOTICE);
  if ((NOT_INFILE(_LT_FORMER_GNU) && (mCR_FSF() ||
      HASTEXT(_TEXT_GNUTERMS, REG_EXTENDED)))) {
    /*
     * Affero
     */
    if (INFILE(_PHR_AGPL) && NOT_INFILE(_LT_GPL3ref4)) {
      if (INFILE(_LT_AGPL1) || INFILE(_LT_AGPL2) ||
          INFILE(_LT_AGPL3)) {
        cp = AGPLVERS();
        INTERESTING(lDebug ? "Affero(#1)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_LT_AGPLref1)) {
        cp = AGPLVERS();
        INTERESTING(lDebug ? "Affero(#2)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_LT_AGPLref2) && NOT_INFILE(_LT_NOT_AGPLref1)) {
        cp = AGPLVERS();
        INTERESTING(lDebug ? "Affero(#3)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (mCR_FSF() && NOT_INFILE(_LT_GPL3_NOT_AGPL)) {
        cp = AGPLVERS();
        INTERESTING(lDebug ? "Affero(CR)" : cp);
        lmem[_mGPL] = 1;
      }
      /* named, not granted */
      else if (NOT_INFILE(_LT_MPL_SECONDARY)
          && NOT_INFILE(_PHR_AGPL_REFERENCE_ONLY)) {
        /* agplVersion() also returns GPL names; no lmem[_mGPL] here, so a
           separate GPL grant still gets reported */
        cp = AGPLVERS();
        if (strncmp(cp, "AGPL", 4) == 0) {
          INTERESTING(lDebug ? "Affero(named)" : cp);
        }
      }
    }
    else if (INFILE(_LT_AGPL_NAMED) || INFILE(_LT_AGPL_NAMED_ref)
        || INFILE(_LT_AGPL_NAMED_ref2)) {
      cp = AGPLVERS();
      INTERESTING(lDebug ? "AGPL(named)" : cp);
      lmem[_mGPL] = 1;
    }

    /*
     * Some packages have a single file containing both a GPL and an LGPL
     * license.  Therefore, these checks should NOT be exclusive.
     */
     /* * The Nethack General Public License (NGPL) */
    else if (INFILE(_TITLE_NGPL)) {
      INTERESTING("NGPL");
      lmem[_mGPL] = 1;
    }
    else if (INFILE(_LT_GPL_V1)) {
      INTERESTING("GPL-1.0-only");
      lmem[_mGPL] = 1;
    }
    else if (INFILE(_LT_GPL_1) && !HASTEXT(_LT_GPL_EXCEPT_0, REG_EXTENDED)) {
      if (INFILE(_PHR_GPL2_OR_LATER_1) && NOT_INFILE(_PHR_GPL2_ONLY_7)
          && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED))
      {
        INTERESTING(lDebug ? "PHR(GPL2_OR_LATER#1)" : "GPL-2.0-or-later");
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_TITLE_GPL2)) {
        INTERESTING(lDebug ? "Title(GPL-2.0-only)" : "GPL-2.0-only");
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_PHR_GPL1_OR_LATER) && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED))
      {
        INTERESTING("GPL-1.0-or-later");
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_TITLE_GPL1)) {
        INTERESTING("GPL-1.0-only");
        lmem[_mGPL] = 1;
      }
      else {
        INTERESTING("GPL");
        lmem[_mGPL] = 1;
      }
    }
    else if ((INFILE(_LT_GPL_V2) || INFILE(_LT_GPL_V2_ref) || INFILE(_LT_GPL_V2_ref1) || INFILE(_LT_GPL_V2_ref2) || INFILE(_LT_GPL_V2_as_published)) && !HASTEXT(_LT_GPL_EXCEPT_0, REG_EXTENDED)) {
      if (INFILE(_PHR_GPL2_OR_LATER_1) && NOT_INFILE(_PHR_GPL2_ONLY_7)
          && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED))
      {
        INTERESTING(lDebug ? "PHR(GPL2_OR_LATER#2)" : "GPL-2.0-or-later");
        lmem[_mGPL] = 1;
      }
      else {
        INTERESTING(lDebug ? "LT(GPL-V2)" : "GPL-2.0-only");
        lmem[_mGPL] = 1;
      }
    }
    else if (INFILE(_PHR_GPL2_OR_LATER_2))
    {
      INTERESTING(lDebug ? "PHR(GPL2_OR_LATER#2)" : "GPL-2.0-or-later");
      lmem[_mGPL] = 1;
    }
    else if (INFILE(_LT_GPL3_PATENTS)) {
      if (INFILE(_TITLE_GPL3)) {
        INTERESTING(lDebug ? "GPL_v3(#1)" : "GPL-3.0-only");
        lmem[_mGPL] = 1;
      }
      else {
        INTERESTING("GPL-3.0-only-possibility");
        lmem[_mGPL] = 1;
      }
    }
    else if (!lmem[_mGPL] && INFILE(_TITLE_GPL3_ref3_later)) {
      INTERESTING("GPL-3.0-or-later");
      lmem[_mGPL] = 1;
    }
    else if (!lmem[_mGPL] && INFILE(_TITLE_GPL3_ref4_later)) {
      INTERESTING("GPL-3.0-or-later");
      lmem[_mGPL] = 1;
    }
    else if (INFILE(_TITLE_GPL3_ref3)) {
      INTERESTING("GPL-3.0-only");
      lmem[_mGPL] = 1;
    }
    if (INFILE(_LT_LGPL_1) || INFILE(_LT_LGPL_2) || INFILE(_LT_LGPL21_OR_LATER_GENERAL)) {
      if (INFILE(_PHR_LGPL21_OR_LATER_1) && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED))
      {
        INTERESTING("LGPL-2.1-or-later");
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_PHR_LGPL2_OR_LATER) && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED))
      {
        INTERESTING("LGPL-2.0-or-later");
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_TITLE_LGPLV21)) {
        INTERESTING("LGPL-2.1-only");
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_TITLE_LGPLV2)) {
        INTERESTING("LGPL-2.0-only");
        lmem[_mLGPL] = 1;
      }
      else {
        INTERESTING("LGPL");
        lmem[_mLGPL] = 1;
      }
    }
    else if (INFILE(_LT_LGPL_3)) {
      if ((INFILE(_PHR_LGPL3_OR_LATER)
          || INFILE(_PHR_LGPL3_OR_LATER_ref1)
          || INFILE(_PHR_LGPL3_OR_LATER_ref2))
          && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED))
      {
        INTERESTING("LGPL-3.0-or-later");
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_TITLE_LGPL3)) {
        INTERESTING("LGPL-3.0-only");
        lmem[_mLGPL] = 1;
      }
      else {
        INTERESTING("LGPL-3.0-only-possibility");
        lmem[_mLGPL] = 1;
      }
    }
    if (INFILE(_LT_GFDL)) {
      cp = GFDLVERS();
      INTERESTING(lDebug ? "GFDL(#1)" : cp);
      lmem[_mGFDL] = 1;
    }
    if (!lmem[_mLGPL] && NOT_INFILE(_LT_MPL_SECONDARY)) {  /* no FSF/GPL-like match yet */
      /*
        NOTE: search for LGPL before GPL; the latter matches
        occurrences of former
       */
      if (INFILE(_LT_GPL_FONT1) && INFILE(_LT_GPL_FONT2)) {
        INTERESTING(lDebug ? "GPL(fonts)" : "GPL-exception");
        GPL_UNLESS_GRANTED();
      }
      else if (INFILE(_LT_LGPL_ALT)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(alternate)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_LT_LGPL3_ref_later)) {
        INTERESTING("LGPL-3.0-or-later");
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_LT_LGPLref1)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(ref1)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_LT_LGPLref2) &&
          NOT_INFILE(_PHR_NOT_UNDER_LGPL)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(ref2#1)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_LT_LGPLref3)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(ref3)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_LT_LGPLref4)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(ref4)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_LT_LGPLref5)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(ref5)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_LT_LGPLref6)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(ref6)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (!lmem[_mLIBRE] && !lmem[_fREAL] &&
          INFILE(_LT_LGPLref7) &&
          NOT_INFILE(_PHR_NOT_UNDER_LGPL)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(ref7)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (!lmem[_fREAL] && !lmem[_mAPTANA] &&
          !LVAL(_TEXT_GNU_LIC_INFO) && INFILE(_LT_LGPLref8) &&
          NOT_INFILE(_PHR_NOT_UNDER_LGPL)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(ref8)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_LT_LGPLref9) &&
          NOT_INFILE(_PHR_NOT_UNDER_LGPL)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(ref9)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_LT_LGPLref10) &&
          NOT_INFILE(_PHR_NOT_UNDER_LGPL)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(ref10)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_LT_LGPLref11)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(ref11)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_FILE_LGPL1) || INFILE(_FILE_LGPL2)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(deb)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (!LVAL(_TEXT_GNU_LIC_INFO) &&
          (URL_INFILE(_URL_LGPL_1) ||
              URL_INFILE(_URL_LGPL_2))) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(url)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (lmem[_fREAL] && !LVAL(_TEXT_GNU_LIC_INFO) &&
          GPL_INFILE(_LT_LGPL_OR)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(or)" : cp);
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_PHR_LGPL21_OR_LATER_2)
          || ((INFILE(_PHR_LGPL21_OR_LATER_1) || HASTEXT(_PHR_LGPL21_OR_LATER_3, REG_EXTENDED))
            && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED)
            && NOT_INFILE(_PHR_LGPL21_ONLY_elect))) {
        INTERESTING(lDebug ? "LGPL-2.1-or-later(_LATER_2)" : "LGPL-2.1-or-later");
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_PHR_LGPL21_ONLY_ref) || INFILE(_TITLE_LGPLV21_2)) {
        INTERESTING("LGPL-2.1-only");
        lmem[_mLGPL] = 1;
      }
      else if (INFILE(_TITLE_LGPL_NAMED)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(title)" : cp);
        lmem[_mLGPL] = 1;
      }
    }
    if (!lmem[_mGPL] && !HASTEXT(_TEXT_GCC, REG_EXTENDED)) {
      if (GPL_INFILE(_LT_GPL_ALT) && !INFILE(_LT_LGPL_ALT)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(alternate)" : cp);
        lmem[_mGPL] = 1;
      }
      else if ((GPL_INFILE(_LT_GPL3ref2) || GPL_INFILE(_PHR_GPL3_OR_LATER)
            || GPL_INFILE(_PHR_GPL3_OR_LATER_ref1) || GPL_INFILE(_PHR_GPL3_OR_LATER_ref2)
            || GPL_INFILE(_LT_GPL_V3_NAMED_later) || GPL_INFILE(_LT_GPL_V3_NAMED_later2))
            && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED))
      {
        INTERESTING("GPL-3.0-or-later");
        lmem[_mGPL] = 1;
      }
      else if (GPL_INFILE(_LT_GPL3ref)) {
        INTERESTING(lDebug ? "GPL_v3(#2)" : "GPL-3.0-only");
        lmem[_mGPL] = 1;
      }
      else if (GPL_INFILE(_LT_GPL3ref3) && NOT_INFILE(_TITLE_LGPL3)) {
        INTERESTING("GPL-3.0-only");
        lmem[_mGPL] = 1;
      }
      else if (!lmem[_mLIBRE] && GPL_INFILE(_LT_GPLref1)
          && NOT_INFILE(_PHR_NOT_UNDER_GPL)
          && NOT_INFILE(_LT_LGPLref2)
          && NOT_INFILE(_PHR_GPL_COMPAT_3)) {
        /*
         * Special exceptions:
         * (1) LaTeX uses the following phrase:
         * "... why distributing LaTeX under the GNU General Public License (GPL)
         * was considered inappropriate".
         * (2) Python uses the following phrases:
         * "GPL-compatible doesn't mean that we're distributing Python under the GPL"
         * AND, "GPL-compatible licenses make it possible to combine Python with
         *       other software that is released under the GPL.
         *****
         * These MUST be filtered.  Do so by marking the GPL flag but don't assign
         * a license component (e.g., ignore GPL for this file)
         */
        if (INFILE(_PHR_LATEX_GPL_INAPPROPRIATE) ||
            INFILE(_PHR_PYTHON_NOTGPL_1) ||
            INFILE(_PHR_PYTHON_NOTGPL_2) ||
            cnriGplHistory) {
          lmem[_mGPL] = 1;
        }
        else if (!HASTEXT(_TEXT_GCC, REG_EXTENDED)
            && NOT_INFILE(_TITLE_D_FSL_10)){
          cp = GPLVERS();
          INTERESTING(cp);
          lmem[_mGPL] = 1;
        }
      }
      else if (INFILE(_LT_GPL_FSF)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(FSF)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (GPL_INFILE(_LT_GPLref2)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref2)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (GPL_INFILE(_LT_GPLref3)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref3)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_LT_GPLref4)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref4)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (GPL_INFILE(_LT_GPLref5)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref5)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (GPL_INFILE(_LT_GPLref6)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref6)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (GPL_INFILE(_LT_GPLref7)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref7)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (GPL_INFILE(_LT_GPLref8)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref8)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_LT_GPLref9)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref9)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (GPL_INFILE(_LT_GPLref10)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref10)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_LT_GPLref11)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref11)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_LT_GPLref12)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref12)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (GPL_INFILE(_LT_GPLref13)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref13)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (GPL_INFILE(_LT_GPLref14) &&
          NOT_INFILE(_LT_LGPLref2)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref14)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_LT_GPLref16)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref16)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_LT_GPLref18)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref18)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_LT_GPLref19)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref19)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_LT_GPLref20)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(ref20)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (!LVAL(_TEXT_GNU_LIC_INFO) && NOT_INFILE(_LT_INTEL_7) &&
          (URL_INFILE(_URL_GPL_1) ||
              URL_INFILE(_URL_GPL_2) ||
              URL_INFILE(_URL_GPL_3))) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(url)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (URL_INFILE(_URL_AGPL)) {
        cp = AGPLVERS();
        INTERESTING(lDebug ? "Affero(url)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (!ltsr[_LT_LGPL_3] && INFILE(_LT_GPL_OR)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(or)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (!lmem[_mGPL] && !lmem[_mLGPL] &&
          (INFILE(_LT_GNU_1) + INFILE(_LT_GNU_2) +
              INFILE(_LT_GNU_3) + INFILE(_LT_GNU_4) > 2)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(GNU)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (!lmem[_mGPL] && !lmem[_mLGPL] &&
          INFILE(_LT_SEE_GPL) && INFILE(_LT_RECV_GPL)) {
        cp = GPLVERS();
        INTERESTING(lDebug ? "GPL(see)" : cp);
        lmem[_mGPL] = 1;
      }
      else if (!lmem[_mGPL] && !lmem[_mLGPL] &&
          INFILE(_LT_SEE_LGPL) && INFILE(_LT_RECV_LGPL)) {
        cp = LGPLVERS();
        INTERESTING(lDebug ? "LGPL(see)" : cp);
        lmem[_mLGPL] = 1;
      }
    }
    /* texinfo.tex names the GFDL only in a layout comment */
    if (!lmem[_mGFDL] && (INFILE(_LT_GFDLref1) ||
        (INFILE(_TITLE_GFDL) && NOT_INFILE(_PHR_TEXINFO_GFDL_APPENDIX)))) {
      cp = GFDLVERS();
      INTERESTING(lDebug ? "GFDL(#2)" : cp);
      lmem[_mGFDL] = 1;
    }
    /*
     * Listed _explictly_ as an exception to the GPL -- this is NOT an 'else'
     * clause!
     */
    if (!lmem[_mGPL] && INFILE(_PHR_GPL_DESCRIPTIONS)) {
      INTERESTING(lDebug ? "GPL-kinda" : "GPL");
      lmem[_mGPL] = 1;
    }
    /* checking for FSF */
    if (INFILE(_LT_FSF_1)) {
      /* the retention notice alone, or with one of its two disclaimers */
      int wd = INFILE(_LT_FSFULLRWD), sd = INFILE(_LT_FSFULLRSD);
      if (wd) {
        INTERESTING("FSFULLRWD");
      }
      if (sd) {
        INTERESTING("FSFULLRSD");
      }
      if (!wd && !sd) {
        INTERESTING(lDebug ? "FSF(1)" : "FSFULLR");
      }
      lmem[_mLGPL] = 1;
    }
    else if (INFILE(_LT_FSF_2)) {
      INTERESTING(lDebug ? "FSF(2)" : "FSF");
    }
    else if (INFILE(_LT_FSF_3)) {
      INTERESTING(lDebug ? "FSF(3)" : "FSF");
    }
    else if (mCR_FSF() && INFILE(_LT_FSF_4)) {
      INTERESTING(lDebug ? "FSF(4)" : "FSF");
    }
    else if (!lmem[_mGPL] && mCR_FSF() && INFILE(_LT_FSF_5)) {
      INTERESTING(lDebug ? "FSF(5)" : "FSF");
    }
    else if (!lmem[_mGPL] && INFILE(_LT_FSFUL)) {
      INTERESTING("FSFUL");
    }
    else if (!lmem[_mGPL] && NOT_INFILE(_LT_Autoconf_exception_20) && INFILE(_LT_FSFref1)) {
      INTERESTING(lDebug ? "FSF(ref1)" : "FSF");
    }
    else if (INFILE(_LT_FSFref2)) {
      INTERESTING(lDebug ? "FSF(ref2)" : "FSF");
    }
    else if (INFILE(_LT_LGPLrefFSF) &&
        NOT_INFILE(_PHR_NOT_UNDER_LGPL)) {
      INTERESTING(lDebug ? "LGPL(FSF)" : "LGPL");
      lmem[_mLGPL] = 1;
    }
    if (!lmem[_mGPL] && !lmem[_mLGPL] && !lmem[_mGFDL]) {
      /*
       * Check these patterns AFTER checking for FSF and GFDL, and only if the
       * CUPS license isn't present.
       */
      if (!lmem[_mCUPS] ) {
        if (GPL_INFILE(_LT_GPLpatt1) &&
            NOT_INFILE(_PHR_NOT_UNDER_LGPL)) {
          cp = GPLVERS();
          INTERESTING(lDebug ? "GPL(patt1)" : cp);
          lmem[_mGPL] = 1;
        }
        else if (GPL_INFILE(_LT_GPLpatt2)) {
          cp = GPLVERS();
          INTERESTING(lDebug ? "GPL(patt2)" : cp);
          lmem[_mGPL] = 1;
        }
        else if (INFILE(_CR_rms) && INFILE(_LT_GPL_2)) {
          INTERESTING("GPL-rms");
          lmem[_mGPL] = 1;
        }
        else if (INFILE(_PHR_GPLISH_SAMPLE)) {
          INTERESTING(lDebug ? "GPLISH" : "GPL-possibility");
          INTERESTING(lDebug ? "GPLISH" : "LGPL-possibility");
          lmem[_mLGPL] = lmem[_mGPL] = 1;
        }
      }
    }
    else if (INFILE(_LT_GNU_COPYLEFT)) {
      INTERESTING("GNU-copyleft");
      lmem[_fGPL] = 1;
    }
    lmem[_fGPL] = lmem[_mLGPL]+lmem[_mGPL]+lmem[_mGFDL];
  }
  cleanLicenceBuffer();
  if (!lmem[_mGPL] && INFILE(_LT_GNU_PROJECTS)) {
    cp = GPLVERS();
    INTERESTING(lDebug ? "GPL(proj)" : cp);
    lmem[_mGPL] = 1;
  }
  cleanLicenceBuffer();
  if (HASTEXT(_LT_GPL_V2_NAMED_later, REG_EXTENDED) || HASTEXT(_TITLE_GPL2_ref1_later, REG_EXTENDED))
  {
    INTERESTING(lDebug ? "GPLV2+(named)" : "GPL-2.0-or-later");
    lmem[_mGPL] = 1;
  }
  else if (INFILE(_LT_TAPJOY) || INFILE(_LT_TAPJOY_ref1)) {
    INTERESTING("Tapjoy");
    lmem[_fGPL] = 1;
    lmem[_mMIT] = 1;
  }
  else if (!lmem[_mGPL] && !lmem[_mGFDL] && !lmem[_mLGPL] && !lmem[_fZPL]
      && (INFILE(_LT_GPL_NAMED)
        || INFILE(_LT_GPL_NAMED2)
        || HASTEXT(_LT_GPL_NAMED3, REG_EXTENDED))
      && !HASTEXT(_PHR_GPL_GHOSTSCRIPT, REG_EXTENDED)
      && NOT_INFILE(_LT_MPL_SECONDARY)
      && NOT_INFILE(_TEXT_NOT_GPL)
      && NOT_INFILE(_TEXT_NOT_GPL2)
      && NOT_INFILE(_LT_CNRI_PYTHON_GPL)
      && !cnriGplHistory
      && NOT_INFILE(_LT_W3Cref4)
      && NOT_INFILE(_LT_GPL_NAMED3_EXHIBIT)
      && NOT_INFILE(_LT_GPL_NAMED_COMPATIBLE)
      && !HASTEXT(_LT_GPL_NAMED_COMPATIBLE_1, REG_EXTENDED)
      && NOT_INFILE(_LT_GPL_NAMED_EXHIBIT)
      && NOT_INFILE(_TITLE_D_FSL_10)
      && NOT_INFILE(_LT_INTEL_7)
      && NOT_INFILE(_PHR_GPL_COMPAT_3)) {
    cp = GPLVERS();
    INTERESTING(lDebug ? "GPL(named)" : cp);
    lmem[_mGPL] = 1;
  }
  else if ( !lmem[_mGPL] && !INFILE(_TITLE_MIROS) && (INFILE(_LT_GPL_V2_NAMED) || INFILE(_LT_GPL_V2_NAMED_ref1)))
  {
    /* _PHR_GPL2_OR_LATER_1 also fires on "and no later version" */
    if (INFILE(_PHR_GPL2_OR_LATER_1) && NOT_INFILE(_PHR_GPL2_ONLY_2)
        && NOT_INFILE(_PHR_GPL2_ONLY_3) && NOT_INFILE(_PHR_GPL2_ONLY_6)
        && NOT_INFILE(_PHR_GPL2_ONLY_7)
        && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED)) {
      INTERESTING(lDebug ? "GPLV2(named,later)" : "GPL-2.0-or-later");
    }
    else {
      INTERESTING(lDebug ? "GPLV2(named)" : "GPL-2.0-only");
    }
    lmem[_mGPL] = 1;
  }
  else if (!lmem[_mGPL] && INFILE(_LT_GPL_V3_NAMED_later))
  {
    INTERESTING(lDebug ? "GPLV3(named_later)" : "GPL-3.0-or-later");
  }
  else if (!lmem[_mGPL] && INFILE(_LT_GPL_V3_NAMED))
  {
    INTERESTING(lDebug ? "GPLV3(named)" : "GPL-3.0-only");
  }
  cleanLicenceBuffer();
  if (!lmem[_mLGPL] && (INFILE(_LT_LGPL_NAMED)
        || INFILE(_LT_LGPL_NAMED2)) && NOT_INFILE(_LT_GPL_NAMED_EXHIBIT)
      && NOT_INFILE(_LT_PHP_V30_2)) {
    cp = LGPLVERS();
    INTERESTING(lDebug ? "LGPL(named)" : cp);
  }

  cleanLicenceBuffer();
  /*
   * MIT, X11, Open Group, NEC -- text is very long, search in 2 parts
   */
  /* Needs the JSON clause itself, not just "json" somewhere near "not evil" */
  if (INFILE(_LT_JSON_GOOD_NOT_EVIL)) { // JSON license
    INTERESTING("JSON");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  if (!lmem[_mWORDNET] && INFILE(_TITLE_WORDNET))
  {
    INTERESTING("WordNet-3.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_CR_XFREE86_V10) || INFILE(_LT_XFREE86_V10)) {
    INTERESTING("XFree86-1.0");
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_CR_XFREE86_V11) || INFILE(_LT_XFREE86_V11)) {
    INTERESTING("XFree86-1.1");
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_LT_XFREE86)) {
    INTERESTING(lDebug ? "XFree86(1)" : "XFree86");
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_LT_CCAI_1_0)) {
    INTERESTING("CCAI-1.0");
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_LT_MODIFIED_MIT)) {
    /* modified text, not the pristine license */
    INTERESTING("MIT-style");
    lmem[_mMIT] = 1;
  }
  else if (HASTEXT(_LT_BSD_OR_MIT, REG_EXTENDED)) {
    INTERESTING("MIT");
    INTERESTING("BSD");
    lmem[_mMIT] = 1;
  }
  else if (HASTEXT(_LT_BSD_AND_MIT, REG_EXTENDED)) {
    INTERESTING("BSD");
    INTERESTING("MIT");
    lmem[_mMIT] = 1;
  }
  /*
   * MIT search order changed. First MIT license explicit phrases and references are checked .
   */
  else if (!lmem[_mMIT] && NOT_INFILE(_TITLE_MIT_EXHIBIT) && NOT_INFILE(_TITLE_SGI) &&
        (INFILE(_LT_MIT_1) || (INFILE(_TITLE_MIT) && NOT_INFILE(_PHR_NOT_MIT_LICENSE)))) {
    if(INFILE(_LT_JSON_GOOD_NOT_EVIL)) {
      INTERESTING(lDebug ? "MIT-style(no evil)" : "JSON");
      lmem[_mMIT] = 1;
    }
    /* _LT_MIT_2 doesn't match this variant's grant, so check it here */
    else if (INFILE(_LT_X11_DISTRIBUTE_MODIFICATIONS_VARIANT)) {
      INTERESTING("X11-distribute-modifications-variant");
      lmem[_mMIT] = 1;
    }
    else if (INFILE(_LT_MIT_2)) {
      if (INFILE(_LT_ZUORA_SOFTWARE)) {
        INTERESTING("Zuora-Software");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_XILINX_2016)) {
        INTERESTING("Xilinx-2016");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_X11_STANFORD)) {
        INTERESTING("X11-Style-Stanford-University");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_X11_XCONSORTIUM_VEILLARD)) {
        INTERESTING("X11-Style-X-Consortium-Veillard");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_X11_BITSTREAM)) {
        INTERESTING("Bitstream-Charter");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_X11_TEKTRONIX)) {
        INTERESTING("X11-Style-Tektronix");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_X11_IBM)) {
        INTERESTING("IBM-Derivative-Works");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_X11_OAR)) {
        INTERESTING("OAR");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_X11_ADOBE)) {
        INTERESTING("Adobe-Display-PostScript");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_X11_LUCENT_VARIANT)) {
        INTERESTING("X11-Style-Lucent-variant");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_X11_DEC1)) {
        INTERESTING("X11-Style-DEC-1");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_X11_ACER)) {
        INTERESTING("X11-Style-Acer");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_X11_LUCENT)) {
        INTERESTING("dtoa");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_WORDNET_2)) {
        INTERESTING("WordNet");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_WATERFALL_FEED_PARSER)) {
        INTERESTING("Waterfall-Feed-Parser");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_WIDE_LICENSE)) {
        INTERESTING("WIDE");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_WOODRUFF_2002)) {
        INTERESTING("Woodruff-Restricted-MIT-2002");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_TANUKI_DEVELOPMENT)) {
        INTERESTING("Tanuki-Development-1.3");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_TAKAO_ABE)) {
        INTERESTING("Takao-Abe");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_SYNOPSYS_MIT)) {
        INTERESTING("Synopsys-MIT");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_SYNTHESIS_TOOLKIT)) {
        INTERESTING("MIT-STK");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_SUNSOFT)) {
        INTERESTING("Sunsoft");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_SATA)) {
        INTERESTING("SATA");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_SAAS_MIT)) {
        INTERESTING("SaaS-MIT");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_PD_MIT)) {
        INTERESTING("Modified-MIT-for-Public-Domain-software");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_OWTCHART)) {
        INTERESTING("OWTChart");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_NODE_JS)) {
        INTERESTING("Node");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_MIT_WITH_MODIFICATION_OBLIGATIONS)) {
        INTERESTING("HPND-export-US-modify");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_MIT_README)) {
        INTERESTING("MIT-README");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_MIT_OLD_STYLE)) {
        INTERESTING("Advanced-Cryptics-Dictionary");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_MIT_ADDITION)) {
        INTERESTING("MIT-Wu");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_MARKUS_KUHN_LICENSE)) {
        INTERESTING("HPND-Markus-Kuhn");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_LIBGEOTIFF)) {
        INTERESTING("libgeoTiff");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_LIBPBM)) {
        INTERESTING("xlock");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_KHRONOS)) {
        INTERESTING("Khronos");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_IAN_PIUMARTA)) {
        INTERESTING("Ian-Piumarta");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_HIPPOCRATIC_1_2)) {
        INTERESTING("Hippocratic-v1.2");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_HIPPOCRATIC_1_1) || INFILE(_LT_HIPPOCRATIC_1_1_ref)) {
        INTERESTING("Hippocratic-1.1");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_HIPPOCRATIC_1_0)) {
        INTERESTING("Hippocratic-1.0");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_HAPPY_BUNNY)) {
        INTERESTING("The-Happy-Bunny");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_GHOSTPDL_PERMISSIVE)) {
        INTERESTING("Ghostpdl-Permissive");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_FILAMENT_GROUP_MIT)) {
        INTERESTING("Filament-Group-MIT");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_DROPBEAR_2016)) {
        INTERESTING("Dropbear-2016");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_CRCALC)) {
        INTERESTING("CRCalc");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_COMPASS)) {
        INTERESTING("Compass");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_CLICK_LICENSE)) {
        INTERESTING("MIT-Click");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_BSD_X11)) {
        INTERESTING("BSD-3-Clause-X11-disclaimer");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_BPMN_IO)) {
        INTERESTING("bpmn.io");
        lmem[_mMIT] = 1;
      }
      else if (mCR_MIT() || (INFILE(_TITLE_MIT) && NOT_INFILE(_PHR_NOT_MIT_LICENSE))) {
        INTERESTING(lDebug ? "MIT(1)" : "MIT");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_TITLE_XNET)) {
        INTERESTING("Xnet");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_CR_X11) || INFILE(_TITLE_X11)) {
        INTERESTING(lDebug ? "X11(1)" : "X11");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_CR_XFREE86)) {
        INTERESTING(lDebug ? "XFree86(2)" : "XFree86");
        lmem[_mMIT] = 1;
      }
      /* MIT-advertising License */
      else if (INFILE(_LT_MIT_ADVERTISING)) {
        INTERESTING("MIT-advertising");
        lmem[_mMIT] = 1;
      }
      /* MIT-enna License */
      else if (INFILE(_LT_MIT_ENNA)) {
        INTERESTING("MIT-enna");
        lmem[_mMIT] = 1;
      }
      /* MIT-feh License */
      else if (INFILE(_LT_MIT_FEH)) {
        INTERESTING("MIT-feh");
        lmem[_mMIT] = 1;
      }
      /* MITNFA License */
      else if (HASTEXT(_LT_MITNFA, 0)) {
        INTERESTING("MITNFA");
        lmem[_mMIT] = 1;
      }
      /* Imlib2 License */
      else if (INFILE(_LT_Imlib2)) {
        INTERESTING("Imlib2");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_PHR_X11_SWAPPED)) {
        INTERESTING("X11-swapped");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_PHR_X11_NO_PERMIT_PERSONS)) {
        INTERESTING("X11-no-permit-persons");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_PHR_MIT_KHRONOS_OLD)) {
        INTERESTING("MIT-Khronos-old");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_MIT_13)) {
        INTERESTING(lDebug ? "MIT(14)" : "MIT");
        lmem[_mMIT] = 1;
      }
      /* NCSA */
      else if (INFILE(_TITLE_NCSA) && NOT_INFILE(_TITLE_NCSA_EXHIBIT)) {
        INTERESTING(lDebug ? "NCSA(1)" : "NCSA");
        lmem[_mMIT] = 1;
        lmem[_fNCSA] = 1;
      }
      else if (INFILE(_LT_MIT_0)) {
        INTERESTING("MIT-0");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_COMMUNITY_SPEC_1_0)) {
        INTERESTING("Community-Spec-1.0");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_DRL_1_1)) {
        INTERESTING("DRL-1.1");
        lmem[_mMIT] = 1;
      }
      else if (INFILE(_LT_DRL_1_0)) {
        INTERESTING("DRL-1.0");
        lmem[_mMIT] = 1;
      }
      else if (NOT_INFILE(_LT_INTEL_7)) {
        INTERESTING(lDebug ? "MIT-style(1)" : "MIT-style");
        lmem[_mMIT] = 1;
      }
    }
    else if (INFILE(_LT_BITSTREAM_1)) {
      INTERESTING(lDebug ? "Bitstream(1)" : (INFILE(_LT_BITSTREAM_VERA) ? "Bitstream-Vera" : "Bitstream-style"));
      lmem[_mMIT] = 1;
    }
    else if (mCR_X11()) {
      INTERESTING(lDebug ? "X11(2)" : "X11");
    }
    else if (!lmem[_mMPL] && INFILE(_LT_MPL_1)) {
      cp = MPLVERS(); /* NPL, too */
      INTERESTING(lDebug ? "MPL/NPL#5" : cp);
      lmem[_mMPL] = 1;
    }
    else if (!lmem[_mMIT] && (mCR_MIT() || (INFILE(_TITLE_MIT) && NOT_INFILE(_PHR_NOT_MIT_LICENSE))) && NOT_INFILE(_TITLE_MIT_EXHIBIT)) {
      INTERESTING(lDebug ? "MIT(2)" : "MIT");
      lmem[_mMIT] = 1;
    }
    /*
     * BOOST (relatively new, circa August 2003)
     * hmm, some references have a Copyright Notre Dame, some don't
     */
    else if (INFILE(_LT_BOOST_1)) {
      if (INFILE(_TITLE_BOOST10)) {
        INTERESTING("BSL-1.0");
      }
      else if (INFILE(_CR_NOTREDAME)) {
        INTERESTING(lDebug ? "Boost(ND)" : "BSL-1.0");
      }
      else if (INFILE(_TITLE_BOOST)) {
        INTERESTING("BSL-1.0");
      }
      else {
        INTERESTING("BSL-style");
      }
    }
    else if (mCR_MIT()) {
      INTERESTING(lDebug ? "MIT(3)" : "MIT");
      lmem[_mMIT] = 1;
    }
    else if (INFILE(_TITLE_ICU) || HASTEXT(_URL_ICU, REG_EXTENDED)) {
      INTERESTING(lDebug ? "MIT-style(ICU)" : "ICU");
      lmem[_mMIT] = 1;
    }
    else if (INFILE(_LT_ICU_2) && (INFILE(_CR_IBM_1) || INFILE(_LT_ICU_GRANT))) {
      INTERESTING(lDebug ? "MIT-style(ICU)" : "ICU");
      lmem[_mMIT] = 1;
    }
    else if (INFILE(_TITLE_JasPer_20)) {
      INTERESTING(lDebug ? "JasPer(title)" : "JasPer-2.0");
      lmem[_mMIT] = 1;
    }
    else if (INFILE(_LT_UNICODE_V3)) {
      INTERESTING("Unicode-3.0");
      lmem[_fUNICODE] = 1;
      lmem[_mMIT] = 1;
    }
    else if (INFILE(_LT_UNICODE_4)) {
      cp = UNICODEVERS();
      INTERESTING(lDebug ? "MIT-style(Unicode)" : cp);
      lmem[_fUNICODE] = 1;
      lmem[_mMIT] = 1;
    }
    /*
     * Adobe-Glyph
     */
    else if (HASTEXT(_LT_ADOBE_GLYPH_1, REG_EXTENDED) && INFILE(_LT_ADOBE_GLYPH_2)) {
      INTERESTING("Adobe-Glyph");
    }
    /*
     * Ubuntu Font
     */
    else if (INFILE(_LT_UBUNTU_FONT)) {
      INTERESTING("Ubuntu-font-1.0");
    }
    /*
     * OFL license text has MIT license warranty claims which is identifed as MIT-style
    */
    else if (!lmem[_fOFL]) {
      INTERESTING(lDebug ? "MIT-style(2)" : VARIANT_OR("MIT-style"));
      lmem[_mMIT] = 1;
    }
  }
  /*
   * Secondly X11 and MIT style phrases are checked.
   */
  else if (INFILE(_LT_MIT_0) && (INFILE(_LT_MIT_2) || INFILE(_LT_MIT_3) || INFILE(_LT_MIT_4) ||
        INFILE(_LT_MIT_5) || INFILE(_LT_MIT_6) || INFILE(_LT_MIT_7))) {
    if(INFILE(_LT_JSON_GOOD_NOT_EVIL)) {
      INTERESTING(lDebug ? "MIT-style(no evil)" : "JSON");
      lmem[_mMIT] = 1;
    }
    else if (INFILE(_LT_X11_5)) {
      if (INFILE(_CR_XFREE86)) {
        INTERESTING(lDebug ? "XFree86(3)" : "XFree86");
      }
      /* The Open Group grant: "use, copy, modify, distribute, and sell" */
      else if (INFILE(_LT_MIT_OPEN_GROUP) && NOT_INFILE(_LT_MIT_1)) {
        INTERESTING("MIT-open-group");
      }
      else {
        INTERESTING(lDebug ? "X11(3)" : "X11");
      }
      lmem[_mMIT] = 1;
    }
    else if (INFILE(_LT_Xnet_STYLE)) {
      INTERESTING("Xnet");
      lmem[_mMIT] = 1;
    }
    else if (INFILE(_LT_TAPJOY)) {
      INTERESTING("Tapjoy");
      lmem[_mMIT] = 1;
    }
    else {
      /*
       * SPDX defines curl license. It has very typical MIT-style text. The only way to
       * identify it is to use copyright or copyright reference.
       */
      if (INFILE(_CR_CURL)) {
        INTERESTING("curl");
      }
      else {
        INTERESTING(lDebug ? "MIT-style(7)" : VARIANT_OR("MIT-style"));
      }
      lmem[_mMIT] = 1;
    }
  }
  else if (INFILE(_LT_MIT_5)) {
    if (mCR_MIT()) {
      INTERESTING(lDebug ? "MIT(4)" : "MIT");
    }
    else {
      INTERESTING(lDebug ? "MIT-style(3)" : "MIT-style");
    }
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  /*
   * Open Group, NEC, MIT use the same text in licenses
   */
  if (INFILE(_LT_MIT_6)) {
    if (!lmem[_mMIT] && INFILE(_CR_OpenGroup)) {
      INTERESTING(lDebug ? "OpenGroup(1)" : "OpenGroup");
      lmem[_mMIT] = 1;
    }
    else if (!lmem[_mCMU] && mCR_CMU()) {
      INTERESTING(lDebug ? "CMU(2)" : "CMU-style");
      lmem[_mCMU] = 1;
    }
    /* Decide on the grant, not on an M.I.T. copyright line */
    else if (!lmem[_mMIT] && INFILE(_LT_HPND_1) && INFILE(_LT_HPND_2)) {
      INTERESTING(INFILE(_PHR_HPND_SAFETY_CRITICAL) ? "HPND-sell-variant-critical-systems" : "HPND-sell-variant");
      lmem[_mMIT] = 1;
    }
    else if (!lmem[_mMIT] && mCR_MIT()) {
      INTERESTING(lDebug ? "MIT(6)" : "MIT");
      lmem[_mMIT] = 1;
    }
    /*
     * _LT_MIT_6 is very similar to _LT_BSD_2 where MIT-CMU licenses
     * are also detected, so both use cmuVersion().
     */
    else if (!lmem[_mMIT] && INFILE(_LT_CMU_7)) {
      cp = CMUVERS();
      INTERESTING(cp);
      lmem[_mCMU] = 1;
    }
    else if (!lmem[_mMIT]) {
      INTERESTING(lDebug ? "MIT-style(4)" : VARIANT_OR("MIT-style"));
      lmem[_mMIT] = 1;
    }
  }
  else if (INFILE(_SPDX_MIT_0)) {
    INTERESTING("MIT-0");
  }
  else if (INFILE(_SPDX_MIT_advertising)) {
    INTERESTING("MIT-advertising");
  }
  else if (INFILE(_SPDX_MIT_enna)) {
    INTERESTING("MIT-enna");
  }
  else if (INFILE(_SPDX_MIT_feh)) {
    INTERESTING("MIT-feh");
  }
  else if (!lmem[_mMIT] && INFILE(_LT_MIT_7)) {
    if (INFILE(_CR_OpenGroup)) {
      INTERESTING(lDebug ? "OpenGroup(2)" : "OpenGroup");
    }
    else if (!lmem[_mMIT] && mCR_MIT()) {
      INTERESTING(lDebug ? "MIT(7)" : "MIT");
      lmem[_mMIT] = 1;
    }
    else {
      INTERESTING(lDebug ? "MIT-style(5)" : "MIT-style");
      lmem[_mMIT] = 1;
    }
  }
  else if ((!lmem[_mMIT] || mCR_MIT()) && INFILE(_LT_MITref1)) {
    INTERESTING(lDebug ? "MIT(ref1)" : "MIT");
    lmem[_mMIT] = 1;
  }
  else if (!lmem[_mMIT] && INFILE(_LT_MITref2)) {
    INTERESTING(lDebug ? "MIT(ref2)" : "MIT");
    lmem[_mMIT] = 1;
  }
  else if (!lmem[_mMIT] && INFILE(_LT_MITref6)) {
    INTERESTING(lDebug ? "MIT(ref6)" : "MIT");
    lmem[_mMIT] = 1;
  }
  else if (!lmem[_mMIT] && INFILE(_LT_MITref3)) {
    INTERESTING(lDebug ? "MIT(ref3)" : "MIT-style");
    lmem[_mMIT] = 1;
  }
  else if (!lmem[_mMIT] && INFILE(_LT_MITref4)) {
    INTERESTING(lDebug ? "MIT(ref4)" : "MIT");
    lmem[_mMIT] = 1;
  }
  else if (!lmem[_mMIT] && (INFILE(_LT_MITref5) || INFILE(_LT_MITref9))) {
    INTERESTING(lDebug ? "MIT(ref5)" : "MIT");
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_SPDX_MIT_CMU)) {
    INTERESTING("MIT-CMU");
  }
  /* \<MIT\> matches inside MIT-Hippocratic-x.y, the hyphen being a boundary */
  else if (INFILE(_TITLE_HIPPOCRATIC_NAMED_21)) {
    INTERESTING("Hippocratic-2.1");
  }
  else if (INFILE(_TITLE_HIPPOCRATIC_NAMED_20)) {
    INTERESTING("Hippocratic-2.0");
  }
  else if (INFILE(_TITLE_HIPPOCRATIC_NAMED_12)) {
    INTERESTING("Hippocratic-v1.2");
  }
  else if (!lmem[_fREAL] && (INFILE(_SPDX_MIT))) {
    INTERESTING(lDebug ? "MIT(SPDX)" : "MIT");
  }
  else if (!lmem[_mMIT] && !lmem[_fREAL] && INFILE(_LT_MITref7)) {
    INTERESTING(lDebug ? "MIT(ref7)" : "MIT");
    lmem[_mMIT] = 1;
  }
  else if (!lmem[_mMIT] && INFILE(_LT_MITref8)) {
    INTERESTING(lDebug ? "MIT(ref8/9)" : "MIT");
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_LT_OpenGroup_1)) {
    if (INFILE(_CR_OpenGroup)) {
      INTERESTING(lDebug ? "OpenGroup(3)" : "OpenGroup");
    }
    else {
      INTERESTING(lDebug ? "OG-style(3)" : "OpenGroup-style");
    }
  }
  else if (INFILE(_LT_OpenGroup_3)) {
    if (INFILE(_CR_OpenGroup)) {
      INTERESTING(lDebug ? "OpenGroup(5)" : "OpenGroup");
    }
    else {
      INTERESTING(lDebug ? "OG-style(5)" : "OpenGroup-style");
    }
  }
  else if (INFILE(_LT_OpenGroup_PROP)) {
    if (!lmem[_mXOPEN] && INFILE(_CR_XOPEN)) {
      INTERESTING("XOPEN-EULA");
      lmem[_mXOPEN] = 1;
    }
    else if (INFILE(_CR_OpenGroup)) {
      INTERESTING("OpenGroup-Proprietary");
    }
    else {
      INTERESTING("Proprietary");
    }
  }
  else if (INFILE(_LT_X11_1)) {
    if (mCR_X11()) {
      INTERESTING(lDebug ? "X11(4)" : "X11");
    }
    else {
      INTERESTING(lDebug ? "X11-style(2)" : "X11-style");
    }
  }
  else if (INFILE(_LT_X11_2)) {
    if (mCR_X11()) {
      INTERESTING(lDebug ? "X11(5)" : "X11");
    }
    else {
      INTERESTING(lDebug ? "X11-style(3)" : VARIANT_OR("X11-style"));
    }
  }
  else if (INFILE(_LT_X11_3)) {
    if (INFILE(_LT_MARKUS_KUHN_LICENSE)) {
      INTERESTING("HPND-Markus-Kuhn");
    }
    else if (mCR_X11()) {
      INTERESTING(lDebug ? "X11(6)" : "X11");
    }
    /*
    * Unix System Laboratories
    */
    else if (INFILE(_CR_USL_EUR)) {
      INTERESTING(lDebug ? "USLE(2)" : "USL-Europe");
    }
    else {
      INTERESTING(lDebug ? "X11-style(4)" : VARIANT_OR("X11-style"));
    }
  }
  else if (INFILE(_LT_X11_4)) {
    if (mCR_X11()) {
      INTERESTING(lDebug ? "X11(7)" : "X11");
    }
    else {
      INTERESTING(lDebug ? "X11-style(5)" : "X11-style");
    }
  }
  else if (INFILE(_PHR_X11_1) || INFILE(_PHR_X11_2)) {
    INTERESTING(lDebug ? "PHR(X11)" : "X11");
  }
  else if (INFILE(_LT_X11_STYLE)) {
    INTERESTING(lDebug ? "X11-style(6)" : "X11-style");
  }
  /*
   * ISC License
   */
  if (INFILE(_PHR_ISC_1) || INFILE(_PHR_ISC_2) || HASTEXT(_URL_ISC, REG_EXTENDED)
      || INFILE(_TITLE_ISC)) {
    INTERESTING(lDebug ? "PHR(ISC)" : "ISC");
    lmem[_mISC] = 1;
  }
  else if (INFILE(_LT_MIT_4) && INFILE(_PHR_NO_WARRANTY_12)) {
    INTERESTING(lDebug ? "ISC(MIT-style(4))" : "ISC");
    lmem[_mISC] = 1;
  }
  else if (INFILE(_LT_MIT_8) && INFILE(_CR_ISC)) {
    INTERESTING(lDebug ? "ISC(MIT-style(8))" : "ISC");
    lmem[_mISC] = 1;
  }
  cleanLicenceBuffer();
  /*
   * NTP License, note that NTP license text is detected with _LT_BSD_2
   */
  if (INFILE(_TITLE_NTP)) {
    INTERESTING("NTP");
    lmem[_mNTP] = 1;
  }
  cleanLicenceBuffer();
  /* MirOS License (MirOS) */
  if (INFILE(_TITLE_MIROS)) {
    INTERESTING("MirOS");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  /* Libpng license */
  if (INFILE(_TITLE_LIBPNG) && NOT_INFILE(_TITLE_ZLIB_LIBPNG)) {
    INTERESTING(LIBPNG_NAME());
  }
  else if (INFILE(_LT_W3C_1)) {
    if (INFILE(_CR_W3C)) {
      INTERESTING(lDebug ? "W3C(1)" : "W3C");
    }
    else {
      INTERESTING(lDebug ? "W3C-style(1)" : "W3C-style");
    }
    lmem[_fW3C] = 1;
  }
  else if (!lmem[_mNTP] && !lmem[_mPYTHON] && !lmem[_fBSD] && INFILE(_LT_W3C_2)) {
    if (INFILE(_LT_W3C_19980720)) {
      INTERESTING("W3C-19980720");
    }
    else if (INFILE(_CR_W3C)) {
      INTERESTING(lDebug ? "W3C(2)" : "W3C");
    }
    else {
      INTERESTING(lDebug ? "W3C-style(2)" : "W3C-style");
    }
    lmem[_fW3C] = 1;
  }
  else if (INFILE(_LT_W3C_3)) {
    if (INFILE(_LT_W3C_8)) {
      if (INFILE(_LT_W3C_20021231)) {
        INTERESTING("W3C");
      }
      else if (INFILE(_LT_W3C_20150513)) {
        INTERESTING("W3C-20150513");
      }
    }
    else if (INFILE(_CR_W3C)) {
      INTERESTING(lDebug ? "W3C(3)" : "W3C");
    }
    else if (INFILE(_LT_W3Cref4)) {
      INTERESTING(lDebug ? "W3C(ref4)" : "W3C");
    }
    else {
      INTERESTING(lDebug ? "W3C-style(3)" : VARIANT_OR("W3C-style"));
    }
    lmem[_fW3C] = 1;
  }
  else if (INFILE(_LT_W3C_4) && NOT_INFILE(_LT_PNG_ZLIB_2)) {
    if (INFILE(_LT_HTMLTIDY)) {
      INTERESTING("HTMLTIDY");
    }
    else if (INFILE(_CR_W3C)) {
      INTERESTING(lDebug ? "W3C(4)" : "W3C");
    }
    else {
      INTERESTING(lDebug ? "W3C-style(4)" : "W3C-style");
    }
    lmem[_fW3C] = 1;
  }
  else if (INFILE(_LT_W3C_5)) {
    if (INFILE(_CR_W3C)) {
      INTERESTING(lDebug ? "W3C(5)" : "W3C");
    }
    else {
      INTERESTING(lDebug ? "W3C-style(5)" : "W3C-style");
    }
    lmem[_fW3C] = 1;
  }
  /* Both DocBook licenses share this sentence */
  else if (INFILE(_LT_W3C_6) && NOT_INFILE(_LT_DOCBOOK)) {
    if (INFILE(_CR_W3C)) {
      INTERESTING(lDebug ? "W3C(6)" : "W3C");
    }
    else {
      INTERESTING(lDebug ? "W3C-style(6)" : "W3C-style");
    }
    lmem[_fW3C] = 1;
  }
  else if (INFILE(_LT_W3C_7)) {
    if (INFILE(_CR_W3C)) {
      INTERESTING(lDebug ? "W3C(7)" : "W3C");
    }
    else if (INFILE(_LT_OGC)) {
      INTERESTING("OGC");
    }
    else {
      INTERESTING(lDebug ? "W3C-style(7)" : "W3C-style");
    }
    lmem[_fW3C] = 1;
  }
  else if (INFILE(_LT_W3Cref1)) {
    INTERESTING(lDebug ? "W3C(ref1)" : "W3C");
    lmem[_fW3C] = 1;
  }
  else if (INFILE(_LT_W3Cref2)) {
    INTERESTING(lDebug ? "W3C(ref2)" : "W3C");
    lmem[_fW3C] = 1;
  }
  else if (INFILE(_LT_W3Cref3)) {
    INTERESTING(lDebug ? "W3C(ref3)" : "W3C");
    lmem[_fW3C] = 1;
  }
  else if (INFILE(_LT_W3Cref4)) {
    INTERESTING(lDebug ? "W3C(ref4)" : "W3C");
    lmem[_fW3C] = 1;
  }
  else if (URL_INFILE(_URL_W3C_20021231)) {
    INTERESTING(lDebug ? "W3C-20021231(url)" : "W3C");
    lmem[_fW3C] = 1;
  }
  else if (URL_INFILE(_URL_W3C_IP)) {
    INTERESTING(lDebug ? "W3C-IP(url)" : "W3C-IP");
    lmem[_fW3C] = 1;
  }
  else if (URL_INFILE(_URL_W3C)) {
    INTERESTING(lDebug ? "W3C(url)" : "W3C");
    lmem[_fW3C] = 1;
  }
  else if (INFILE(_TITLE_W3C)) {
    INTERESTING(lDebug ? "W3C(title)" : "W3C");
    lmem[_fW3C] = 1;
  }
  else if (!lmem[_mMIT] && INFILE(_LT_MIT_3)) {
    if (INFILE(_LT_NTP_0)) {
      INTERESTING("NTP-0");
    }
    else if (mCR_MIT()) {
      INTERESTING(lDebug ? "MIT(8)" : "MIT");
    }
    else {
      INTERESTING(lDebug ? "MIT-style(6)" : "MIT-style");
    }
    lmem[_mMIT] = 1;
  }
  else if (!lmem[_mMIT] && INFILE(_LT_MIT_4)) {
    if (mCR_MIT()) {
      INTERESTING(lDebug ? "MIT(9)" : "MIT");
    }
    else if (!lmem[_mISC] && mCR_FSF()) {
      INTERESTING(lDebug ? "FSF(7)" : "FSF");
    }
    else if (!lmem[_mISC]) {
      INTERESTING(lDebug ? "MIT-style(13)" : VARIANT_OR("MIT-style"));
    }
    lmem[_mMIT] = 1;
  }
  else if (!lmem[_mMIT] && INFILE(_LT_MIT_8)) {
    if (INFILE(_CR_VIXIE)) {
      INTERESTING("Vixie");
    }
    else if (INFILE(_LT_0BSD)) {
      INTERESTING("0BSD");
    }
    else if (mCR_MIT()) {
      INTERESTING(lDebug ? "MIT(10)" : "MIT");
    }
    else if ((HASTEXT(_TEXT_TU_BERLIN, 0) || INFILE(_LT_TU_BERLIN_NOTICE)) && HASTEXT(_LT_FREE_87,0)) {
      INTERESTING("TU-Berlin-2.0");
    }
    else {
      INTERESTING(lDebug ? "MIT-style(8)" : "MIT-style");
    }
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_LT_MIT_9)) {
    if (INFILE(_CR_SLEEPYCAT)) {
      MEDINTEREST(lDebug ? "Sleepycat(2)" : "Sleepycat");
    }
    else if (INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(mit)" : "BSD");
      lmem[_fBSD] = 1;
    }
    else if (INFILE(_CR_SUN)) {
      INTERESTING(lDebug ? "SUN(mit)" : "SUN");
      lmem[_fBSD] = 1;
    }
    else if (!lmem[_mMIT] && mCR_MIT()) {
      INTERESTING(lDebug ? "MIT(11)" : "MIT");
      lmem[_mMIT] = 1;
    }
    else if (!lmem[_mMIT]) {
      /*
       * Tcl/Tk license has MIT phrase
       */
      if (INFILE(_LT_TCL)) {
        INTERESTING("TCL");
        lmem[_fTCL] = 1;
      }
      else {
        INTERESTING(lDebug ? "MIT-style(9)" : "MIT-style");
        lmem[_mMIT] = 1;
      }
    }
  }
  else if (INFILE(_LT_MIT_10)) {
    if (!lmem[_mMIT] && mCR_MIT()) {
      INTERESTING(lDebug ? "MIT(12)" : "MIT");
      lmem[_mMIT] = 1;
    }
    else {
      INTERESTING(lDebug ? "MIT-style(10)" : "MIT-style");
      lmem[_mMIT] = 1;
    }
  }
  else if ((INFILE(_LT_MIROS_PREAMBLE) || INFILE(_TITLE_MIROS)) && INFILE(_LT_MIT_11)) {
    INTERESTING(lDebug ? "MIT-style(MirOS)" : "MirOS");
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_LT_MIT_11)) {
    INTERESTING(lDebug ? "MIT-style(11)" : "MIT-style");
    lmem[_mMIT] = 1;
  }
  else if (!lmem[_mMIT] && INFILE(_LT_MITDOC)) {
    if (mCR_MIT()) {
      INTERESTING(lDebug ? "MIT(13)" : "MIT");
    }
    else {
      INTERESTING(lDebug ? "MIT-style(12)" : VARIANT_OR("MIT-style"));
    }
    lmem[_mMIT] = 1;
  }
  else if (!lmem[_mMIT] && INFILE(_LT_MIT_0) && NOT_INFILE(_LT_ECL)) {
    INTERESTING(lDebug ? "MIT(0)" : VARIANT_OR("MIT-style"));
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_LT_MIT_14)) {
    INTERESTING(lDebug ? "MIT-style(14)" : "MIT-style");
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_LT_MIT_15)) {
    INTERESTING(lDebug ? "MIT-style(15)" : "ISC-style");
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_LT_MPL_OR_MITX)) {
    if (!lmem[_mMPL]) {
      cp = MPLVERS();
      INTERESTING(lDebug ? "MPL(with-MIT)" : cp);
      lmem[_mMPL] = 1;
    }
    if (!lmem[_mMIT]) {
      INTERESTING(lDebug ? "MIT(with-MPL)" : "MIT");
      lmem[_mMIT] = 1;
    }
  }
  else if (!lmem[_mMIT] && (URL_INFILE(_URL_MIT) || URL_INFILE(_URL_MIT_ROCK))) {
    INTERESTING(lDebug ? "MIT(url)" : "MIT");
    lmem[_mMIT] = 1;
  }
  else if ((HASTEXT(_TEXT_TU_BERLIN, 0) || INFILE(_LT_TU_BERLIN_NOTICE)) && HASTEXT(_LT_FREE_87,0)) {
    INTERESTING("TU-Berlin-1.0");
  }
  else if (INFILE(_LT_NIST_1) && INFILE(_LT_NIST_2)) {
    INTERESTING(lDebug ? "NIST" : "MIT-style");
  }
  else if (INFILE(_LT_FSFAP)) {
    INTERESTING("FSFAP");
  }
  cleanLicenceBuffer();
  /*
   * Freeware with attribution (no registered copyright, attribution-only)
   */
  if (INFILE(_LT_Freeware_Attribution) || INFILE(_LT_Freeware_Attribution_2)) {
    INTERESTING("Freeware-Attribution");
  }
  cleanLicenceBuffer();
  /*
   * Generic CopyLeft licenses
   */
  if (INFILE(_LT_COPYLEFT_1)) {
    INTERESTING("CopyLeft-1");
  }
  else if (INFILE(_LT_COPYLEFT_2)) {
    INTERESTING("CopyLeft-2");
  }
  cleanLicenceBuffer();
  /*
   * OpenContent license
   */
  if (INFILE(_LT_OPENCONTENT)) {
    if (INFILE(_TITLE_OPENCL10)) {
      INTERESTING("OCL-1.0");
    }
    else if (INFILE(_TITLE_OPENCL)) {
      INTERESTING("OCL");
    }
    else {
      INTERESTING("OCL-style");
    }
  }
  cleanLicenceBuffer();
  /*
   * jpeg/netpbm and png/zlib and others...
   */
  if (INFILE(_TITLE_ZLIB) || INFILE(_PHR_ZLIB_SAME)) {
    INTERESTING("Zlib");
  }
  else if (INFILE (_LT_TRUECRYPT_30)) {
    INTERESTING("TrueCrypt-3.0");
  }
  else if (INFILE(_TITLE_LIBPNG) && NOT_INFILE(_TITLE_ZLIB_LIBPNG)) {
    INTERESTING(LIBPNG_NAME());
  }
  /* IJG */
  else if (INFILE(_LT_JPEG_1)) {
    INTERESTING(lDebug ? "JPEG(1)" : INFILE(_PHR_IJG_SHORT) ? "IJG-short" : "IJG");
    lmem[_fIJG] = 1;
  }
  else if (INFILE(_LT_JPEG_2) && HASTEXT(_TITLE_IJG_2, 0)) {
    INTERESTING(lDebug ? "JPEG(2)" : INFILE(_PHR_IJG_SHORT) ? "IJG-short" : "IJG");
    lmem[_fIJG] = 1;
  }
  /* Zlib */
  else if (INFILE(_SPDX_zlib_acknowledgement)) {
    INTERESTING("zlib-acknowledgement");
  }
  else if (!lmem[_fREAL] && (INFILE(_SPDX_Zlib))) {
    INTERESTING("Zlib");
  }
  else if (INFILE(_LT_PNG_ZLIB_1) && HASTEXT(_LT_PNG_ZLIB_CLAUSE_1, 0) && HASTEXT(_LT_PNG_ZLIB_CLAUSE_2, REG_EXTENDED) && HASTEXT(_LT_PNG_ZLIB_CLAUSE_3, 0)) {
    INTERESTING(lDebug ? "ZLIB(1)" : "Zlib");
  }
  else if (INFILE(_LT_PNG_ZLIBref4) && NOT_INFILE(_LT_PNG_ZLIBref4_EXHIBIT)) {
    INTERESTING(lDebug ? "ZLIB(6)" : "Zlib");
  }
  else if (!lmem[_fW3C] && INFILE(_LT_PNG_ZLIB_2)) {
    if (INFILE(_LT_libmng_2007_Clause_1)) {
      if (HASTEXT(_LT_libmng_2007_1, 0)) {
        INTERESTING("libmng-2007");
      }
      else if (INFILE(_LT_libpng_20_Clause_1)) {
        INTERESTING("libpng-2.0");
      }
    }
    else {
      INTERESTING(lDebug ? "PNG/ZLIB(2)" : LIBPNG_NAME());
    }
  }
  else if (INFILE(_LT_PNG_ZLIBref1)) {
    INTERESTING(lDebug ? "ZLIB(3)" : "Zlib");
  }
  else if (INFILE(_LT_PNG_ZLIBref2)) {
    INTERESTING(lDebug ? "ZLIB(4)" : "Zlib");
  }
  else if (INFILE(_LT_PNG_ZLIBref3)) { /* might be zlib/libpng license, not sure */
    INTERESTING(lDebug ? "ZLIB(5)" : "Zlib-possibility");
  }
  else if (!LVAL(_TEXT_GNU_LIC_INFO) && (URL_INFILE(_URL_ZLIB_1) || URL_INFILE(_URL_ZLIB_2))) {
    INTERESTING(lDebug ? "ZLIB(url)" : "Zlib");
  }

  if (INFILE(_LT_INFO_ZIP) || URL_INFILE(_URL_INFO_ZIP)) {
    INTERESTING("Info-ZIP");
  }
  cleanLicenceBuffer();
  /*
   * IETF (primarily docs, RFCs, and protocol/standard proposals) .  This
   * one is a little strange as text-formatters that print this license
   * will occasionally split the text across a page boundary.  Here we
   * look for 2 separate footprints.
   */
  if (INFILE(_LT_IETF_1) || INFILE(_LT_IETF_2) || INFILE(_LT_IETF_3) ||
      INFILE(_LT_IETF_4)) {
    if (mCR_IETF()) {
      INTERESTING("IETF");
    }
    else if (INFILE(_LT_IETF_5)) {
      INTERESTING("IETF");
    }
    else if (HASTEXT(_LT_IETF_7, 0)) {
      INTERESTING("IETF");
    }
    else if (INFILE(_CR_OASIS)) {
      INTERESTING("OASIS");
    }
    else {
      INTERESTING("IETF-style");
    }
  }
  /*
   * IETF Trust's Legal Provisions
   */
  else if (INFILE(_LT_IETF_6)) {
    INTERESTING("IETF");
  }
  /*
   * Contributions to IETF Standard Process
   */
  else if (INFILE(_LT_IETF_7)) {
    INTERESTING("IETF-contribution");
  }
  cleanLicenceBuffer();
  /*
   * CDDL
   */
  if (INFILE(_PHR_CDDL_1) || HASTEXT(_PHR_CDDL_2, REG_EXTENDED)) {
      cp = CDDLVERS();
      INTERESTING(cp);
      lmem[_mCDDL] = 1;
  }
  cleanLicenceBuffer();
  /*
   * MPL (Mozilla)
   * ... Sun SISSL and one Mozilla licensing derivative share wording
   */
  if (!lmem[_fREAL] && NOT_INFILE(_LT_CPALref) && NOT_INFILE(_TITLE_GSOAP) &&
      (INFILE(_LT_MPL_OR) || INFILE(_TITLE_MPL_ref))) {
    cp = MPLVERS(); /* NPL, too */
    INTERESTING(lDebug ? "MPL/NPL#2" : cp);
    lmem[_mMPL] = 1;
  }
  if (INFILE(_LT_CPALref)) {
    if (INFILE(_TITLE_CPAL10)) {
      INTERESTING(lDebug ? "CPAL_v1.0(#2)" : "CPAL-1.0");
      lmem[_mMPL] = 1;
      lmem[_fATTRIB] = 1;
    }
    else if (INFILE(_TITLE_CPAL)) {
      INTERESTING(lDebug ? "CPAL(#2)" : "CPAL");
      lmem[_mMPL] = 1;
      lmem[_fATTRIB] = 1;
    }
  }
  else if (INFILE(_LT_CPAL_V1_ref)) {
    INTERESTING(lDebug ? "CPAL_v1.0(#3)" : "CPAL-1.0");
    lmem[_mMPL] = 1;
    lmem[_fATTRIB] = 1;
  }
  else if (INFILE(_TITLE_CPAL10) || INFILE(_TITLE_CPAL_ABBREV)) {
    INTERESTING(lDebug ? "CPAL_v1.0(#4)" : "CPAL-1.0");
    lmem[_mMPL] = 1;
    lmem[_fATTRIB] = 1;
  }

  /*
   * Server Side Public License
   */
  if (INFILE(_TITLE_SSPL) || INFILE(_PHR_SSPL_ref) || URL_INFILE(_URL_SSPL)) {
    INTERESTING("SSPL-1.0");
  }

  /*
   * Sonar Source-Available License
   */
  if (INFILE(_TITLE_SSAL_101)) {
    INTERESTING(lDebug ? "SSAL(title)" : "SSAL-1.0.1");
  }
  else if (INFILE(_TITLE_SSAL_10) || INFILE(_PHR_SSAL_ABBREV)) {
    /* v1.0's title is a prefix of v1.0.1's, so this must stay below it */
    INTERESTING(lDebug ? "SSAL(title)" : "SSAL-1.0");
  }
  else if (INFILE(_TITLE_SSAL) || INFILE(_LT_SSAL)) {
    /* named or quoted, but with no version anywhere to pin it to */
    INTERESTING(lDebug ? "SSAL(bare)" : "SSAL");
  }
  if (!lmem[_mMPL] && INFILE(_LT_MPL_2)) {
    if (INFILE(_TITLE_SISSL)) {
      cp = SISSLVERS();
      INTERESTING(lDebug ? "SISSL(MPL)" : cp);
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_TITLE_SUN_PL10)) {
      INTERESTING("SPL-1.0");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_TITLE_SUN_PL)) {
      INTERESTING("SPL");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_TITLE_IDPL_V10)) {
      INTERESTING("IDPL-1.0");
      lmem[_mMPL] = 1;
    }
    else if (INFILE(_TITLE_IDPL)) {
      INTERESTING("IDPL");
      lmem[_mMPL] = 1;
    }
    else if (INFILE(_TITLE_INTERBASE)) {
      INTERESTING("Interbase-1.0");
      lmem[_mMPL] = 1;
    }
    else if (INFILE(_TITLE_NETIZEN_V10)) {
      INTERESTING("NOSL-1.0");
      lmem[_mMPL] = 1;
    }
    else if (INFILE(_TITLE_NETIZEN)) {
      INTERESTING(lDebug ? "NOSL(#1)" : "NOSL");
      lmem[_mMPL] = 1;
    }
    else if (INFILE(_TITLE_TPL10)) {
      INTERESTING(lDebug ? "TPL(v1.0#1)" : "MPL.TPL-1.0");
      lmem[_mMPL] = 1;
    }
    else if (INFILE(_TITLE_TPL)) {
      INTERESTING(lDebug ? "TPL(#1)" : "MPL.TPL");
      lmem[_mMPL] = 1;
    }
    else if (INFILE(_TITLE_GSOAP_V13)) {
      INTERESTING("gSOAP-1.3b");
      lmem[_mGSOAP] = 1;
    }
    else if (INFILE(_TITLE_GSOAP)) {
      INTERESTING("gSOAP");
      lmem[_mGSOAP] = 1;
    }
    else if (INFILE(_TITLE_FLASH2XML10)) {
      INTERESTING("Flash2xml-1.0");
    }
    else if (INFILE(_TITLE_NOKIA10A)) {
      INTERESTING("Nokia");
      lmem[_mMPL] = 1;
    }
    else if (INFILE(_LT_NOKIA)) {
      INTERESTING("Nokia");
      lmem[_mMPL] = 1;
    }
    else if (INFILE(_TITLE_OPENPL10)) {
      INTERESTING("OPL-1.0");
    }
    else if (INFILE(_TITLE_SNIA_V11)) {
      INTERESTING("SNIA-1.1");
    }
    else if (INFILE(_TITLE_SNIA_V10)) {
      INTERESTING("SNIA-1.0");
    }
    else if (INFILE(_TITLE_CPAL10)) {
      INTERESTING(lDebug ? "CPAL_v1.0(#1)" : "CPAL-1.0");
      lmem[_mMPL] = 1;
      lmem[_fATTRIB] = 1;
    }
    else if (INFILE(_TITLE_CPAL)) {
      INTERESTING(lDebug ? "CPAL(#1)" : "CPAL");
      lmem[_mMPL] = 1;
      lmem[_fATTRIB] = 1;
    }
    else if (HASTEXT(_TEXT_MOZNET, REG_EXTENDED)) {
      if (INFILE(_TITLE_SUGARCRM_PL)) {
        INTERESTING("SugarCRM-1.1.3");
        lmem[_mMPL] = 1;
        lmem[_fATTRIB] = 1;
      }
      else if (!lmem[_mMPL] && !lmem[_fREAL] && INFILE(_TITLE_MOZNET_PL)) {
        cp = MPLVERS(); /* NPL, too */
        INTERESTING(lDebug ? "MPL/NPL#1" : cp);
        lmem[_mMPL] = 1;
      }
    }
    else if (INFILE(_TITLE_RHeCos_V11)) {
      INTERESTING("RHeCos-1.1");
    }
    else if (INFILE(_TITLE_CYGNUS_ECOS_V10)) {
      INTERESTING("Cygnus-eCos-1.0");
    }
    else if (INFILE(_TITLE_H2_V10)) {
      INTERESTING("H2-1.0");
    }
    else {
      if (!lmem[_mCDDL]) {
        INTERESTING("MPL-style");
        lmem[_mMPL] = 1;
      }
    }
  }
  else if (!lmem[_mMPL] && (INFILE(_LT_NPLref) || INFILE(_LT_NPL_1))) {
    cp = MPLVERS(); /* NPL, too */
    INTERESTING(lDebug ? "MPL/NPL#3" : cp);
    lmem[_mMPL] = 1;
  }
  else if (!lmem[_mMPL] && INFILE(_LT_MPLref1)) {
    cp = MPLVERS(); /* NPL, too */
    INTERESTING(lDebug ? "MPL/NPL-ref#1" : cp);
    lmem[_mMPL] = 1;
  }
  else if (!lmem[_mMPL] && INFILE(_LT_IDPLref)) {
    if (INFILE(_TITLE_IDPL_V10)) {
      INTERESTING(lDebug ? "IDPL-v1(ref)" : "IDPL-1.0");
    }
    else {
      INTERESTING(lDebug ? "IDPL(ref)" : "IDPL");
    }
    lmem[_mMPL] = 1;
  }
  else if (!lmem[_mMPL] && !lmem[_mLIBRE] && !lmem[_fREAL] &&
      !LVAL(_TEXT_GNU_LIC_INFO) && INFILE(_LT_MPLref2)) {
    cp = MPLVERS(); /* NPL, too */
    INTERESTING(lDebug ? "MPL/NPL-ref#2" : cp);
    lmem[_mMPL] = 1;
  }
  else if (!lmem[_mMPL] && !lmem[_mLIBRE] && !lmem[_fREAL] &&
      !LVAL(_TEXT_GNU_LIC_INFO) && INFILE(_TITLE_MOZNET_PL)) {
    cp = MPLVERS(); /* NPL, too */
    INTERESTING(lDebug ? "MPL/NPL#4" : cp);
    lmem[_mMPL] = 1;
  }
  else if (!lmem[_mMPL] && INFILE(_TITLE_NETSCAPE_EULA)) {
    INTERESTING("NPL-EULA");
    lmem[_mMPL] = 0;
  }
  else if (INFILE(_LT_NPL_2)) {
    INTERESTING(lDebug ? "NPL(#1)" : "NPL");
    lmem[_mMPL] = 0;
  }
  else if (INFILE(_TITLE_OPENPL)) {
    INTERESTING(lDebug ? "OPL(title)" : "OPL-style");
  }
  cleanLicenceBuffer();
  /*
   * Microsoft licenses: open and proprietary/EULA
   */
  if (INFILE(_LT_MSCORP_SSLref)) {
    INTERESTING(lDebug ? "MS-SSL(ref)" : "MS-SSL");
    lmem[_fMSCORP] = 1;
  }
  if (INFILE(_LT_MSCORP_PL)) {
    int ms_l = INFILE(_LT_MSCORP_LIMITED);
    int ms_r = INFILE(_LT_MSCORP_RL);
    if (ms_r && ms_l) {
      INTERESTING("MS-LRL");
    }
    else if (ms_r) {
      INTERESTING(lDebug ? "MS-RL(#1)" : "MS-RL");
    }
    else if (ms_l) {
      INTERESTING("MS-LPL");
    }
    else {
      INTERESTING(lDebug ? "MS-PL(#1)" : "MS-PL");
    }
  }
  else if (INFILE(_LT_MSCORP_LIMITEDref1)) {
    INTERESTING("MS-LPL");
    lmem[_fMSCORP] = 1;
  }

  if (INFILE(_TEXT_MICROSOFT)) {
    if (INFILE(_LT_MSCORP_INDEMNIFY)) {
      INTERESTING("MS-indemnity");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_IP_1)) {
      INTERESTING(lDebug ? "MS-IP(1)" : "MS-IP");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_IP_2)) {
      INTERESTING(lDebug ? "MS-IP(2)" : "MS-IP");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_PLref1)) {
      INTERESTING(lDebug ? "MS-PL(ref1)" : "MS-PL");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_PLref2)) {
      INTERESTING(lDebug ? "MS-PL(ref2)" : "MS-PL");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_PLref3)) {
      INTERESTING(lDebug ? "MS-PL(ref3)" : "MS-PL");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_RLref)) {
      INTERESTING(lDebug ? "MS-RL(ref)" : "MS-RL");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_TITLE_MSCORP_RL)) {
      INTERESTING(lDebug ? "MS-RL(title)" : "MS-RL");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_TITLE_MSCORP_PL)) {
      INTERESTING(lDebug ? "MS-PL(title)" : "MS-PL");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_REFLIC)) {
      INTERESTING("MRL");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_EULA_1) ||
        INFILE(_TITLE_MSCORP_EULA)) {
      INTERESTING(lDebug ? "MS-EULA(1)" : "MS-EULA");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_EULA_2)) {
      INTERESTING(lDebug ? "MS-EULA(2)" : "MS-EULA");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_EULA_3)) {
      INTERESTING(lDebug ? "MS-EULA(3)" : "MS-EULA");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_EULA_4)) {
      INTERESTING(lDebug ? "MS-EULA(4)" : "MS-EULA");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_EULA_5)) {
      INTERESTING(lDebug ? "MS-EULA(5)" : "MS-EULA");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_EULA_6)) {
      INTERESTING(lDebug ? "MS-EULA(6)" : "MS-EULA");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_1)) {
      INTERESTING(lDebug ? "MS(1)" : "Microsoft");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_2)) {
      INTERESTING(lDebug ? "MS(2)" : "Microsoft");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_3)) {
      INTERESTING(lDebug ? "MS(3)" : "Microsoft");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_4)) {
      INTERESTING(lDebug ? "MS(4)" : "Microsoft");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORP_5)) {
      INTERESTING(lDebug ? "MS(5)" : "Microsoft");
      lmem[_fMSCORP] = 1;
    }
    else if (INFILE(_LT_MSCORPref1)) {
      INTERESTING("Microsoft");
      lmem[_fMSCORP] = 1;
    }
  }
  cleanLicenceBuffer();
  /*
   * Santa Cruz Operation (SCO)
   */
  if (INFILE(_LT_SCO_COMM) && INFILE(_CR_SCO)) {
    INTERESTING("SCO.commercial");
  }
  cleanLicenceBuffer();
  /*
   * Zonealarm
   */
  if (INFILE(_LT_ZONEALARM) && INFILE(_TITLE_ZONEALARM_EULA)) {
    INTERESTING("ZoneAlarm-EULA");
  }
  cleanLicenceBuffer();
  /*
   * Ximian
   */
  if (HASTEXT(_TEXT_XIMIAN, 0)) {
    if (INFILE(_CR_XIMIAN)) {
      if (INFILE(_LT_XIMIAN)) {
        if (INFILE(_TITLE_XIMIANLOGO10)) {
          INTERESTING("Ximian-1.0");
        }
        else if (INFILE(_TITLE_XIMIANLOGO)) {
          INTERESTING("Ximian");
        }
      }
    }
  }
  cleanLicenceBuffer();
  /*
   * Xerox
   */
  /* The Xerox license is also used under other copyright holders */
  if (HASTEXT(_TEXT_XEROX, 0) || INFILE(_LT_XEROX_EXPORT)) {
    if (INFILE(_LT_XEROX_1) || INFILE(_LT_XEROX_2)) {
      if (INFILE(_CR_XEROX_1) || INFILE(_CR_XEROX_2)) {
        INTERESTING("Xerox");
      }
      else {
        INTERESTING("Xerox-style");
      }
    }
  }
  cleanLicenceBuffer();
  /*
   * Artifex Software
   */
  if (INFILE(_LT_ARTIFEX) && INFILE(_CR_ARTIFEX)) {
    INTERESTING("Artifex");
  }
  cleanLicenceBuffer();
  /*
   * AGE logic
   */
  if (INFILE(_LT_AGE) && INFILE(_CR_AGE)) {
    INTERESTING("AGE-Logic");
  }
  cleanLicenceBuffer();
  /*
   * OpenSSL
   */
  if (INFILE(_LT_OPENSSLref1) || INFILE(_LT_OPENSSLref2) ||
      INFILE(_LT_OPENSSLref3) || INFILE(_LT_OPENSSLref4) ||
      INFILE(_LT_OPENSSLref6) || INFILE(_LT_OPENSSLref7) ||
      INFILE(_LT_OPENSSLref8) || INFILE(_LT_OPENSSLref9) ) {
    INTERESTING(lDebug ? "OpenSSL(ref)" : OPENSSL_NAME());
  }
  else if (INFILE(_SPDX_OpenSSL) || INFILE(_URL_OPENSSL)) {
    INTERESTING(lDebug ? "OpenSSL(phr)" : "OpenSSL");
  }
  cleanLicenceBuffer();
  /*
   * Dual OpenSSL SSLeay
   */
  if (INFILE(_LT_COMBINED_OPENSSL_SSLEAY)) {
    INTERESTING("OpenSSL");
    INTERESTING("SSLeay");
  }
  cleanLicenceBuffer();
  /*
   * Ruby. Ruby is a dual license which allows distribution also under GPL.
   * GPL was earlier recognized beside Ruby here but GPL was not identified
   * in all Ruby cases. Therefore GPL statements have bee removed.
   */
  if (INFILE(_LT_RUBY) || INFILE(_TITLE_RUBY) || INFILE(_PHR_RUBY_SAME)) {
    INTERESTING("Ruby");
    lmem[_fRUBY] = 1;
  }
  else if (INFILE(_LT_RUBYref1)) {
    INTERESTING(lDebug ? "Ruby(ref1)" : "Ruby");
  }
  else if (INFILE(_LT_RUBYref2)) {
    INTERESTING(lDebug ? "Ruby(ref2)" : "Ruby");
  }
  else if (INFILE(_LT_RUBYref3)) {
    INTERESTING(lDebug ? "Ruby(ref3)" : "Ruby");
  }
  else if (INFILE(_LT_RUBYref4)) {
    INTERESTING(lDebug ? "Ruby(ref4)" : "Ruby");
  }
  else if (INFILE(_LT_RUBYref5)) {
    INTERESTING(lDebug ? "Ruby(ref5)" : "Ruby");
  }
  else if (INFILE(_LT_RUBYref6)) {
    INTERESTING(lDebug ? "Ruby(ref6)" : "Ruby");
  }
  cleanLicenceBuffer();
  /*
   * Python and EGenix.com look a bit alike
   * Q: should all these Python rhecks be a family-check like OpenLDAP?
   */
  if (INFILE(_LT_EGENIX_COM)) {
    INTERESTING("eGenix");
  }
  else if (INFILE(_LT_PYTHON_4)) {
        INTERESTING("Python-2.0");
        lmem[_mPYTHON] = 1;
       }
  else if (!lmem[_mPYTHON] && lmem[_mPYTH_TEXT]) {
    if (INFILE(_LT_PYTHON_1) || INFILE(_LT_PYTHON_2)) {
      if (INFILE(_LT_CNRI_PYTHON_GPL)) {
        INTERESTING("CNRI-Python-GPL-Compatible");
        lmem[_mGPL] = 1;
      }
      else if (INFILE(_CR_PYTHON) || INFILE(_TITLE_PYTHON)) {
        cp = PYTHVERS();
        INTERESTING(lDebug ? "Python(1)" : cp);
      }
      else if (INFILE(_LT_CNRI_PYTHON_1)) {
        INTERESTING("CNRI-Python");
      }
      else if (INFILE(_LT_CNRI_JYTHON)) {
        INTERESTING("CNRI-Jython");
      }
      else {
        INTERESTING("Python-style");
      }
      lmem[_mPYTHON] = 1;
    }
    else if (INFILE(_SPDX_CNRI_Python_GPL_Compatible)) {
      INTERESTING("CNRI-Python-GPL-Compatible");
    }
    else if (INFILE(_SPDX_CNRI_Python)) {
      INTERESTING("CNRI-Python");
    }
    else if (INFILE(_LT_CNRI_PYTHON_2)) {
      INTERESTING("CNRI-Python");
    }
    else if (INFILE(_LT_PYTHON_3)) {
      cp = PYTHVERS();
      INTERESTING(lDebug ? "Python(4)" : cp);
      lmem[_mPYTHON] = 1;
    }
    else if (INFILE(_LT_PYTHONSTYLEref)) {
      cp = PYTHVERS();
      INTERESTING(lDebug ? "Python(ref1)" : "Python-style");
      lmem[_mPYTHON] = 1;
    }
    else if (!lmem[_mLIBRE] && (INFILE(_LT_PYTHONref1) ||
        INFILE(_LT_PYTHONref2))) {
      cp = PYTHVERS();
      INTERESTING(lDebug ? "Python(ref2)" : cp);
      lmem[_mPYTHON] = 1;
    }
    else if (!lmem[_mLIBRE] && !lmem[_fREAL] &&
        !LVAL(_TEXT_GNU_LIC_INFO) && INFILE(_LT_PYTHONref3)) {
      cp = PYTHVERS();
      INTERESTING(lDebug ? "Python(ref3)" : cp);
      lmem[_mPYTHON] = 1;
    }
    else if (!lmem[_mPYTHON] && URL_INFILE(_URL_PYTHON)) {
      cp = PYTHVERS();
      INTERESTING(lDebug ? "Python(url)" : cp);
      lmem[_mPYTHON] = 1;
    }
    else if (!lmem[_mPYTHON] && INFILE(_LT_PYTHON22ref)) {
      INTERESTING(lDebug ? "Python(22ref)" : "Python-2.2");
      lmem[_mPYTHON] = 1;
    }
  }
  if (!lmem[_mPYTHON] && INFILE(_TITLE_PYTHON_20_3)) {
    INTERESTING(lDebug ? "Python(title)" : "Python-2.0");
    lmem[_mPYTHON] = 1;
  }
  cleanLicenceBuffer();
  /*
   * Intel
   */
  if (INFILE(_LT_INTEL) && NOT_INFILE(_LT_REAL_RPSL)) {
    INTERESTING(lDebug ? "Intel(8)" : "Intel");
  }
  else if (INFILE(_LT_INTEL_6)) {
    INTERESTING(lDebug ? "Intel(9)" : "Intel-other");
  }
  else if (INFILE(_LT_INTEL_7)) {
    INTERESTING(lDebug ? "Intel(10)" : "Intel-other");
  }
  else if (INFILE(_LT_INTEL_WLAN)) {
    INTERESTING("Intel-WLAN");
  }
  else if (INFILE(_LT_INTEL_ACPI)) {
    INTERESTING("Intel-ACPI");
  }
  else if (INFILE(_SPDX_Intel_ACPI)) {
    INTERESTING("Intel-ACPI");
  }
  else if (INFILE(_LT_ISSL_1) && INFILE(_LT_ISSL_2)) {
    INTERESTING("ISSL");
  }
  else if (!lmem[_fREAL] && INFILE(_SPDX_Intel)) {
    INTERESTING("Intel");
  }
  else if (HASTEXT(_TEXT_INTELCORP, 0)) {
    if (INFILE(_LT_INTEL_1)) {
      if (INFILE(_LT_INTEL_FW)) {
        INTERESTING(lDebug ? "Intel(2)" : "Intel-only-FW");
      }
      else {
        INTERESTING(lDebug ? "Intel(3)" : "Intel");
      }
    }
    else if (INFILE(_LT_INTEL_2)) {
      INTERESTING(lDebug ? "Intel(4)" : "Intel");
    }
    else if (INFILE(_LT_INTEL_3)) {
      INTERESTING(lDebug ? "Intel(5)" : "Intel");
    }
    else if (INFILE(_LT_INTEL_4)) {
      INTERESTING(lDebug ? "Intel(6)" : "Intel");
    }
    else if (INFILE(_LT_INTEL_RESTRICT)) {
      INTERESTING("Intel.RESTRICTED");
    }
    else if (INFILE(_LT_INTEL_BINARY) && HASTEXT(_TEXT_INTELCORPBINARY, 0) && HASTEXT(_TEXT_NOMODIFICATION, 0)) {
      INTERESTING("Intel-Binary");
    }
  }
  else if (INFILE(_LT_INTEL_5)) {
    INTERESTING(lDebug ? "CPL(Intel)" : "CPL");
    INTERESTING(lDebug ? "Intel(7)" : "Intel");
  }
  else if (INFILE(_LT_INTEL_EULA)) {
    INTERESTING("Intel-EULA");
  }
  cleanLicenceBuffer();
  /*
   * Bellcore
   */
  if (INFILE(_LT_BELLCORE)) {
    if  (INFILE(_CR_BELLCORE)) {
      INTERESTING("Bellcore");
    }
    else {
      INTERESTING("Bellcore-style");
    }
  }
  cleanLicenceBuffer();
  /*
   * Purdue
   */
  if (INFILE(_LT_PURDUE) && INFILE(_CR_PURDUE) && HASTEXT(_TEXT_ALTERED_SOURCE, REG_EXTENDED) && HASTEXT(_TEXT_ORIGIN, 0)) {
    INTERESTING("Purdue");
    /* flag is set to avoid Cisco-style detection */
    lmem[_fPURDUE] = 1;
  }
  cleanLicenceBuffer();
  /*
   * Cisco systems
   */
  if (!lmem[_fPURDUE] && INFILE(_LT_CISCO)) {
    if (HASTEXT(_LT_PNG_ZLIB_CLAUSE_1, 0) &&
        HASTEXT(_LT_PNG_ZLIB_CLAUSE_2, REG_EXTENDED) &&
        HASTEXT(_LT_PNG_ZLIB_CLAUSE_3, 0)) {
      if (INFILE(_LT_Spencer_86_94_CLAUSE_1) && INFILE(_LT_Spencer_94_CLAUSE_2)) {
        INTERESTING("Spencer-94");
      }
      else {
        INTERESTING("Zlib-style");
      }
    }
    else if (INFILE(_CR_CISCO)) {
      INTERESTING("Cisco");
    }
    else {
      INTERESTING("Cisco-style");
    }
  }
  cleanLicenceBuffer();
  /*
   * HP
   */
  if (INFILE(_LT_HP_DEC)) {
    if (mCR_HP()) {
      INTERESTING(lDebug ? "HP(8)" : "HP");
    }
    else if (INFILE(_CR_ADOBE)) {
      INTERESTING(lDebug ? "Adobe(8)" : "Adobe");
    }
    else if (INFILE(_LT_GNUPLOT_1) && INFILE(_LT_GNUPLOT_2)) {
      INTERESTING("gnuplot");
    }
    else {
      INTERESTING(lDebug ? "HP-DEC-style(1)" : "HP-DEC-style");
    }
  }
  else if (HASTEXT(_TEXT_HP, REG_EXTENDED)) {
    if (INFILE(_LT_HP_1)) {
      INTERESTING(lDebug ? "HP(2)" : "HP");
    }
    else if (INFILE(_LT_HP_3) && INFILE(_LT_HP_snmp_pp)) {
      INTERESTING(lDebug ? "HP(3)" : "hp-snmp-pp");
    }
    else if (INFILE(_LT_HP_4)) {
      INTERESTING(lDebug ? "HP(4)" : "HP");
    }
    else if (INFILE(_LT_HP_5)) {
      INTERESTING(lDebug ? "HP(5)" : "HP");
    }
    else if (INFILE(_LT_HP_6)) {
      INTERESTING(lDebug ? "HP(6)" : "HP");
    }
    else if (INFILE(_LT_HP_7)) {
      INTERESTING(lDebug ? "HP(7)" : "HP");
    }
    else if (INFILE(_LT_COMPAQ_1)) {
      INTERESTING(lDebug ? "Compaq(1)" : "HP-Compaq");
    }
    else if (INFILE(_LT_HP_EULA1)) {
      INTERESTING(lDebug ? "HP-EULA(1)" : "HP-EULA");
    }
    else if (INFILE(_LT_HP_EULA2)) {
      INTERESTING(lDebug ? "HP-EULA(2)" : "HP-EULA");
    }
    else if (INFILE(_LT_HP_EULA3)) {
      INTERESTING(lDebug ? "HP-EULA(3)" : "HP-EULA");
    }
    else if (INFILE(_LT_HP_EULA4)) {
      INTERESTING(lDebug ? "HP-EULA(4)" : "HP-EULA");
    }
    else if (INFILE(_LT_COMPAQ_EULA)) {
      INTERESTING(lDebug ? "Compaq(EULA)" : "HP-Compaq");
    }
    else if (INFILE(_LT_HP_PROPRIETARY_1)) {
      INTERESTING(lDebug ? "HP-prop(1)" : "HP-Proprietary");
    }
    else if (INFILE(_LT_HP_PROPRIETARY_2)) {
      INTERESTING(lDebug ? "HP-prop(2)" : "HP-Proprietary");
    }
    else if (INFILE(_LT_HP_PROPRIETARY_3)) {
      INTERESTING(lDebug ? "HP-prop(3)" : "HP-Proprietary");
    }
    else if (INFILE(_LT_HP_IBM_1)) {
      INTERESTING(lDebug ? "HP+IBM(1)" : "HP+IBM");
    }
    else if (INFILE(_LT_HP_IBM_2)) {
      INTERESTING(lDebug ? "HP+IBM(2)" : "HP+IBM");
    }
    else if (!lmem[_mHP] && INFILE(_CR_DEC) && INFILE(_LT_DEC_1)) {
      INTERESTING(lDebug ? "HP-DEC(3)" : "HP-DEC");
      lmem[_mHP] = 1;
    }
    else if (!lmem[_mHP] && INFILE(_CR_DEC) && INFILE(_LT_DEC_2)) {
      INTERESTING(lDebug ? "HP-DEC(4)" : "HP-DEC");
      lmem[_mHP] = 1;
    }
    else if (INFILE(_LT_EDS_1) && INFILE(_CR_EDS)) {
      INTERESTING(lDebug ? "HP-EDS(1)" : "HP");
    }
    else if (INFILE(_LT_EDS_2) && INFILE(_CR_EDS)) {
      INTERESTING(lDebug ? "HP-EDS(2)" : "HP");
    }
  }
  else if (!lmem[_mHP] && INFILE(_LT_DEC_1)) {
    INTERESTING(lDebug ? "HP-DEC-style(2)" : "HP-DEC-style");
  }
  else if (!lmem[_mHP] && INFILE(_LT_DEC_2)) {
    INTERESTING(lDebug ? "HP-DEC-style(3)" : "HP-DEC-style");
  }
  else if (INFILE(_LT_HP_4)) {
    INTERESTING(lDebug ? "HP-style(1)" : "HP-style");
  }
  else if (INFILE(_LT_COMPAQ_1)) {
    INTERESTING(lDebug ? "HP-style(2)" : "HP-style");
  }
  else if (INFILE(_LT_EDS_1)) {
    INTERESTING(lDebug ? "HP-EDS(1#2)" : "HP");
  }
  else if (INFILE(_LT_EDS_2)) {
    INTERESTING(lDebug ? "HP-EDS(2#2)" : "HP");
  }
  cleanLicenceBuffer();
  /*
   * SUN Microsystems
   */
  if (!lmem[_mSUN] && (INFILE(_CR_SUN) || INFILE(_TEXT_MICROSYSTEMS))) {
    if (INFILE(_LT_SUN_PROPRIETARY) || INFILE(_LT_SUN_PROPRIETARY_2) || INFILE(_LT_SUN_PROPRIETARY_3)) {
      INTERESTING(lDebug ? "Sun(Prop)" : "Sun-Proprietary");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_RPC)) {
      INTERESTING("Sun-RPC");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_1)) {
      if (INFILE(_LT_SUN_FREE)) {
        INTERESTING(lDebug ? "Sun(Freeware)" : "Freeware");
      }
      else {
        INTERESTING(lDebug ? "Sun(3)" : "Sun");
      }
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_2)) {
      INTERESTING(lDebug ? "Sun(4)" : "Sun-Proprietary");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_3)) {
      INTERESTING(lDebug ? "Sun(5)" : "Sun");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_4)) {
      INTERESTING(lDebug ? "Sun(6)" : "Sun");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_5)) {
      INTERESTING(lDebug ? "Sun(7)" : "Freeware");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_6)) {
      INTERESTING(lDebug ? "Sun(8)" : "BSD-style");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_NC)) {
      INTERESTING("Sun.Non-commercial");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUNrestrict)) {
      INTERESTING("Sun.RESTRICTED");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_BCLA_1) && INFILE(_TITLE_SUN_BCLA)) {
      INTERESTING(lDebug ? "BCLA(1)" : "Sun-BCLA");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_BCLA_2)) {
      INTERESTING(lDebug ? "BCLA(2)" : "Sun-BCLA");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_BCLAref)) {
      INTERESTING(lDebug ? "BCLA(ref)" : "Sun-BCLA");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_ENTITLE)) {
      INTERESTING(lDebug ? "Sun(entitlement)" : "Sun");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_ANYagreement)) {
      INTERESTING("Sun-EULA");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_JAVA)) {
      INTERESTING("Sun-Java");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_IP)) {
      INTERESTING("Sun-IP");
      lmem[_mSUN] = 1;
      lmem[_fIP] = 1;
    }
    else if (INFILE(_LT_SUN_SCA)) {
      INTERESTING("Sun-SCA");
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_SCSLref)) {
      if (INFILE(_TITLE_SCSL_V23)) {
        INTERESTING("SCSL-2.3");
      }
      else if (INFILE(_TITLE_SCSL_V30)) {
        INTERESTING("SCSL-3.0");
      }
      else {
        INTERESTING("SCSL");
      }
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_TITLE_SUN_SCSL_TSA) &&
        INFILE(_LT_SUN_SCSL_TSA)) {
      if (INFILE(_TITLE_TSA_10)) {
        INTERESTING("SCSL-TSA-1.0");
      }
      else {
        INTERESTING("SCSL-TSA");
      }
      lmem[_mSUN] = 1;
    }
    else if (INFILE(_LT_SUN_SISSLref1)
        || INFILE(_LT_SUN_SISSLref2)) {
      cp = SISSLVERS();
      INTERESTING(lDebug ? "SISSL(ref#1)" : cp);
      lmem[_mSUN] = 1;
    }
  }
  else if (!lmem[_fREAL] && INFILE(_LT_SUN_PLref)) {
    INTERESTING(lDebug ? "Sun-PL(ref)" : "SPL");
    lmem[_mSUN] = 1;
  }
  else if (!lmem[_mSUN] && URL_INFILE(_URL_SUN_BINARY_V150)) {
    INTERESTING("Sun-BCLA-1.5.0");
    lmem[_mSUN] = 1;
  }
  else if (!lmem[_mSUN] && URL_INFILE(_URL_SUN_BINARY)) {
    INTERESTING(lDebug ? "BCLA(url)" : "Sun-BCLA");
    lmem[_mSUN] = 1;
  }
  else if (!lmem[_mSUN] && INFILE(_LT_SUN_GRAPHICS)) {
    INTERESTING(lDebug ? "Sun(8)" : "Sun");
    lmem[_mSUN] = 1;
  }
  else if (!lmem[_mSUN] && INFILE(_LT_SUN_GRAPHICS)) {
    INTERESTING(lDebug ? "Sun(9)" : "Sun");
    lmem[_mSUN] = 1;
  }
  else if ((!lmem[_mSUN] && (INFILE(_LT_SUN_SISSLref1)
          || INFILE(_TITLE_SISSL_V11) || INFILE(_TITLE_SISSL_V12))) ||
      INFILE(_LT_SUN_SISSLref2)) {
    cp = SISSLVERS();
    INTERESTING(lDebug ? "SISSL(ref#2)" : cp);
    lmem[_mSUN] = 1;
  }
  else if (!lmem[_mSUN] && URL_INFILE(_URL_SISSL)) {
    cp = SISSLVERS();
    INTERESTING(lDebug ? "SISSL(url)" : cp);
    lmem[_mSUN] = 1;
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SUN_PRO)) {
    INTERESTING("SunPro");
  }
  cleanLicenceBuffer();
  /*
   * IBM
   */
  if (INFILE(_TEXT_IBM)) {
    if (INFILE(_LT_IBM_RECIP)) {
      INTERESTING("IBM-reciprocal");
    }
    else if (INFILE(_LT_IBM_4)) {
      INTERESTING(lDebug ? "IBM(4)" : "IBM-dhcp");
    }
    else if (INFILE(_LT_IBM_1)) {
      INTERESTING(lDebug ? "IBM(1)" : "MIT-style");
    }
    else if (INFILE(_LT_IBM_3)) {
      INTERESTING(lDebug ? "IBM(3)" : "MIT-style");
    }
    else if (INFILE(_LT_IBM_2)) {
      INTERESTING(lDebug ? "IBM(2)" : "IBM");
    }
    else if (INFILE(_LT_IBM_OWNER)) {
      INTERESTING(lDebug ? "IBM(4)" : "IBM");
    }
    else if (INFILE(_LT_IBM_JIKES)) {
      INTERESTING("IBM-JCL");
    }
    else if (INFILE(_LT_IBM_COURIER)) {
      INTERESTING("IBM-Courier");
    }
    else if (INFILE(_LT_IBM_EULA)) {
      INTERESTING(lDebug ? "IBM-EULA(1)" : "IBM-EULA");
    }
    else if (INFILE(_PHR_IBM_EULA)) {
      INTERESTING(lDebug ? "IBM-EULA(2)" : "IBM-EULA");
    }
    else if (INFILE(_LT_IBM_PIBS)) {
      INTERESTING("IBM-pibs");
    }
    else if (INFILE(_LT_IBM_AS_IS)) {
      INTERESTING("IBM-as-is");
    }
  }
  cleanLicenceBuffer();
  /*
   * Motorola
   */
  if (INFILE(_CR_MOT_1) || INFILE(_CR_MOT_2)) {
    if (INFILE(_LT_MOT_1)) {
      INTERESTING(lDebug ? "Motorola(1)" : "Motorola");
    }
    else if (INFILE(_LT_MOT_2)) {
      INTERESTING(lDebug ? "Motorola(2)" : "Motorola");
    }
  }
  if (HASTEXT(_TITLE_MOTOROLA_MOBILE, 0)) {
    INTERESTING("Motorola-Mobile-SLA");
  }
  cleanLicenceBuffer();
  /*
   * Java
   */
  if (INFILE(_LT_JAVA_WSDL4J)) {
    INTERESTING("Java-WSDL4J");
  }
  else if (INFILE(_LT_JAVA_WSDL_SCHEMA)) {
    INTERESTING("Java-WSDL-Schema");
  }
  else if (INFILE(_LT_JAVA_WSDL_POLICY)) {
    INTERESTING("Java-WSDL-Policy");
  }
  else if (INFILE(_LT_JAVA_WSDL_ENUM)) {
    INTERESTING("Java-WSDL-Spec");
  }
  else if (INFILE(_LT_MULTICORP_1)) {
    INTERESTING(lDebug ? "Java-Multi(1)" : "Java-Multi-Corp");
  }
  else if (INFILE(_LT_MULTICORP_2)) {
    INTERESTING(lDebug ? "Java-Multi(2)" : "Java-Multi-Corp");
  }
  cleanLicenceBuffer();
  /*
   * Mibble
   */
  if (INFILE(_LT_MIBBLE)) {
    if (INFILE(_TITLE_MIBBLE_28)) {
      INTERESTING("Mibble-2.8");
    }
    else {
      INTERESTING("Mibble");
    }
  }
  cleanLicenceBuffer();
  /*
   * Comtrol Corp
   */
  if (INFILE(_CR_COMTROL) && INFILE(_LT_COMTROL)) {
    INTERESTING("Comtrol");
  }
  cleanLicenceBuffer();
  /*
   * TrollTech
   */
  if (INFILE(_LT_TROLLTECH) && INFILE(_CR_TROLLTECH)) {
    INTERESTING("Trolltech");
  }
  else if (INFILE(_LT_QT_COMMref)) {
    INTERESTING("QT.Commercial");
  }
  else if (INFILE(_LT_QT_PROPRIETARY) || INFILE(_TITLE_QT_PROPRIETARY)) {
    INTERESTING("QT.Commercial");
  }
  cleanLicenceBuffer();
  /*
   * SNIA (Storage Network Industry) public license
   */
  if (!lmem[_mMPL] && !lmem[_mSUN] && INFILE(_LT_SNIA_PL)) {
    if (INFILE(_TITLE_SNIA_V11)) {
      INTERESTING("SNIA-1.1");
    }
    else if (INFILE(_TITLE_SNIA_V10)) {
      INTERESTING("SNIA-1.0");
    }
    else {
      INTERESTING("SNIA");
    }
  }
  else if (INFILE(_LT_SNIAref)) {
    if (INFILE(_TITLE_SNIA_V11)) {
      INTERESTING(lDebug ? "SNIA-1.1(ref)" : "SNIA-1.1");
    }
    else if (INFILE(_TITLE_SNIA_V10)) {
      INTERESTING(lDebug ? "SNIA-1.0(ref)" : "SNIA-1.0");
    }
    else {
      INTERESTING(lDebug ? "SNIA(ref)" : "SNIA");
    }
  }
  else if (URL_INFILE(_URL_SNIA_V11)) {
    INTERESTING(lDebug ? "SNIA-1.1(url)" : "SNIA-1.1");
  }
  else if (URL_INFILE(_URL_SNIA)) {
    INTERESTING(lDebug ? "SNIA(url)" : "SNIA");
  }
  cleanLicenceBuffer();
  /*
   * BEA
   */
  if (HASTEXT(_TEXT_BEASYS, 0)) {
    if (INFILE(_LT_BEA_1)) {
      INTERESTING(lDebug ? "BEA(1)" : "BEA");
    }
    else if (INFILE(_LT_BEA_2)) {
      INTERESTING(lDebug ? "BEA(2)" : "BEA");
    }
  }
  cleanLicenceBuffer();
  /*
   * ADOBE/FRAME
   */
  if (HASTEXT(_TEXT_ADOBE_FRAME, REG_EXTENDED)) {
    if (INFILE(_LT_ADOBE_1)) {
      INTERESTING(lDebug ? "Adobe(1)" : "Adobe");
    }
    else if (!lmem[_mMIT] && INFILE(_LT_ADOBE_2)) {
      INTERESTING(lDebug ? "Adobe(2)" : "Adobe");
    }
    else if (INFILE(_LT_ADOBE_3)) {
      INTERESTING(lDebug ? "Adobe(3)" : "Adobe");
    }
    else if (INFILE(_LT_ADOBE_4)) {
      INTERESTING(lDebug ? "Adobe(4)" : "Adobe-EULA");
    }
    else if (INFILE(_LT_ADOBE_5)) {
      INTERESTING(lDebug ? "Adobe(5)" : "Adobe-EULA");
    }
    else if (INFILE(_LT_ADOBE_6)) {
      INTERESTING(lDebug ? "Adobe(6)" : "Adobe-EULA");
    }
    else if (INFILE(_LT_ADOBE_7)) {
      INTERESTING(lDebug ? "Adobe(7)" : "Adobe-EULA");
    }
    else if (INFILE(_LT_FRAME)) {
      INTERESTING(lDebug ? "Adobe(Frame)" : "Adobe");
    }
    else if (INFILE(_LT_ADOBE_SRC) || INFILE(_TITLE_ADOBE_SRC)) {
      INTERESTING(lDebug ? "Adobe(src)" : "Adobe-2006");
    }
    else if (INFILE(_LT_ADOBE_DATA)) {
      INTERESTING(lDebug ? "Adobe(data)" : "Adobe");
    }
    else if (INFILE(_LT_ADOBE_EULA)) {
      INTERESTING("Adobe-EULA");
    }
    else if (INFILE(_LT_ADOBE_AFM)) {
      INTERESTING("APAFML");
    }
    else if (INFILE(_LT_ADOBE_DNG_SPEC) || INFILE(_TITLE_ADOBE_DNG_SPEC)) {
      INTERESTING("Adobe-DNG-Spec");
    }
    else if (HASTEXT(_TITLE_ADOBE_DNG, 0)) {
      INTERESTING("Adobe-DNG");
    }
    else if (INFILE(_LT_ADOBE_AFMPARSE_1) && INFILE(_LT_ADOBE_AFMPARSE_2)) {
      INTERESTING("Afmparse");
    }
    else if (INFILE(_LT_ADOBE_OTHER)) {
      INTERESTING(lDebug ? "Adobe(other)" : "Adobe");
    }
    else if (INFILE(_LT_ADOBE_SUB)) {
      INTERESTING(lDebug ? "Adobe(sub)" : "Adobe");
    }
  }
  cleanLicenceBuffer();
  /*
   * Docbook and Open Source Metadata Framework
   */
  if (INFILE(_LT_DOCBOOK)) {
    if (INFILE(_LT_DOCBOOK_DTD)) {
      INTERESTING("DocBook-DTD");
    }
    else if (INFILE(_LT_DOCBOOK_SCHEMA)) {
      INTERESTING("DocBook-Schema");
    }
    else if (HASTEXT(_TEXT_DOCBOOK, 0)) {
      INTERESTING("Docbook");
    }
    else if (HASTEXT(_TEXT_METADATA, 0)) {
      INTERESTING("OMF");
    }
    else {
      INTERESTING("DOCBOOK-style");
    }
  }
  cleanLicenceBuffer();
  /*
   * MP3 decoder
   */
  if (INFILE(_LT_MPEG3)) {
    INTERESTING("MPEG3-decoder");
  }
  cleanLicenceBuffer();
  /*
   * Gutmann License (ASN.1 Object Dumping Code)
   */
  if (INFILE(_LT_GUTMANN)) {
    INTERESTING("Gutmann");
  }
  cleanLicenceBuffer();
  /*
   * Google
   */
  if (INFILE(_LT_GOOGLE_1)) {
    INTERESTING(lDebug ? "Google(1)" : "Google");
  }
  else if (INFILE(_LT_GOOGLE_2)) {
    INTERESTING(lDebug ? "Google(2)" : "Google");
  }
  cleanLicenceBuffer();
  /*
   * Mandriva
   */
  if (INFILE(_LT_MANDRIVA)) {
    INTERESTING("Mandriva");
  }
  cleanLicenceBuffer();
  /*
   * Irondoc
   */
  if (INFILE(_LT_IRONDOC)) {
    INTERESTING("IronDoc");
  }
  cleanLicenceBuffer();
  /*
   * Quarterdeck Office Systems
   */
  if (INFILE(_LT_QUARTERDECK) && INFILE(_CR_QUARTERDECK)) {
    INTERESTING("QuarterDeck");
  }
  cleanLicenceBuffer();
  /*
   * Electronic Book Technologies
   */
  if (INFILE(_LT_EBT)) {
    if(INFILE(_CR_EBT)) {
      INTERESTING("EBT");
    }    else {
      INTERESTING("EBT-style");
    }
  }
  cleanLicenceBuffer();
  /*
   * SGML
   */
  if (HASTEXT(_TEXT_SGMLUG, 0) && INFILE(_LT_SGML)) {
    INTERESTING("SGML");
  }
  cleanLicenceBuffer();
  /*
   * LaTeX (KOMA-Script)
   */
  if (HASTEXT(_TEXT_LATEX, REG_EXTENDED)) {
    if (INFILE(_LT_LATEXPL_1) || INFILE(_LT_LATEXPL_2) ||
        INFILE(_LT_LATEXPL_3)) {
      cp = LPPLVERS();
      INTERESTING(lDebug ? "LPPL(1)" : cp);
    }
    else if (INFILE(_LT_LATEX)) {
      cp = LPPLVERS();
      INTERESTING(lDebug ? "LPPL(2)" : cp);
    }
    else if (INFILE(_LT_LATEXPLref1) || INFILE(_LT_LATEXPLref2) ||
        INFILE(_LT_LATEXPLref3)) {
      cp = LPPLVERS();
      INTERESTING(lDebug ? "LPPL(3)" : cp);
    }
    else if (INFILE(_LT_LATEXref1)) {
      cp = LPPLVERS();
      INTERESTING(lDebug ? "LPPL(4)" : cp);
    }
    else if (INFILE(_LT_LATEXref2)) {
      cp = LPPLVERS();
      INTERESTING(lDebug ? "LPPL(5)" : cp);
    }
    else if (INFILE(_LT_LATEXref3)) {
      cp = LPPLVERS();
      INTERESTING(lDebug ? "LPPL(6)" : cp);
    }
    else if (INFILE(_LT_LATEXref4)) {
      cp = LPPLVERS();
      INTERESTING(lDebug ? "LPPL(7)" : cp);
    }
    else if (INFILE(_LT_LATEXref5)) {
      cp = LPPLVERS();
      INTERESTING(lDebug ? "LPPL(8)" : cp);
    }
    else if (INFILE(_TITLE_LATEX_PL10) || INFILE(_TITLE_LATEX_PL11) ||
        INFILE(_TITLE_LATEX_PL12) || INFILE(_TITLE_LATEX_PL13)) {
      cp = LPPLVERS();
      INTERESTING(lDebug ? "LPPL(title)" : cp);
    }
    else if (URL_INFILE(_URL_LATEX)) {
      cp = LPPLVERS();
      INTERESTING(lDebug ? "LPPL(url)" : cp);
    }
  }
  cleanLicenceBuffer();
  /*
   * QPL
   */
  if (INFILE(_LT_QPL) || INFILE(_LT_QPLref)) {
    /* 1.0 is the only QPL ever published */
    if (INFILE(_TITLE_QPL10_1) || INFILE(_TITLE_QPL10_2) || INFILE(_TITLE_QPL)) {
      /* The INRIA edition moves the choice of law to France */
      INTERESTING(INFILE(_PHR_QPL_LAWS_OF_FRANCE) ? "QPL-1.0-INRIA-2004" : "QPL-1.0");
      lmem[_mQPL] = 1;
    }
  }
  else if (INFILE(_TITLE_QPL10_1) || INFILE(_TITLE_QPL10_2)) {
    INTERESTING(lDebug ? "QPL(title)" : "QPL-1.0");
    lmem[_mQPL] = 1;
  }
  cleanLicenceBuffer();
  /*
   * FREE Public License (not really open/free) and GHOSTSCRIPT
   */
  if (HASTEXT(_TEXT_GHOSTSCRIPT, 0)) {
    if (INFILE(_LT_GS)) {
      if (INFILE(_TITLE_GS11)) {
        INTERESTING("Ghostscript-GPL-1.1");
      }
      else {
        INTERESTING(lDebug ? "GS-GPL(1)" : "Ghostscript-GPL");
      }
    }
    else if (INFILE(_CR_ALADDIN) || INFILE(_CR_ARTOFCODE)) {
      if (INFILE(_LT_GS_GNU1) || INFILE(_LT_GS_GNU2)) {
        INTERESTING("GNU-Ghostscript");
      }
      else if (INFILE(_LT_GNU_1) && INFILE(_LT_GNU_2)) {
        INTERESTING(lDebug ? "GS-GPL(2)" : "Ghostscript-GPL");
      }
      else if (INFILE(_LT_FREEPL) || INFILE(_LT_FREEPLref)) {
          INTERESTING(lDebug ? "Aladdin(Closed-Source!)" : "Aladdin");
        if (INFILE(_PHR_NOT_OPEN)) {
          INTERESTING(lDebug ? "Aladdin(Closed-Source!)" : "Aladdin");
          lmem[_mALADDIN] = 1;
        }
        else {
          INTERESTING(lDebug ? "Aladdin-Ghostscript" : "Aladdin");
        }
      }
      else if (INFILE(_LT_ALADDIN_RESTRICT)) {
        INTERESTING(lDebug ? "Aladdin(RESTRICTED)": "Aladdin");
      }
    }
    else if (INFILE(_LT_AFPL)) {
      INTERESTING("AFPL-Ghostscript");
    }
  }
  else if (INFILE(_LT_FREEPLref_1) || INFILE(_TITLE_ALADDIN_NAMED)) {
    INTERESTING("Aladdin");
  }
  else if (INFILE(_LT_FREEPL) || INFILE(_LT_FREEPLref)) {
    INTERESTING("Free-PL");
  }
  /*
   * IPTC (International Press Telecommunications Council)
   */
  else if (INFILE(_TITLE_IPTC) || INFILE(_LT_IPTC_2)) {
    INTERESTING("IPTC");
  }
  else if (INFILE(_LT_IPTC_1) && mCR_IPTC()) {
    INTERESTING("IPTC");
  }
  /*
   * Macromedia
   */
  else if (INFILE(_TITLE_MACROMEDIA_EULA)) {
    INTERESTING("MacroMedia-RPSL");
  }
  /*
   * Ontopia
   */
  else if (INFILE(_LT_ONTOPIA) && INFILE(_TITLE_ONTOPIA)) {
    INTERESTING("Ontopia");
  }
  cleanLicenceBuffer();
  /*
   * Ascender
   */
  if (INFILE(_LT_ASCENDER_WEBFONT) || INFILE(_LT_ASCENDER_WEBFONT_2) ||
      INFILE(_TITLE_ASCENDER_WEBFONT)) {
    INTERESTING("Ascender-WebFont-EULA");
  }
  else if (INFILE(_LT_ASCENDER_EULA) && INFILE(_TITLE_ASCENDER_EULA)) {
    INTERESTING("Ascender-EULA");
  }
  cleanLicenceBuffer();
  /*
   * ADAPTEC
   */
  if (INFILE(_LT_ADAPTEC_OBJ)) {
    INTERESTING("Adaptec.RESTRICTED");
  }
  else if (INFILE(_CR_ADAPTEC) && INFILE(_LT_ADAPTEC_GPL)) {
    INTERESTING("Adaptec-GPL");
  }
  cleanLicenceBuffer();
  /*
   * Artistic and Perl
   */
  if (INFILE(_LT_PERL_1)) {
    INTERESTING(lDebug ? "Artistic(Perl#1)" : "Artistic-1.0-Perl");
    if (!lmem[_mGPL]) {
      INTERESTING("Dual-license");
      INTERESTING(lDebug ? "GPL(Perl#1)" : "GPL-1.0-or-later");
    }
  }
  else if (INFILE(_LT_PERL_2)) {
    INTERESTING(lDebug ? "Artistic(Perl#2)" : "Artistic-1.0-Perl");
    if (!lmem[_mGPL]) {
      INTERESTING("Dual-license");
      INTERESTING(lDebug ? "GPL(Perl#2)" : "GPL-1.0-or-later");
    }
  }
  else if (INFILE(_LT_PERL_3)) {
    if (INFILE(_LT_Spencer_86_94_CLAUSE_1) &&
        HASTEXT(_LT_PNG_ZLIB_CLAUSE_1, 0) &&
        HASTEXT(_LT_PNG_ZLIB_CLAUSE_2, REG_EXTENDED)) {
      INTERESTING("Spencer-86");
    }
    else if (!lmem[_fOPENLDAP] && !TRYGROUP(famOPENLDAP)) {
      INTERESTING(lDebug ? "Artistic(Perl#3)" : "Artistic-1.0");
    }
  }
  /*
   * Licensed "same as perl itself" will actually be Artistic AND GPL, per
   * Larry Wall and the documented licensing terms of "perl"
   */
  else if (INFILE(_LT_PERLref1)) {
    INTERESTING(lDebug ? "Artistic(Perl-ref1)" : "Artistic-1.0-Perl");
    if (!lmem[_mGPL]) {
      INTERESTING("Dual-license");
      INTERESTING(lDebug ? "GPL(Perl-ref1)" : "GPL-1.0-or-later");
    }
  }
  else if (PERL_INFILE(_LT_PERLref2)) {
    INTERESTING(lDebug ? "Artistic(Perl-ref2)" : "Artistic-1.0-Perl");
    if (!lmem[_mGPL]) {
      INTERESTING("Dual-license");
      INTERESTING(lDebug ? "GPL(Perl-ref2)" : "GPL-1.0-or-later");
    }
  }
  else if (INFILE(_LT_PERLref3)) {
    INTERESTING(lDebug ? "Artistic(Perl-ref3)" : "Artistic-1.0-Perl");
    if (!lmem[_mGPL]) {
      INTERESTING("Dual-license");
      INTERESTING(lDebug ? "GPL(Perl-ref3)" : "GPL-1.0-or-later");
    }
  }
  else if (INFILE(_LT_PERLref4)) {
    INTERESTING(lDebug ? "Artistic(Perl-ref4)" : "Artistic-1.0-Perl");
    if (!lmem[_mGPL]) {
      INTERESTING("Dual-license");
      INTERESTING(lDebug ? "GPL(Perl-ref4)" : "GPL-1.0-or-later");
    }
  }
  else if (INFILE(_LT_PERLref5)) {
    INTERESTING(lDebug ? "Artistic(Perl-ref5)" : "Artistic-1.0-Perl");
    if (!lmem[_mGPL]) {
      INTERESTING("Dual-license");
      INTERESTING(lDebug ? "GPL(Perl-ref5)" : "GPL-1.0-or-later");
    }
  }
  else if (INFILE(_TITLE_CLARTISTIC)) {
     INTERESTING("ClArtistic");
     lmem[_fCLA] = 1;
  }
  else if (!lmem[_fREAL] && !LVAL(_TEXT_GNU_LIC_INFO) &&
      (INFILE(_LT_ART_1) || INFILE(_LT_ARTref1) ||
          INFILE(_LT_ARTref2) || INFILE(_LT_ARTref3) ||
          INFILE(_LT_ARTref4) || PERL_INFILE(_LT_ARTref5) ||
          PERL_INFILE(_LT_ARTref6) || INFILE(_TITLE_ART10) ||
          INFILE(_TITLE_ART20))) {
    if (INFILE(_TITLE_OGTSL)) {
      INTERESTING("OGTSL");
    }
    else if (!lmem[_mLIBRE] && !lmem[_fOPENLDAP] &&
        !TRYGROUP(famOPENLDAP)) {
      if (INFILE(_LT_ART_V2) || INFILE(_TITLE_ART20)) {
        INTERESTING(lDebug ? "Artistic(v2.0#1)" : "Artistic-2.0");
      }
      else if (INFILE(_PHR_Artistic_20)) {
        INTERESTING("Artistic-2.0");
      }
      else if (INFILE(_TITLE_NBPL_V10)) {
        INTERESTING("NBPL-1.0");
        lmem[_fARTISTIC] = 1;
      }
      else if(HASTEXT(_PHR_ARTISTIC_PERL, 0)) {
        INTERESTING("Artistic-1.0-Perl");
        lmem[_fARTISTIC] = 1;
      }
      else if (HASTEXT(_PHR_ARTISTIC_CLAUSE8, 0) || INFILE(_TITLE_ART10_CL8))
      {
        INTERESTING("Artistic-1.0-cl8");
        lmem[_fARTISTIC] = 1;
      }
      else {
        INTERESTING(lDebug ? "Artistic(v1.0#other)" : "Artistic-1.0");
        lmem[_fARTISTIC] = 1;
      }
    }
  }
  else if (INFILE(_LT_ART_2) && INFILE(_TITLE_ART20)) {
    INTERESTING(lDebug ? "Artistic(v2.0#2)" : "Artistic-2.0");
  }
  else if (INFILE(_FILE_ART1) || INFILE(_FILE_ART2)) {
    INTERESTING(lDebug ? "Artistic(deb)" : "Artistic-1.0");
  }
  else if (URL_INFILE(_URL_ART)) {
    INTERESTING(lDebug ? "Artistic(url)" : "Artistic-1.0");
  }
  cleanLicenceBuffer();
  /*
   * LDP, Manpages, OASIS, GPDL, Linux-HOWTO and Linux-doc
   */
  if (INFILE(_TITLE_LDPL20)) {
    INTERESTING("LDPL-2.0");
  }
  else if (INFILE(_TITLE_LDPL1A)) {
    INTERESTING("LDPL-1A");
  }
  else if (INFILE(_LT_LDPL)) {
    INTERESTING(lDebug ? "LDPL(1)" : "LDPL");
  }
  else if (INFILE(_LT_LDPLref1)) {
    INTERESTING(lDebug ? "LDPL(ref1)" : "LDPL");
  }
  else if (INFILE(_LT_LDPLref2)) {
    INTERESTING(lDebug ? "LDPL(ref2)" : "LDPL");
  }
  else if (INFILE(_LT_LDPLref3)) {
    INTERESTING(lDebug ? "LDPL(ref3)" : "LDPL");
  }
  /*
   * GNU-Manpages, Software in the Public Interest (Debian), aka SPI
   */
  else if (INFILE(_LT_SPI)) {
    /* The LaTeX manual lets the translation be approved by "the Foundation" */
    if (INFILE(_PHR_LATEX2E_TRANSLATED)) {
      INTERESTING("Latex2e-translated-notice");
    }
    else if (INFILE(_LT_MANPAGE)) {
      INTERESTING("GNU-Manpages");
    }
    else  if (!lmem[_fGPL]) {
      if (INFILE(_CR_SPI)) {
        INTERESTING("Debian-SPI");
      }
      else {
        INTERESTING("Debian-SPI-style");
      }
    }
  }
  else if (INFILE(_LT_GPDLref)) {
    INTERESTING(lDebug ? "GPDL(1)" : "GPDL");
  }
  else if (INFILE(_TITLE_GPDL)) {
    INTERESTING(lDebug ? "GPDL(2)" : "GPDL");
  }
  else if (INFILE(_LT_FREEBSD_DOC) && INFILE(_TITLE_FREEBSD_DOC)) {
    INTERESTING("FreeBSD-DOC");
  }
  else if (INFILE(_LT_LINUX_HOWTO)) {
    INTERESTING("Linux-HOWTO");
  }
  else if (INFILE(_LT_LINUXDOC)) {
    INTERESTING("LinuxDoc");
  }
  else if (INFILE(_LT_IEEE_DOC)) {
    INTERESTING("IEEE-Doc");
  }
  cleanLicenceBuffer();
  /*
   * U-Washington
   */
  if (INFILE(_LT_UW1)) {
    if (INFILE(_CR_UWASHINGTON)) {
      INTERESTING("U-Wash.Free-Fork");
    }
    else {
      INTERESTING(lDebug ? "U-Wash-style(1)" : "U-Wash-style");
    }
  }
  else if (INFILE(_LT_UW2)) {
    if (INFILE(_CR_UWASHINGTON)) {
      INTERESTING(lDebug ? "U-Wash(2)" : "U-Washington");
    }
    else {
      INTERESTING(lDebug ? "U-Wash-style(2)" : "U-Wash-style");
    }
  }
  else if (INFILE(_LT_UW3)) {
    if (INFILE(_CR_UWASHINGTON)) {
      INTERESTING(lDebug ? "U-Wash(3)" : "U-Washington");
    }
    else {
      INTERESTING(lDebug ? "U-Wash-style(3)" : "U-Wash-style");
    }
  }
  else if (INFILE(_LT_UW4)) {
    if (INFILE(_CR_UWASHINGTON)) {
      INTERESTING(lDebug ? "U-Wash(4)" : "U-Washington");
    }
    else {
      INTERESTING(lDebug ? "U-Wash-style(4)" : "U-Wash-style");
    }
  }
  cleanLicenceBuffer();
  /*
   * WU-ftpd (not the school north of Oregon!
   */
  if (INFILE(_LT_WU_FTPD)) {
    if (INFILE(_TITLE_WU_FTPD) || INFILE(_CR_WASHU)) {
      INTERESTING(lDebug ? "Wash-U(1)" : "Wash-U-StLouis");
    }
    else {
      INTERESTING("Wash-U-style");
    }
  }
  else if (INFILE(_LT_WU_FTPDref)) {
    INTERESTING(lDebug ? "Wash-U(ref)" : "Wash-U-StLouis");
  }
  /*
   * Delaware
   */
  else if (INFILE(_LT_DELAWARE)) {
    if (INFILE(_CR_DELAWARE)) {
      INTERESTING("U-Del");
    }
    else {
      INTERESTING("U-Del-style");
    }
  }
  /*
   * Princeton
   */
  else if (INFILE(_LT_PRINCETON) && NOT_INFILE(_TITLE_WORDNET)) {
    if (INFILE(_LT_WORDNET_GRANT)) {
      INTERESTING("WordNet");
    }
    else if (INFILE(_CR_PRINCETON)) {
      INTERESTING("Princeton");
    }
    else {
      INTERESTING("Princeton-style");
    }
  }
  /*
   * University of Michigan
   */
  else if (INFILE(_LT_UMICHIGAN_1)) {
    if (INFILE(_CR_MICHIGAN)) {
      INTERESTING(lDebug ? "U-Mich(1)" : "U-Michigan");
    }
    else {
      INTERESTING(lDebug ? "U-Mich-style(1)" : "U-Mich-style");
    }
  }
  else if (INFILE(_LT_UMICHIGAN_2)) {
    if (INFILE(_CR_MICHIGAN)) {
      INTERESTING(lDebug ? "U-Mich(2)" : "U-Michigan");
    }
    else {
      INTERESTING(lDebug ? "U-Mich-style(2)" : "U-Mich-style");
    }
  }
  /*
   * Southern Cal
   */
  else if (INFILE(_LT_USC_NC)) {
    if (INFILE(_CR_USC)) {
      INTERESTING("USC.Non-commercial");
    }
    else {
      INTERESTING(lDebug ? "NonC(5)" : "Non-commercial");
    }
  }
  else if (INFILE(_LT_USC)) {
    if (INFILE(_LT_HPND_EXPORT_US_ACK)) {
      INTERESTING("HPND-export-US-acknowledgement");
    }
    else if (INFILE(_CR_USC)) {
      INTERESTING("USC");
    }
    else {
      INTERESTING("USC-style");
    }
  }
  /*
   * Unversity Corporation for Atmospheric Research (UCAR)
   */
  else if (INFILE(_LT_UCAR_1) && INFILE(_LT_UCAR_2)) {
    INTERESTING("UCAR");
  }
  else if (INFILE(_LT_UCAR_3) && INFILE(_CR_UCAR)) {
    if (INFILE(_CR_UCAR)) {
      INTERESTING("UCAR");
    }
    else {
      INTERESTING("UCAR-style");
    }
  }
  /*
   * Stanford
   */
  else if (INFILE(_LT_STANFORD)) {
    if (INFILE(_CR_STANFORD)) {
      INTERESTING("Stanford");
    }
    else {
      INTERESTING("Stanford-style");
    }
  }
  /*
   * U-Cambridge
   */
  else if (INFILE(_LT_CAMBRIDGE)) {
    if (HASTEXT(_LT_MSNTP, 0)) {
      INTERESTING("MSNTP");
    }
    else if (INFILE(_CR_CAMBRIDGE_1) || INFILE(_CR_CAMBRIDGE_2)) {
      INTERESTING("U-Cambridge");
    }
    else {
      INTERESTING("U-Cambridge-style");
    }
  }
  /*
   * Columbia University
   */
  else if (INFILE(_CR_COLUMBIA) && INFILE(_LT_COLUMBIA)) {
    INTERESTING("U-Columbia");
  }
  /*
   * University of Notre Dame (Different from Boost!)
   */
  if (INFILE(_LT_ND_1)) {
    if (INFILE(_CR_NOTREDAME)) {
      INTERESTING(lDebug ? "ND(1)" : "NotreDame");
    }
    else {
      INTERESTING(lDebug ? "ND-style(1)" : "NotreDame-style");
    }
  }
  else if (INFILE(_LT_ND_2)) {
    if (INFILE(_CR_NOTREDAME)) {
      INTERESTING(lDebug ? "ND(2)" : "NotreDame");
    }
    else {
      INTERESTING(lDebug ? "ND-style(2)" : "NotreDame-style");
    }
  }
  else if (INFILE(_LT_ND_3)) {
    if (INFILE(_CR_NOTREDAME)) {
      INTERESTING(lDebug ? "ND(3)" : "NotreDame");
    }
    else {
      INTERESTING(lDebug ? "ND-style(3)" : "NotreDame-style");
    }
  }
  cleanLicenceBuffer();
  /*
   * Boost references
   */
  if (!lmem[_mMIT] && INFILE(_LT_BOOST_2)) {
    if (INFILE(_CR_BOOST)) {
      INTERESTING(lDebug ? "Boost(2)" : "BSL-1.0");
    }
    else {
      INTERESTING(lDebug ? "Boost-style(2)" : "BSL-style");
    }
  }
  else if (INFILE(_LT_BOOSTref1)) {
    if (INFILE(_TITLE_BOOST10) || INFILE(_PHR_BOOST_V10) ||
        URL_INFILE(_URL_BOOST_10)) {
      INTERESTING(lDebug ? "Boost1.0(ref)" : "BSL-1.0");
    }
    else {
      INTERESTING(lDebug ? "Boost(ref)" : "BSL-1.0");
    }
  }
  else if (INFILE(_LT_BOOST_GRAPH)) {
    INTERESTING(lDebug ? "Boost(graph)" : "BSL-1.0");
  }
  else if (INFILE(_TITLE_BOOST10) || INFILE(_TITLE_BOOST)) {
    INTERESTING(lDebug ? "Boost(title)" : "BSL-1.0");
  }

  /*
   * bzip2, named with its version
   */
  if (INFILE(_TITLE_BZIP2_105) || INFILE(_TITLE_BZIP2_106)) {
    INTERESTING("bzip2-1.0.6");
  }
  else if (INFILE(_LT_BOOST_LAMBDA)) {
    INTERESTING(lDebug ? "Boost(lambda)" : "BSL-1.0");
  }
  else if (URL_INFILE(_URL_BOOST_10)) {
    INTERESTING(lDebug ? "Boost-1.0(ref)" : "BSL-1.0");
  }
  /*
   * Sleepycat NON-Commerical
   */
  else if (INFILE(_LT_SLEEPYCAT_NC)) {
    INTERESTING("Sleepycat.Non-commercial");
  }
  cleanLicenceBuffer();
  /*
   * Vim license
   */
  if ((INFILE(_LT_Vim_1) || INFILE(_LT_Vim_2)) && INFILE(_TITLE_Vim)) {
    INTERESTING("Vim");
  }
  else if (INFILE(_PHR_Vim) || INFILE(_PHR_VIM_SAME) || INFILE(_TITLE_Vim)) {
    INTERESTING("Vim");
  }
  cleanLicenceBuffer();
  /*
   * Vixie license
   */
  if (INFILE(_LT_VIXIE)) {
    INTERESTING("Vixie-license");
  }
  cleanLicenceBuffer();
  /*
   * Yahoo!
   */
  if (INFILE(_LT_YAHOO_1)) {
    if (INFILE(_LT_YAHOO_BINARY)) {
      INTERESTING("Yahoo-EULA");
    }
    else {
      INTERESTING("YPL");
    }
  }
  if(INFILE(_TITLE_YPL_V10)) {
    INTERESTING("YPL-1.0");
  }
  else if(INFILE(_TITLE_YPL_V11)) {
    INTERESTING("YPL-1.1");
  }
  cleanLicenceBuffer();
  /*
   * Public Use
   */
  if (INFILE(_LT_PUBLIC_USE)) {
    if (INFILE(_TITLE_PUBUSE_V10)) {
      INTERESTING("Public-Use-1.0");
    }
    else {
      INTERESTING("Public-Use");
    }
  }
  cleanLicenceBuffer();
  /*
   * Apple
   */
  if (INFILE(_TEXT_APPLE)) {
    if (INFILE(_LT_MIT_12)) {
      INTERESTING(lDebug ? "Apple MIT License" : "AML");
    }
    else if (INFILE(_LT_APPLE_1)) {
      INTERESTING(lDebug ? "Apple(1)" : "Apple");
    }
    else if (INFILE(_LT_APPLE_2)) {
      INTERESTING(lDebug ? "Apple(2)" : "Apple");
    }
    else if (INFILE(_LT_APPLE_3)) { /* squeak license */
      INTERESTING(lDebug ? "Apple(3)" : "Apple");
    }
    else if (INFILE(_LT_APPLE_4)) { /* squeak license */
      INTERESTING(lDebug ? "Apple(4)" : "Apple-EULA");
    }
    else if (INFILE(_LT_APPLE_FONTFORGE)) {
      INTERESTING("Apple.FontForge");
    }
    else if (INFILE(_LT_APPLE_SAMPLE)) {
      INTERESTING("Apple.Sample");
    }
    else if (INFILE(_LT_APSLref1) || INFILE(_LT_APSLref2) ||
        INFILE(_TITLE_APSL)) {
      if (INFILE(_TITLE_APSL20)) {
        INTERESTING("APSL-2.0");
      }
      else if (INFILE(_TITLE_Ferris)) {
        INTERESTING("Ferris-1.2");
      }
      else if (INFILE(_TITLE_APSL_style)) {
        INTERESTING("APSL-style");
      }
      else if (INFILE(_TITLE_APSL12)) {
        INTERESTING("APSL-1.2");
      }
      else if (INFILE(_TITLE_APSL11)) {
        INTERESTING("APSL-1.1");
      }
      else if (INFILE(_TITLE_APSL10)) {
        INTERESTING("APSL-1.0");
      }
      else {
        INTERESTING("APSL");
      }
    }
    else if (INFILE(_LT_ACDL)) {
      INTERESTING("ACDL");
    }
    else if (INFILE(_TITLE_APPLE_SLA)) {
      INTERESTING(lDebug ? "Apple(SLA)" : "Apple-EULA");
    }
    else if (URL_INFILE(_URL_APSL)) {
      INTERESTING(lDebug ? "APSL(url)" : "APSL");
    }
    else if (URL_INFILE(_URL_ACDL)) {
      INTERESTING(lDebug ? "ACDL(url)" : "ACDL");
    }
  }
  cleanLicenceBuffer();
  /*
   * Redland
   */
  if (INFILE(_LT_REDLAND)) {
    INTERESTING("Redland");
  }
  cleanLicenceBuffer();
  /*
   * Red Hat and Fedora
   */
  if (INFILE(_LT_RH_PKGS)) {
    if (INFILE(_LT_RH_NONCOMMERCIAL)) {
      INTERESTING(lDebug ? "RH(NC)" : "RedHat.Non-commercial");
      lmem[_mREDHAT] = 1;
    }
    else if (INFILE(_LT_RH_FEDORA)) {
      INTERESTING(lDebug ? "Fedora(1)" : "Fedora");
      lmem[_mREDHAT] = 1;
    }
  }
  else if (INFILE(_LT_RH_REDHAT)) {
    INTERESTING(lDebug ? "RH(2)" : "RedHat");
    lmem[_mREDHAT] = 1;
  }
  else if (INFILE(_LT_RH_SPECIFIC)) {
    INTERESTING(lDebug ? "RH(4)" : "RedHat-specific");
    lmem[_mREDHAT] = 1;
  }
  else if (INFILE(_LT_FEDORA)) {
    INTERESTING(lDebug ? "Fedora(2)" : "Fedora");
    lmem[_mREDHAT] = 1;
  }
  else if (INFILE(_LT_FEDORA_CLA) || INFILE(_TITLE_FEDORA_CLA)) {
    INTERESTING("FedoraCLA");
    lmem[_mREDHAT] = 1;
  }
  else if (INFILE(_CR_REDHAT)) {
    if (INFILE(_LT_RH_1)) {
      INTERESTING(lDebug ? "RH(1)" : "RedHat");
      lmem[_mREDHAT] = 1;
    }
    else if (INFILE(_LT_RH_EULA)) {
      INTERESTING("RedHat-EULA");
      lmem[_mREDHAT] = 1;
    }
  }
  cleanLicenceBuffer();
  /*
   * SUSE/Novell/UnitedLinux
   */
  if (INFILE(_CR_SUSE) && INFILE(_PHR_YAST_CR)) {
    INTERESTING("YaST.SuSE");
  }
  else if (INFILE(_TITLE_NOVELL_EULA)) {
    INTERESTING("Novell-EULA");
  }
  else if (INFILE(_TITLE_UL_EULA)) {
    INTERESTING("UnitedLinux-EULA");
  }
  else if (INFILE(_LT_NOVELL)) {
    INTERESTING("Novell");
    lmem[_fIP] = 1;
  }
  else if (INFILE(_LT_NOVELL_IP_1)) {
    INTERESTING(lDebug ? "Novell-IP(1)" : "Novell-IP");
    lmem[_fIP] = 1;
  }
  else if (INFILE(_LT_NOVELL_IP_2)) {
    INTERESTING(lDebug ? "Novell-IP(2)" : "Novell-IP");
    lmem[_fIP] = 1;
  }
  cleanLicenceBuffer();
  /*
   * Epson Public license
   */
  if (INFILE(_LT_EPSON_PL) && INFILE(_TITLE_EPSON_PL)) {
    INTERESTING("Epson-PL");
  }
  else if (INFILE(_LT_EPSON_EULA) && INFILE(_TITLE_EPSON_EULA)) {
    INTERESTING("Epson-EULA");
  }
  cleanLicenceBuffer();
  /*
   * Open Publication license
   */
  if (INFILE(_LT_OPENPUBL_1) || INFILE(_LT_OPENPUBL_2)) {
    if (INFILE(_TITLE_OPENPUBL04)) {
      INTERESTING("Open-PL-0.4");
    }
    else if (INFILE(_TITLE_OPENPUBL10) || URL_INFILE(_URL_OPEN_PL_V10)) {
      INTERESTING("Open-PL-1.0");
    }
    else if (INFILE(_TITLE_OPENPUBL)) {
      INTERESTING("Open-PL");
    }
    else {
      INTERESTING("Open-PL-style");
    }
  }
  else if (INFILE(_LT_OPENPUBLref)) {
    if (INFILE(_TITLE_OPENPUBL04)) {
      INTERESTING(lDebug ? "Open-PL(ref)" : "Open-PL-0.4");
    }
    else if (INFILE(_TITLE_OPENPUBL10) || URL_INFILE(_URL_OPEN_PL_V10)) {
      INTERESTING(lDebug ? "Open-PL(ref)" : "Open-PL-1.0");
    }
    else {
      INTERESTING(lDebug ? "Open-PL(ref)" : "Open-PL");
    }
  }
  cleanLicenceBuffer();
  /*
   * Free Art License
   */
  if (INFILE(_LT_FREEART_V10)) {
    INTERESTING("FAL-1.0");
  }
  else if (INFILE(_LT_FREEART_V13)) {
    INTERESTING("FAL-1.3");
  }
  cleanLicenceBuffer();
  /*
   * RSA Security, Inc.
   */
  if (INFILE(_LT_RSA_4)) {
    INTERESTING(lDebug ? "RSA(4)" : "RSA-MD");
  }
  else if (INFILE(_LT_RSA_5)) {
    INTERESTING(lDebug ? "RSA(5)" : "RSA-DNS");
  }
  else if (INFILE (_LT_RSA_CRYPTOKI_1) && INFILE(_LT_RSA_CRYPTOKI_2)){
    INTERESTING("RSA-Cryptoki");
  }
  else if (INFILE(_LT_RSA_3)) {
    INTERESTING(lDebug ? "RSA(3)" : "RSA-Security");
  }
  else if (INFILE(_CR_RSA)) {
    if (INFILE(_LT_RSA_1)) {
      INTERESTING(lDebug ? "RSA(1)" : "RSA-Security");
    }
    else if (INFILE(_LT_RSA_2)) {
      INTERESTING(lDebug ? "RSA(2)" : "RSA-Security");
    }
  }
  else if (INFILE(_TITLE_RSA_MD)) {
    INTERESTING(lDebug ? "RSA(title)" : "RSA-MD");
  }
  cleanLicenceBuffer();
  /* Some licenses only deal with fonts */
  if (HASTEXT(_TEXT_FONT, 0)) {
    /*
     * AGFA Monotype
     */
    if (INFILE(_LT_AGFA)) {
      INTERESTING("AGFA.RESTRICTED");
    }
    else if (INFILE(_LT_AGFA_EULA)) {
      INTERESTING("AGFA-EULA");
    }
    /*
     * Bigelow and Holmes
     */
    if (INFILE(_LT_BH_FONT)) {
      if (INFILE(_CR_BH)) {
        INTERESTING("BH-Font");
      }
      else {
        INTERESTING("BH-Font-style");
      }
    }
    cleanLicenceBuffer();
    /*
     * BIZNET
     */
    if (INFILE(_LT_BIZNET)) {
      if (INFILE(_CR_BIZNET)) {
        INTERESTING("BIZNET");
      }
      else {
        INTERESTING("BIZNET-style");
      }
    }
    cleanLicenceBuffer();
    /*
     * BITSTREAM
     */
    /* "Bitstream" is a different license (the EULA), so don't report it here */
    if (INFILE(_LT_BITSTREAM_1)) {
      INTERESTING(lDebug ? "Bitstream(2)" : (INFILE(_LT_BITSTREAM_VERA) ? "Bitstream-Vera" : "Bitstream-style"));
    }
    else if (INFILE(_LT_BITSTREAM_2)) {
      INTERESTING(lDebug ? "Bitstream(3)" : "Bitstream-Charter");
    }
    cleanLicenceBuffer();
    /*
     * Larabie Fonts
     */
    if (INFILE(_LT_LARABIE_EULA) && INFILE(_TITLE_LARABIE_EULA)) {
      INTERESTING("Larabie-EULA");
    }
    cleanLicenceBuffer();
    /*
     * Arphic Public License
     */
    if (INFILE(_LT_ARPHIC)) {
      if (INFILE(_CR_ARPHIC)) {
        INTERESTING("Arphic-Font-PL");
      }
      else {
        INTERESTING("Arphic-style");
      }
    }
  }
  cleanLicenceBuffer();
  /*
   * Baekmuk Fonts and Hwan Design
   */
  if (INFILE(_LT_BAEKMUK_1)) {
    INTERESTING("Baekmuk-Font");
  }
  else if (INFILE(_LT_BAEKMUK_2)) {
    INTERESTING("Baekmuk.Hwan");
  }
  cleanLicenceBuffer();
  /*
   * Baserow Enterprise Edition License
   */
  if (INFILE(_LT_BASEROW_EE) || INFILE(_LT_BASEROW_EE_2)) {
    INTERESTING("Baserow-EE");
  }
  cleanLicenceBuffer();
  /*
   * Baserow Premium Edition License
   */
  if (INFILE(_LT_BASEROW_PE) || INFILE(_LT_BASEROW_PE_2)) {
    INTERESTING("Baserow-PE");
  }
  cleanLicenceBuffer();
  /*
   * Information-Technology Promotion Agency (IPA)
   */
  if (INFILE(_LT_IPA_EULA)) {
    INTERESTING("IPA-Font-EULA");
  }
  cleanLicenceBuffer();
  /*
   * AT&T
   */
  if (INFILE(_LT_ATT_1)) {
    if (INFILE(_CR_ATT)) {
      INTERESTING(lDebug ? "ATT(1)" : "ATT");
    }
    else {
      INTERESTING(lDebug ? "ATT-style(1)" : "ATT-style");
    }
  }
  else if (INFILE(_LT_ATT_2)) {
    if (!lmem[_fBSD] && INFILE(_CR_BSDCAL)) {
      INTERESTING(lDebug ? "BSD(14)" : "BSD");
      lmem[_fBSD] = 1;
    }
    else if (INFILE(_CR_ATT) || INFILE(_CR_LUCENT)) {
      INTERESTING(lDebug ? "ATT(2)" : "ATT");
    }
    else {
      INTERESTING(lDebug ? "ATT-style(2)" : "ATT-style");
    }
  }
  else if (INFILE(_LT_ATT_SRC_1) || INFILE(_LT_ATT_SRC_2)) {
    if (INFILE(_TITLE_ATT_SRC_12D)) {
      INTERESTING("ATT-Source-1.2d");
    }
    else if (INFILE(_TITLE_ATT_SRC_10)) {
      INTERESTING("ATT-Source-1.0");
    }
    else {
      INTERESTING("ATT-Source");
    }
  }
  else if (INFILE(_LT_ATT_NONCOMMERC1) || INFILE(_LT_ATT_NONCOMMERC2)) {
    INTERESTING("ATT.Non-commercial");
  }
  cleanLicenceBuffer();
  /*
   * Silicon Graphics
   */
  if (INFILE(_TITLE_SGI_V10)) {
    INTERESTING("SGI-B-1.0");
  }
  else if (INFILE(_TITLE_SGI_V11)) {
    INTERESTING("SGI-B-1.1");
  }
  else if (INFILE(_TITLE_SGI_V20)) {
    INTERESTING("SGI-B-2.0");
  }
  else if (INFILE(_LT_SGI_1)) {
    if (HASTEXT(_PHR_SGI_LIBTIFF, REG_EXTENDED)) {
      INTERESTING("libtiff");
    }
    else if (HASTEXT(_PHR_LIBTIFF_STYLE, REG_EXTENDED)) {
      INTERESTING("libtiff-style");
    }
  }
  else if (INFILE(_LT_SGI_2)) {
    if (INFILE(_LT_SGI_V10)) {
      INTERESTING("SGI-B-1.0");
    }
    else if (INFILE(_LT_SGI_V11)) {
      INTERESTING("SGI-B-1.1");
    }
    else if (INFILE(_LT_SGI_V20)) {
      INTERESTING("SGI-B-2.0");
    }
    else if (INFILE(_CR_SGI) || URL_INFILE(_URL_SGI)) {
      INTERESTING("SGI");
    }
  }
  else if (INFILE(_LT_SGI_1)) {
    if (INFILE(_CR_SGI) || URL_INFILE(_URL_SGI)) {
      INTERESTING("SGI-style");
    }
  }
  else if (INFILE(_LT_SGI_FREEW)) {
    INTERESTING("SGI-Freeware");
  }
  else if (INFILE(_LT_SGI_GLX)) {
    if (INFILE(_TITLE_SGI_GLX_V10)) {
      INTERESTING(lDebug ? "SGI_GLX(1.0)" : "SGI-GLX-1.0");
    }
    else {
      INTERESTING("SGI-GLX");
    }
  }
  else if (INFILE(_LT_SGI_GLXref) && INFILE(_CR_SGI)) {
    if (INFILE(_TITLE_SGI_GLX_V10)) {
      INTERESTING(lDebug ? "SGI_GLX(10ref)" : "SGI-GLX-1.0");
    }
    else {
      INTERESTING(lDebug ? "SGI_GLX(ref)" : "SGI-GLX");
    }
  }
  else if (INFILE(_LT_SGI_PROPRIETARY) && INFILE(_CR_SGI)) {
    INTERESTING("SGI-Proprietary");
  }
  cleanLicenceBuffer();
  /*
   * 3DFX (Glide)
   */
  if (INFILE(_CR_3DFX_1) || INFILE(_CR_3DFX_2)) {
    if (INFILE(_LT_GLIDE_3DFX)) {
      INTERESTING("Glide");
    }
    else if (INFILE(_LT_GLIDE_GPL)) {
      INTERESTING("3DFX-PL");
    }
  }
  /*
   * Nvidia Corp
   */
  else if (INFILE(_LT_NVIDIA_EULA_3)) {
    INTERESTING(lDebug ? "Nvidia(1)" : "AML-glslang");
  }
  else if (INFILE(_CR_NVIDIA) && INFILE(_LT_NVIDIA)) {
    INTERESTING(lDebug ? "Nvidia(2)" : "Nvidia");
  }
  else if (INFILE(_LT_NVIDIA_EULA_2)) {
    INTERESTING(lDebug ? "Nvidia(3)" : "Nvidia-EULA-b");
  }
  else if (INFILE(_LT_NVIDIA_EULA_1) || INFILE(_TITLE_NVIDIA)) {
    INTERESTING(lDebug ? "Nvidia(4)" : "Nvidia-EULA-b");
  }
  else if (INFILE(_LT_NVIDIA_1)) {
    INTERESTING(lDebug ? "Nvidia(5)" : "Nvidia");
  }
  /*
   * ATI Corp
   */
  else if (INFILE(_TITLE_ATI_EULA) && INFILE(_LT_ATI_EULA)) {
    INTERESTING("ATI-EULA");
  }
  /*
   * Agere Systems
   */
  else if (INFILE(_TITLE_AGERE_EULA) && INFILE(_LT_AGERE_EULA)) {
    INTERESTING("Agere-EULA");
  }
  cleanLicenceBuffer();
  /*
   * KD Tools, AB
   */
  if (INFILE(_TITLE_KDAB_EULA)) {
    if (INFILE(_LT_KDAB_1)) {
      INTERESTING(lDebug ? "KDAB(1)" : "KD-Tools-EULA");
    }
    if (INFILE(_LT_KDAB_2)) {
      INTERESTING(lDebug ? "KDAB(2)" : "KD-Tools-EULA");
    }
  }
  cleanLicenceBuffer();
  /*
   * KDE
   */
  if (INFILE(_PHR_KDE_FILE) && INFILE(_LT_KDE)) {
    INTERESTING("KDE");
  }
  cleanLicenceBuffer();
  /*
   * Broadcom
   */
  if (INFILE(_LT_BROADCOM_EULA) && INFILE(_CR_BROADCOM)) {
    INTERESTING("Broadcom-EULA");
  }
  cleanLicenceBuffer();
  /*
   * DARPA (Defense Advanved Research Projects Agency)
   */
  if (INFILE(_LT_DARPA_COUGAAR_1)) {
    INTERESTING("DARPA-Cougaar");
  }
  else if (INFILE(_LT_DARPA)) {
    INTERESTING("DARPA");
  }
  cleanLicenceBuffer();
  /*
   * Tektronix
   */
  if (INFILE(_LT_TEKTRONIX)) {
    if (INFILE(_CR_TEKTRONIX)) {
      INTERESTING("Tektronix");
    }
    else {
      INTERESTING("Tektronix-style");
    }
  }
  cleanLicenceBuffer();
  /*
   * Alliance for Open Media Patent License
   */
  if (INFILE(_LT_AOM_Patent)) {
    INTERESTING("AOM-Patent-1.0");
  }
  cleanLicenceBuffer();
  /*
   * Open Market, Inc
   */
  if (INFILE(_LT_CADENCE) && INFILE(_CR_CADENCE)) {
    INTERESTING("Cadence");
  }
  cleanLicenceBuffer();
  /*
   * Open Market, Inc
   */
  if (INFILE(_LT_OPENMKT)) {
    INTERESTING("OpenMarket");
  }
  cleanLicenceBuffer();
  /*
   * Unicode
   */
  if (!lmem[_fUNICODE]) {
    if (INFILE(_TITLE_UNICODE)) {
      cp = UNICODEVERS();
      INTERESTING(lDebug ? "Unicode(4)" : cp);
    }
    else if (INFILE(_LT_UNICODE_1) && INFILE(_CR_UNICODE)) {
      cp = UNICODEVERS();
      INTERESTING(lDebug ? "Unicode(1)" : cp);
    }
    else if (INFILE(_LT_UNICODE_2)) {
      INTERESTING(lDebug ? "Unicode(2)" : "Unicode");
    }
    else if (INFILE(_LT_UNICODE_3)) {
      INTERESTING(lDebug ? "Unicode(3)" : "Unicode");
    }
    else if (INFILE(_LT_UNICODE_4)) {
      INTERESTING(lDebug ? "Unicode(4)" : "Unicode-TOU");
    }
    else if (URL_INFILE(_URL_UNICODE)) {
      INTERESTING(lDebug ? "Unicode(5)" : "Unicode-TOU");
    }
    else if (INFILE(_TITLE_UNICODE_TOU) && INFILE(_LT_UNICODE_TOU)) {
      INTERESTING("Unicode-TOU");
    }
    cleanLicenceBuffer();
  }
  /*
   * Software Research Assoc
   */
  if (INFILE(_LT_SRA) && INFILE(_CR_SRA)) {
    INTERESTING("SW-Research");
  }
  cleanLicenceBuffer();
  /*
   * MITRE Collaborative Virtual Workspace (CVW) License
   */
  if (INFILE(_LT_MITRE_1)) {
    if (INFILE(_CR_MITRE)) {
      INTERESTING(lDebug ? "MitreCVW(1)" : "MitreCVW");
    }
    else if (INFILE(_TITLE_CVW)) {
      INTERESTING(lDebug ? "MitreCVW(2)" : "MitreCVW");
    }
    else {
      INTERESTING("MitreCVW-style");
    }
  }
  else if (INFILE(_LT_MITRE_2)) {
    INTERESTING(lDebug ? "Mitre(2)" : "Mitre");
  }
  cleanLicenceBuffer();
  /*
   * Jabber, Motosoto
   */
  if (INFILE(_LT_JABBER_1)) {
    if (INFILE(_TITLE_MOTOSOTO091)) {
      INTERESTING("Motosoto");
    }
    else if (INFILE(_TITLE_JABBER) && NOT_INFILE(_LT_COGNITIVEWEB_OSL_1_1)) {
      /* CognitiveWeb OSL reuses the Jabber wording */
      INTERESTING("Jabber");
    }
  }
  else if (INFILE(_LT_JABBER_2)) {
    if (INFILE(_TITLE_JABBER_V10)) {
      INTERESTING(lDebug ? "Jabber(1.0)" : "Jabber-1.0");
    }
    else {
      INTERESTING(lDebug ? "Jabber(2)" : "Jabber");
    }
  }
  else if (URL_INFILE(_URL_JABBER)) {
    INTERESTING(lDebug ? "Jabber(url)" : "Jabber");
  }
  cleanLicenceBuffer();
  /*
   * CPL, Lucent Public License, Eclipse PL
   */
  int _epl = 0;
  if (INFILE(_LT_CPL_1) || INFILE(_LT_CPL_2) || INFILE(_TITLE_IBM_PL10)
      || INFILE(_TITLE_IBM_PL20) || INFILE(_TITLE_IBM_PL)) {
    if (INFILE(_TITLE_IBM_PL20)) {
      INTERESTING("IPL-2.0");
    }
    else if (INFILE(_TITLE_IBM_PL10)) {
      INTERESTING("IPL-1.0");
    }
    else if (INFILE(_TITLE_IBM_PL)) {
      INTERESTING("IPL");
    }
    else if (INFILE(_TITLE_OpenGroup)) {
      INTERESTING("OpenGroup");
    }
    else if (INFILE(_TITLE_EPL10)) {
      INTERESTING(lDebug ? "Eclipse(v.0#1)" : "EPL-1.0");
      _epl = 1;
    }
    else if (INFILE(_TITLE_EPL20)) {
      INTERESTING(lDebug ? "Eclipse(v.2#1)" : "EPL-2.0");
      _epl = 1;
    }
    else if (INFILE(_TITLE_EPL) && NOT_INFILE(_TITLE_EPL_IGNORE)) {
      INTERESTING(lDebug ? "Eclipse(#1)" : "EPL");
      _epl = 1;
    }
    else if (INFILE(_TITLE_LUCENT102)) {
      INTERESTING("LPL-1.02");
    }
    else if (INFILE(_TITLE_LUCENT10)) {
      INTERESTING("LPL-1.0");
    }
    else if (NOT_INFILE(_LT_CA)) {
      cp = CPLVERS();
      INTERESTING(lDebug ? "CPL(#1)" : cp);
    }
  }
  else if (INFILE(_LT_LPL_102)) {
    INTERESTING("LPL-1.02");
  }
  else if (!lmem[_fREAL] && INFILE(_LT_CPLref1) && NOT_INFILE(_TITLE_EPL10)) {
    cp = CPLVERS();
    INTERESTING(lDebug ? "CPL(ref)" : cp);
  }
  else if (URL_INFILE(_URL_CPL)) {
    cp = CPLVERS();
    INTERESTING(lDebug ? "CPL(url)" : cp);
  }
  else if (INFILE(_PHR_CPL_05)) {
    INTERESTING(lDebug ? "CPL(0.5)" : "CPL-0.5");
  }
  else if (INFILE(_PHR_CPL_10)) {
    INTERESTING(lDebug ? "CPL(0.5)" : "CPL-1.0");
  }
  else if (INFILE(_LT_IBM_PLref1)) {
    INTERESTING(lDebug ? "IBM-PL(ref)" : "IPL");
  }
  else if (NOT_INFILE(_PHR_EUPL_COMPATIBLE_ONLY)
      && (INFILE(_TITLE_CPL_10)
      /* some EPL headers still link to the cpl-v10 page */
      || (URL_INFILE(_URL_CPL10) && NOT_INFILE(_TITLE_EPL10)
          && NOT_INFILE(_TITLE_EPL20)))) {
    INTERESTING(lDebug ? "CPL(title)" : "CPL-1.0");
  }
  else if (URL_INFILE(_URL_IBM_PL)) {
    INTERESTING(lDebug ? "IBM-PL(url)" : "IPL");
  }
  cleanLicenceBuffer();
  /* More EPL cases */
  if (!_epl) {
	  if (INFILE(_LT_EPL20ref_1)) {
	    INTERESTING(lDebug ? "Eclipse(ref#2)" : "EPL-2.0");
	  }
	  else if (INFILE(_LT_EPL10ref_1) || INFILE(_LT_EPL10ref_2) || HASTEXT(_LT_EPL10ref_3, REG_EXTENDED)) {
	    INTERESTING(lDebug ? "Eclipse(ref#2)" : "EPL-1.0");
	  }
    else if (INFILE(_LT_EPLref)) {
      if (INFILE(_TITLE_EPL10)) {
        INTERESTING(lDebug ? "Eclipse(v.0#2)" : "EPL-1.0");
      }
      else if (INFILE(_TITLE_EPL20)) {
        INTERESTING(lDebug ? "Eclipse(v.2#2)" : "EPL-2.0");
      }
      else {
        INTERESTING(lDebug ? "Eclipse(#2)" : "EPL");
      }
    }
    else if (INFILE(_LT_EPL10ref_1)) {
      INTERESTING(lDebug ? "Eclipse(ref#2)" : "EPL-1.0");
    }
    else if (INFILE(_LT_EPL) && NOT_INFILE(_TITLE_EPL_IGNORE)) {
      if (INFILE(_TITLE_EPL10ref_1)) {
        INTERESTING(lDebug ? "Eclipse(v1.0#2)" : "EPL-1.0");
      }
      if (INFILE(_TITLE_EPL20ref_1)) {
        INTERESTING(lDebug ? "Eclipse(v1.0#2)" : "EPL-2.0");
      }
    }
    /* the EUPL appendix lists EPL as merely compatible */
    else if (NOT_INFILE(_PHR_EUPL_COMPATIBLE_ONLY)) {
      if (INFILE(_TITLE_EPL20) || URL_INFILE(_URL_EPL20)
          || INFILE(_TITLE_EPL20ref_1)) {
        INTERESTING(lDebug ? "Eclipse(title)" : "EPL-2.0");
      }
      else if (INFILE(_TITLE_EPL10) || URL_INFILE(_URL_EPL10)
          || INFILE(_TITLE_EPL10ref_1)) {
        INTERESTING(lDebug ? "Eclipse(title)" : "EPL-1.0");
      }
    }
  }
  cleanLicenceBuffer();
  /*
   * SyBase/Watcom
   */
  if (INFILE(_LT_SYBASE)) {
    if (INFILE(_TITLE_SYBASE10)) {
      INTERESTING("Watcom-1.0");
    }
    else {
      INTERESTING("Watcom");
    }
  }
  cleanLicenceBuffer();
  /*
   * Ricoh
   */
  if (INFILE(_LT_RICOH)) {
    if (INFILE(_TITLE_RICOH10)) {
      INTERESTING("RSCPL");
    }
  }
  cleanLicenceBuffer();
  /*
   * OCLC
   */
  if (INFILE(_LT_OCLC)) {
    if (INFILE(_TITLE_OCLC20)) {
      INTERESTING("OCLC-2.0");
    }
    else if (INFILE(_TITLE_OCLC10)) {
      INTERESTING("OCLC-1.0");
    }
    else {
      INTERESTING("OCLC");
    }
  }
  cleanLicenceBuffer();
  /*
   * Educational Community License
   */
  if (INFILE(_LT_ECL1)) {
    INTERESTING("ECL-1.0");
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_LT_ECL2)) {
    INTERESTING("ECL-2.0");
    lmem[_mMIT] = 1;
  }
  else if (INFILE(_LT_ECL)) {
    INTERESTING(lDebug ? "ECL(1)" : "ECL-1.0");
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  /*
   * EU DataGrid and Condor PL
   */
  if (INFILE(_LT_EU)) {
    if (INFILE(_TITLE_CONDOR_V10)) {
      INTERESTING("Condor-1.0");
    } else if (INFILE(_TITLE_CONDOR_V11)) {
      INTERESTING("Condor-1.1");
    }
    else {
      INTERESTING("EUDatagrid");
    }
  }
  else if (URL_INFILE(_URL_EUDatagrid)) {
    INTERESTING("EUDatagrid");
  }
  cleanLicenceBuffer();
  /*
   * Adaptive Public License
   */
  if (INFILE(_LT_ADAPTIVE)) {
    if (INFILE(_TITLE_ADAPTIVE10)) {
      INTERESTING("APL-1.0");
    }
    else {
      INTERESTING("APL");
    }
    lmem[_fAPL] = 1;
  }
  cleanLicenceBuffer();
  /*
   * gSOAP Public License
   */
  if (!lmem[_mGSOAP] && (INFILE(_LT_GSOAPref13) || INFILE(_TITLE_GSOAP_V13))) {
    INTERESTING("gSOAP-1.3b");
  }
  else if (!lmem[_mGSOAP] && INFILE(_LT_GSOAPref)) {
    INTERESTING("gSOAP");
  }
  cleanLicenceBuffer();
  /*
   * Computer Associates
   */
  if (INFILE(_LT_CA)) {
    if (INFILE(_TITLE_CA11)) {
      INTERESTING("CATOSL-1.1");
    }
    else {
      INTERESTING("CA");
    }
  }
  else if (INFILE(_TITLE_CA)) {
    INTERESTING("CATOSL");
  }
  cleanLicenceBuffer();
  /*
   * Frameworx
   */
  if (INFILE(_LT_FRAMEWORX)) {
    if (INFILE(_TITLE_FRAMEWORX10)) {
      INTERESTING("Frameworx-1.0");
    }
    else {
      INTERESTING("Frameworx");
    }
  }
  cleanLicenceBuffer();
  /*
   * NASA
   */
  if (INFILE(_LT_NASA)) {
    if (INFILE(_TITLE_NASA13)) {
      INTERESTING("NASA-1.3");
    }
    else {
      INTERESTING("NASA");
    }
  }
  cleanLicenceBuffer();
  /*
   * Freetype
   */
  if (INFILE(_LT_FREETYPE)) {
    if (INFILE(_TITLE_CATHARON)) {
      INTERESTING(lDebug ? "Catharon(1)" : "Catharon");
    }
    else if (INFILE(_CR_CATHARON)) {
      INTERESTING(lDebug ? "Catharon(2)" : "Catharon");
    }
    else if (INFILE(_TITLE_FREETYPE)) {
      INTERESTING("FTL");
    }
    else {
      INTERESTING("FTL-style");
    }
  }
  else if (INFILE(_LT_FTL)) {
      INTERESTING("FTL");
  }
  else if (INFILE(_TITLE_FTL)|| INFILE(_SPDX_FTL)) {
    INTERESTING("FTL");
  }
  else if (INFILE(_LT_CATHARON)) {
    INTERESTING(lDebug ? "Catharon(3)" : "Catharon");
  }
  else if (INFILE(_LT_FREETYPEref)) {
    INTERESTING(lDebug ? "FTL(ref)" : "FTL");
  }
  cleanLicenceBuffer();
  cleanLicenceBuffer();
  /*
   * Eiffel Forum License
   */
  if (INFILE(_LT_EIFFEL)) {
    if (INFILE(_TITLE_EIFFEL2)) {
      INTERESTING("EFL-2.0");
    }
    else if (INFILE(_TITLE_EIFFEL1)) {
      INTERESTING("EFL-1.0");
    }
    else {
      INTERESTING("EFL");
    }
  }
  else if (INFILE(_TITLE_EIFFEL2)) {
    INTERESTING(lDebug ? "EFL(title)" : "EFL-2.0");
  }
  else if (INFILE(_LT_EIFFEL_20)) {
    INTERESTING("EFL-2.0");
  }
  else if (INFILE(_LT_EIFFEL_1)) {
    INTERESTING("EFL");
  }
  cleanLicenceBuffer();
  /*
   * BISON, Nethack, etc.
   */
  if (!lmem[_fGPL] && (INFILE(_LT_BISON) || INFILE(_LT_BISONref))) {
    if (INFILE(_TITLE_NETHACK)) {
      INTERESTING("NGPL");
    }
    else {
      INTERESTING("BISON");
    }
  }
  cleanLicenceBuffer();
  /*
   * Open Software License (OSL) and Academic Free License (AFL) are similar
   */
  if (INFILE(_LT_OSL_BAD)) {
    cp = (INFILE(_TITLE_AFL) ?  AFLVERS() : OSLVERS());
    INTERESTING(lDebug? "OSL(bad)" : cp);
  }
  else if (INFILE(_LT_OSLref1)) {
    cp = OSLVERS();
    INTERESTING(lDebug? "OSL(ref1)" : cp);
  }
  else if (INFILE(_LT_OSLref2)) {
    cp = OSLVERS();
    INTERESTING(lDebug? "OSL(ref2)" : cp);
  }
  else if (INFILE(_LT_AFL)) {
    cp = (INFILE(_TITLE_AFL) ?  AFLVERS() : OSLVERS());
    INTERESTING(lDebug? "AFL#1" : cp);
  }
  else if (INFILE(_TITLE_OSL21) && NOT_INFILE(_TITLE_OSL21_EXHIBIT)) {
    cp = OSLVERS();
    INTERESTING(lDebug? "OSL(T2.1)" : cp);
  }
  else if (INFILE(_TITLE_AFL21)) {
    cp = AFLVERS();
    INTERESTING(lDebug? "AFL(T2.1)" : cp);
  }
  else if (INFILE(_TITLE_OSL30) && NOT_INFILE(_TITLE_OSL30_EXHIBIT)) {
    cp = OSLVERS();
    INTERESTING(lDebug? "OSL(T3.0)" : cp);
  }
  else if (INFILE(_TITLE_AFL30)) {
    cp = AFLVERS();
    INTERESTING(lDebug? "AFL(T3.0)" : cp);
  }
  else if (INFILE(_TITLE_OSL_EARLY)) {
    cp = OSLVERS();
    INTERESTING(lDebug? "OSL(Tearly)" : cp);
  }
  else if (URL_INFILE(_URL_OSL11)) {
    INTERESTING(lDebug ? "OSL_v1.1(url)" : "OSL-1.1");
  }
  else if (URL_INFILE(_URL_OSL)) {
    INTERESTING(lDebug ? "OSL(url)" : "OSL");
  }
  else if (URL_INFILE(_URL_AFL)) {
    INTERESTING(lDebug ? "AFL(url)" : "AFL");
  }
  cleanLicenceBuffer();
  /*
   * There are occasions where something is licensed under *either* AFL
   * or OSL, so don't keep AFL-refs in the if-then-else-if chain here.
   */
  /* "NOT licensed under the Academic Free License" is not a grant */
  if (NOT_INFILE(_PHR_NOT_UNDER_AFL)) {
    if (INFILE(_LT_AFLref1)) {
      cp = AFLVERS();
      INTERESTING(lDebug? "AFL(ref1)" : cp);
    }
    else if (INFILE(_LT_AFLref2)) {
      cp = AFLVERS();
      INTERESTING(lDebug? "AFL(ref2)" : cp);
    }
  }
  cleanLicenceBuffer();
  /*
   * Inner Net license
   */
  if (INFILE(_LT_INNERNET)) {
    if (INFILE(_TITLE_INNERNET200)) {
      INTERESTING("Inner-Net-2.0");
    }
    else if (HASTEXT(_TEXT_INNERNET, 0)) {
      INTERESTING("InnerNet");
    }
    else {
      INTERESTING("InnerNet-style");
    }
  }
  else if (INFILE(_LT_INNERNETref_V2)) {
    INTERESTING(lDebug ? "InnetNet(v2ref)" : "Inner-Net-2.0");
  }
  cleanLicenceBuffer();
  /*
   * Open Government Licence
   */
  if (INFILE(_TITLE_OGL_UK)) {
    if (INFILE(_TITLE_OGL_UK_10)) {
      INTERESTING("OGL-UK-1.0");
    }
    else if (INFILE(_TITLE_OGL_UK_20)) {
      INTERESTING("OGL-UK-2.0");
    }
    else if (INFILE(_TITLE_OGL_UK_30)) {
      INTERESTING("OGL-UK-3.0");
    }
    /* Full OGL license texts have reference to Creative Commons */
    if (HASTEXT(_LT_CC_ref, REG_EXTENDED) || INFILE(_TITLE_CC_NAMED)) {
      lmem[_fCCBY] = 1;
    }
  }
  cleanLicenceBuffer();
  /*
   * Creative Commons Public License, Mindterm, and the Reciprocal PL
   */
  if (!lmem[_fCCBY] && (HASTEXT(_LT_CC_ref, REG_EXTENDED)
      /* a bare license name reaches no verb and no URL */
      || ((INFILE(_TITLE_CC_NAMED) || INFILE(_TITLE_CC_PORTED))
          && NOT_INFILE(_PHR_CC_COMPATIBLE_ONLY))
      || INFILE(_TITLE_CC_NATIVE))) {
    cp = CCVERS();
    INTERESTING(lDebug ? "CC(ref)" : cp);
  }
  else if (INFILE(_LT_CCPL)) {
    if (INFILE(_LT_RECIP_1) || INFILE(_LT_RECIP_2)) {
      if (INFILE(_TITLE_RPL15)) {
        INTERESTING(lDebug ? "RPL-1.5#1" : "RPL-1.5");
      }
      else if (INFILE(_TITLE_RPL11)) {
        INTERESTING(lDebug ? "RPL-1.1#1" : "RPL-1.1");
      }
      else if (INFILE(_TITLE_RPL10)) {
        INTERESTING(lDebug ? "RPL-1.0#1" : "RPL-1.0");
      }
      else {
        INTERESTING(lDebug ? "RPL#1" : "RPL");
      }
    }
  }
  else if (INFILE(_LT_RECIP15)) {
    INTERESTING("RPL-1.5");
  }
  else if (INFILE(_TITLE_MINDTERM)) {
    INTERESTING("Mindterm");
  }
  else if (INFILE(_LT_RECIP_1) || INFILE(_LT_RECIP_2)) {
    if (INFILE(_TITLE_RPL15)) {
      INTERESTING(lDebug ? "RPL-1.5#2" : "RPL-1.5");
    }
    else if (INFILE(_TITLE_RPL11)) {
      INTERESTING(lDebug ? "RPL-1.1#2" : "RPL-1.1");
    }
    else if (INFILE(_TITLE_RPL10)) {
      INTERESTING(lDebug ? "RPL-1.0#2" : "RPL-1.0");
    }
    else {
      INTERESTING(lDebug ? "RPL#2" : "RPL");
    }
  }
  /*
   * For some reason license text strings were defined for few
   * Creative Commons licenses.
   */
  else if (INFILE(_LT_CC_BY_SA_30)) {
    INTERESTING("CC-BY-SA-3.0");
  }
  else if (INFILE(_LT_CC_BY_SA_25)) {
    INTERESTING("CC-BY-SA-2.5");
  }
  else if (INFILE(_LT_CC_BY_NC_30)) {
    INTERESTING("CC-BY-NC-3.0");
  }
  else if (INFILE(_LT_CC_BY_ND_30)) {
    INTERESTING("CC-BY-ND-3.0");
  }
  else if (INFILE(_PHR_CC_BY_40)) {
    INTERESTING("CC-BY-4.0");
  }
  cleanLicenceBuffer();
  if (URL_INFILE(_URL_RPL)) {
    INTERESTING(lDebug ? "RPL(url)" : "RPL");
  }
  else if (URL_INFILE(_URL_CCLGPL)) {
    cp = LGPLVERS();
    INTERESTING(lDebug ? "CC-LGPL(url)" : cp);
  }
  else if (URL_INFILE(_URL_CCGPL)) {
    cp = GPLVERS();
    INTERESTING(lDebug ? "CC-GPL(url)" : cp);
  }
  cleanLicenceBuffer();
  /*
   * SpikeSource
   */
  if (INFILE(_CR_SPIKESOURCE) && INFILE(_LT_SPIKESOURCE)) {
    INTERESTING("Spikesource");
  }
  cleanLicenceBuffer();
  /*
   * Legato systems
   */
  if (INFILE(_LT_LEGATO_1) || INFILE(_LT_LEGATO_2)) {
    INTERESTING("Legato");
  }
  cleanLicenceBuffer();
  /*
   * Paradigm associates
   */
  if (INFILE(_LT_PARADIGM) && INFILE(_CR_PARADIGM)) {
    INTERESTING("Paradigm");
  }
  cleanLicenceBuffer();
  /*
   * Wintertree Software
   */
  if (INFILE(_LT_WINTERTREE)) {
    INTERESTING("Wintertree");
  }
  cleanLicenceBuffer();
  /*
   * Genivia
   */
  if (INFILE(_LT_GENIVIAref)) {
    INTERESTING("Genivia.Commercial");
  }
  cleanLicenceBuffer();
  /*
   * Open Directory License
   */
  if (INFILE(_LT_ODL)) {
    INTERESTING("ODL");
  }
  cleanLicenceBuffer();
  /*
   * Open Directory License
   */
  if (INFILE(_LT_OSD)) {
    INTERESTING("OSD");
  }
  cleanLicenceBuffer();
  /*
   * Zveno
   */
  if (INFILE(_LT_ZVENO) && INFILE(_CR_ZVENO)) {
    INTERESTING("Zveno");
  }
  cleanLicenceBuffer();
  /*
   * Brainstorm
   */
  if (INFILE(_LT_BRAINSTORM_EULA) && INFILE(_TITLE_BRAINSTORM_EULA)) {
    INTERESTING("BrainStorm-EULA");
  }
  cleanLicenceBuffer();
  /*
   * AOL
   */
  if (INFILE(_LT_AOL_EULA)) {
    INTERESTING("AOL-EULA");
  }
  cleanLicenceBuffer();
  /*
   * Algorithmics
   */
  if (INFILE(_LT_ALGORITHMICS)) {
    INTERESTING("Algorithmics");
  }
  cleanLicenceBuffer();
  /*
   * Pixware
   */
  if (INFILE(_LT_PIXWARE_EULA)) {
    INTERESTING("Pixware-EULA");
  }
  cleanLicenceBuffer();
  /*
   * Compuserve
   */
  if (HASTEXT(_TEXT_COMPUSERVE, 0) && INFILE(_LT_COMPUSERVE)) {
    INTERESTING("CompuServe");
  }
  cleanLicenceBuffer();
  /*
   * Advanved Micro Devices (AMD)
   */
  if (INFILE(_LT_AMDPLPA) || INFILE(_LT_AMDPLPA_2)) {
    INTERESTING("AMDPLPA");
  }
  else if (INFILE(_LT_RADEON_FIRM) || INFILE(_LT_RADEON_FIRM_2)) {
    INTERESTING("Radeon-rlx");
  }
  else if (INFILE(_LT_AMD_SEV) || INFILE(_LT_AMD_SEV_2) || INFILE(_TITLE_AMD_SEV)) {
    INTERESTING("AMD-SEV");
  }
  else if (INFILE(_LT_AMD)) {
    INTERESTING("AMD");
  }
  else if (INFILE(_LT_AMD_EULA) && INFILE(_TITLE_AMD_EULA)) {
    INTERESTING("AMD-EULA");
  }
  cleanLicenceBuffer();
  /*
   * Acki Nacki Gossip Igniter (ANGI) License
   */
  if (INFILE(_LT_ANGI) || INFILE(_LT_ANGI_2)) {
    INTERESTING("ANGI");
  }
  cleanLicenceBuffer();
  /*
   * OMRON Corp
   */
  if ((INFILE(_CR_OMRON_1) || INFILE(_CR_OMRON_2)) &&
      (INFILE(_LT_OMRON1) || INFILE(_LT_OMRON2))) {
    INTERESTING(lDebug ? "OMRON(2)" : "OMRON");
  }
  cleanLicenceBuffer();
  /*
   * MetroLink
   */
  if (INFILE(_TITLE_METROLINK)) {
    if (INFILE(_LT_METRO)) {
      if (INFILE(_LT_METRO_NONFREE)) {
        INTERESTING("MetroLink-nonfree");
      }
      else {
        INTERESTING("MetroLink");
      }
    }
  }
  else if (INFILE(_LT_METROLINKref)) {
    INTERESTING(lDebug ? "MetroLink(ref)" : "MetroLink");
  }
  cleanLicenceBuffer();
  /*
   * University of Edinburgh (and a CMU derivative)
   */
  if (INFILE(_LT_EDINBURGH_1)) {
    if (mCR_CMU()) {
      INTERESTING(lDebug ? "CMU(3)" : INFILE(_PHR_MIT_FESTIVAL) ? "MIT-Festival" : "CMU-style");
      lmem[_mCMU] = 1;
    }
    else if (mCR_EDIN()) {
      INTERESTING(lDebug ? "U-Edinburgh(1)" : "U-Edinburgh");
    }
    else {
      INTERESTING(lDebug ? "UE-style(1)" : "U-Edinburgh-style");
    }
  }
  else if (INFILE(_LT_EDINBURGH_2)) {
    if (mCR_EDIN()) {
      INTERESTING(lDebug ? "U-Edinburgh(2)" : "U-Edinburgh");
    }
    else {
      INTERESTING(lDebug ? "UE-style(2)" : "U-Edinburgh-style");
    }
  }
  cleanLicenceBuffer();
  /*
   * Older CMU (including the weird "fnord" text) licenses.
   * Note that SPDX listed MIT-CMU license is detected earlier.
   */
  if (!lmem[_mCMU] && INFILE(_LT_CMU_1)) {
    if (!lmem[_mREDHAT] && INFILE(_CR_REDHAT)) {
      INTERESTING(lDebug ? "RH(5)" : "RedHat");
      lmem[_mREDHAT] = 1;
    }
    else if (INFILE(_CR_NRL)) {
      INTERESTING("NRL");
    }
    else if (!lmem[_mCMU] && mCR_CMU()) {
      /* Mach grant without the return clause */
      INTERESTING(lDebug ? "CMU(5)" : "CMU-style");
      lmem[_mCMU] = 1;
    }
    else {
      INTERESTING("CMU-style");
      lmem[_mCMU] = 1;
    }
  }
  else if (INFILE(_LT_CMU_3)) {
    INTERESTING(lDebug ? "CMU(7)" : "CMU-style");
    lmem[_mCMU] = 1;
  }
  else if (INFILE(_LT_CMU_4)) {
    INTERESTING(lDebug ? "CMU(8)" : "CMU-style");
    lmem[_mCMU] = 1;
  }
  else if (INFILE(_LT_CMU_5)) {
    INTERESTING(lDebug ? "CMU(9)" : "CMU-style");
    lmem[_mCMU] = 1;
  }
  else if (INFILE(_LT_CMU_6)) {
    INTERESTING(lDebug ? "CMU(10)" : "CMU-style");
    lmem[_mCMU] = 1;
  }
  cleanLicenceBuffer();
  /*
   * University of Chicago
   */
  if (INFILE(_CR_UCHICAGO) && INFILE(_LT_UCHICAGO)) {
    INTERESTING("U-Chicago");
  }
  cleanLicenceBuffer();
  /*
   * University of Utah
   */
  if (INFILE(_CR_UUTAH) && INFILE(_LT_UUTAH)) {
    INTERESTING("U-Utah");
  }
  cleanLicenceBuffer();
  /*
   * University of British Columbia
   */
  if (INFILE(_CR_UBC) && INFILE(_LT_UBC)) {
    INTERESTING("U-BC");
  }
  cleanLicenceBuffer();
  /*
   * ImageMagick Studios - DON'T RECALL THE TEXT FOR THIS LICENSE!
   */
  if (INFILE(_LT_IMAGEMAGICK)) {
    if (INFILE(_CR_IMAGEMAGICK)) {
      INTERESTING("ImageMagick");
    }
    else {
      INTERESTING("ImageMagick-style");
    }
  }
  else if (URL_INFILE(_URL_IMAGEMAGICK)) {
    INTERESTING(lDebug ? "ImageMagick(url)" : "ImageMagick");
  }
  cleanLicenceBuffer();
  /*
   * Riverbank
   */
  if (INFILE(_LT_RIVERBANK) && INFILE(_TITLE_RIVERBANK_EULA)) {
    INTERESTING("Riverbank-EULA");
  }
  cleanLicenceBuffer();
  /*
   * Polyserve
   */
  if (INFILE(_CR_POLYSERVE) && INFILE(_LT_POLYSERVE)) {
    INTERESTING("Polyserve-CONFIDENTIAL");
  }
  cleanLicenceBuffer();
  /*
   * Fujitsu Limited
   */
  if (INFILE(_CR_FUJITSU) && INFILE(_LT_FUJITSU)) {
    INTERESTING("Fujitsu");
  }
  cleanLicenceBuffer();
  /*
   * Cypress Semiconductor
   */
  if (INFILE(_CR_CYPRESS) && INFILE(_LT_CYPRESS)) {
    INTERESTING("Cypress-FW");
  }
  /*
   * Keyspan
   */
  else if (INFILE(_CR_KEYSPAN) && INFILE(_LT_KEYSPAN)) {
    INTERESTING("Keyspan-FW");
  }
  /*
   * ATMEL
   */
  else if (INFILE(_LT_ATMEL_LINUX_FW) && INFILE(_LT_ATMEL_LINUX_FW_2)) {
    INTERESTING("Atmel-linux-firmware");
  }
  else if (INFILE(_CR_ATMEL) && INFILE(_LT_ATMEL)) {
    INTERESTING("ATMEL-FW");
  }
  cleanLicenceBuffer();
  /*
   * Quest Software
   */
  if (INFILE(_LT_QUEST_EULA) && INFILE(_TITLE_QUEST_EULA)) {
    INTERESTING("Quest-EULA");
  }
  cleanLicenceBuffer();
  /*
   * International Organization for Standarization
   */
  if (INFILE(_LT_IOS) && INFILE(_CR_IOS)) {
    INTERESTING("IOS");
  }
  cleanLicenceBuffer();
  /*
   * Garmin Ltd.
   */
  if (INFILE(_LT_GARMIN_EULA) && INFILE(_TITLE_GARMIN_EULA)) {
    INTERESTING("Garmin-EULA");
  }
  cleanLicenceBuffer();
  /*
   * AVM GmbH
   */
  if (INFILE(_CR_AVM)) {
    if (INFILE(_LT_AVM_1)) {
      INTERESTING(lDebug ? "AVM(1)" : "AVM");
    }
    else if (INFILE(_LT_AVM_2)) {
      INTERESTING(lDebug ? "AVM(2)" : "AVM");
    }
  }
  else if (INFILE(_LT_AVM_3)) {
    INTERESTING(lDebug ? "AVM(3)" : "AVM");
  }
  cleanLicenceBuffer();
  /*
   * Fair license
   */
  if (INFILE(_LT_FAIR)) {
    if (INFILE(_TITLE_FAIR)) {
      INTERESTING("Fair");
    }
    else {
      INTERESTING("Fair-style");
    }
  }
  cleanLicenceBuffer();
  /*
   * GCA (Majordomo)
   */
  if (INFILE(_LT_GCA)) {
    if (INFILE(_TITLE_MAJORDOMO11)) {
      INTERESTING("Majordomo-1.1");
    }
    else {
      INTERESTING("Majordomo");
    }
  }
  cleanLicenceBuffer();
  /*
   * Zeus Technology -- this one is kind of a corner-case since the wording
   * is VERY general.  If there's a Zeus copyright with the license text,
   * spell it out; else, look for the same text in the "generic" section.
   */
  if (INFILE(_CR_ZEUS) && INFILE(_LT_ZEUS)) {
    INTERESTING("Zeus");
  }
  cleanLicenceBuffer();
  /*
   * Information-technology promotion agency
   */
  if (!lmem[_mXOPEN] && INFILE(_LT_XOPEN_1)) {
    if (!lmem[_mOSF] && INFILE(_CR_OSF)) {
      INTERESTING(lDebug ? "OSF(2)" : "OSF");
      lmem[_mOSF] = 1;
    }
    else if (INFILE(_CR_UI)) {
      INTERESTING(lDebug ? "UI(2)" : "Unix-Intl");
    }
    else if (INFILE(_CR_XOPEN)) {
      INTERESTING(lDebug ? "XOpen(2)" : "X-Open");
      lmem[_mXOPEN] = 1;
    }
    else if (INFILE(_CR_IPA)) {
      INTERESTING("IPA");
    }
    else if (!lmem[_mSUN] && INFILE(_CR_SUN)) {
      INTERESTING(lDebug ? "Sun(10)" : "Sun");
      lmem[_mSUN] = 1;
    }
    else {
      INTERESTING("X-Open-style");
    }
  }
  /* This one is funky - it includes part of the copyright */
  else if (!lmem[_mXOPEN] && INFILE(_LT_XOPEN_2)) {
    INTERESTING(lDebug ? "XOpen(3)" : "X-Open");
    lmem[_mXOPEN] = 1;
  }
  cleanLicenceBuffer();
  /*
   * Interlink networks EULA (seen in HP proprietary code)
   */
  if (INFILE(_LT_INTERLINK_EULA) && INFILE(_TITLE_INTERLINK_EULA)) {
    INTERESTING("Interlink-EULA");
  }
  cleanLicenceBuffer();
  /*
   * Mellanox Technologies
   */
  if (INFILE(_LT_MELLANOX) && INFILE(_CR_MELLANOX)) {
    INTERESTING("Mellanox");
  }
  cleanLicenceBuffer();
  /*
   * nCipher Corp
   */
  if (INFILE(_LT_NCIPHER) && INFILE(_CR_NCIPHER)) {
    INTERESTING("nCipher");
  }
  cleanLicenceBuffer();
  /*
   * Distributed Processing Technology Corp
   */
  if (INFILE(_CR_DPTC) && INFILE(_LT_DPTC)) {
    INTERESTING("DPTC");
  }
  /*
   * Distributed Management Task Force
   */
  else if (HASTEXT(_TEXT_REPRODUCED, 0) && INFILE(_CR_DMTF) &&
      INFILE(_LT_DMTF)) {
    INTERESTING("DMTF");
    lmem[_fATTRIB] = 1;
  }
  cleanLicenceBuffer();
  /*
   * DSC Technologies Corp
   */
  if (INFILE(_CR_DSCT) && INFILE(_LT_DSCT)) {
    INTERESTING("DSCT");
  }
  cleanLicenceBuffer();
  /*
   * Epinions, Inc.
   */
  if (INFILE(_CR_EPINIONS) && INFILE(_LT_EPINIONS)) {
    INTERESTING("Epinions");
  }
  cleanLicenceBuffer();
  /*
   * MITEM, Ltd
   */
  if (INFILE(_CR_MITEM) && INFILE(_LT_MITEM)) {
    INTERESTING("MITEM");
  }
  cleanLicenceBuffer();
  /*
   * Cylink corp
   */
  if ((INFILE(_LT_CYLINK_ISC_1) || INFILE(_LT_CYLINK_ISC_2))) {
    INTERESTING("Cylink-ISC");
  }
  cleanLicenceBuffer();
  /*
   * SciTech software
   */
  if (INFILE(_CR_SCITECH) && INFILE(_LT_SCITECH)) {
    INTERESTING("SciTech");
  }
  cleanLicenceBuffer();
  /*
   * OReilly and Associates
   */
  if (INFILE(_LT_OREILLY_1)) {
    if (INFILE(_CR_OREILLY)) {
      INTERESTING("OReilly");
    }
    else {
      INTERESTING("OReilly-style");
    }
  }
  else if (INFILE(_LT_OREILLY_2)) {
    if (INFILE(_CR_OREILLY)) {
      INTERESTING(lDebug ? "OReilly-2" : "OReilly");
    }
    else {
      INTERESTING(lDebug ? "OReilly-st-2" : "OReilly-style");
    }
  }
  cleanLicenceBuffer();
  /*
   * Bit-Torrent
   */
  if (INFILE(_LT_BITTORRENT)) {
    if (INFILE(_TITLE_BITTORRENT11)) {
      INTERESTING("BitTorrent-1.1");
    }
    else if (INFILE(_TITLE_BITTORRENT10)) {
      INTERESTING("BitTorrent-1.0");
    }
    else {
      INTERESTING("BitTorrent");
    }
  }
  else if (INFILE(_LT_BITTORRENT_V11)) {
    INTERESTING("BitTorrent-1.1");
  }
  else if (INFILE(_LT_BITTORRENT_V10)) {
    INTERESTING("BitTorrent-1.0");
  }
  else if (INFILE(_LT_BITTORRENTref)) {
    INTERESTING(lDebug ? "BitTorrent(ref)" : "BitTorrent");
  }
  cleanLicenceBuffer();
  /*
   * Open Software Foundation
   */
  if (INFILE(_LT_OSF_1)) {
    if (INFILE(_CR_OSF)) {
      INTERESTING(lDebug ? "OSF(3)" : "OSF");
      lmem[_mOSF] = 1;
    }
    else {
      INTERESTING(lDebug ? "OSF-style(1)" : "OSF-style");
    }
  }
  else if (INFILE(_LT_OSF_2)) {
    if (INFILE(_CR_OSF)) {
      INTERESTING(lDebug ? "OSF(4)" : "OSF");
      lmem[_mOSF] = 1;
    }
    else if (INFILE(_LT_CMU_8)) {
      INTERESTING(lDebug ? "CMU(11)" : "MIT-CMU-style");
    }
    else {
      INTERESTING(lDebug ? "OSF-style(2)" : VARIANT_OR("OSF-style"));
    }
  }
  cleanLicenceBuffer();
  /*
   * OpenLDAP (if not already determined above -- the OpenLDAP public license
   * borrows text from LOTS of different sources)
   */
  if (!lmem[_fBSD] && lmem[_tOPENLDAP] && !lmem[_fOPENLDAP]) {
    if (INFILE(_LT_OPENLDAP_1)) {
      if (!TRYGROUP(famOPENLDAP)) {
        INTERESTING("OLDAP-style");
      }
    }
    else if (INFILE(_LT_OPENLDAP_2)) {
      INTERESTING("OLDAP");
    }
    else {
      (void) TRYGROUP(famOPENLDAP);
    }
  }
  cleanLicenceBuffer();
  /*
   * The Knuth license is sufficiently bizarre enough it belongs down here,
   * towards the end of the search
   *****
   * Lachman Associates - includes a proprietary-to-the-max paragraph
   * IoSoft Ltd.
   */
  if (INFILE(_CR_KNUTH) && INFILE(_LT_KNUTH_1)) {
    INTERESTING(lDebug ? "Knuth(1)" : "D.E.Knuth");
  }
  else if (INFILE(_LT_KNUTH_2)) {
    INTERESTING(lDebug ? "Knuth(2)" : "D.E.Knuth");
  }
  else if (INFILE(_LT_KNUTH_STYLE)) {
    INTERESTING("Knuth-style");
  }
  else if (INFILE(_LT_LACHMAN_SECRET)) {
    INTERESTING("Lachman-Proprietary");
  }
  else if (INFILE(_LT_IOSOFT_SRCONLY)) {
    INTERESTING("IoSoft.COMMERCIAL");
  }
  cleanLicenceBuffer();
  /*
   * The Free Software License
   */
  if (INFILE(_LT_FREE_SW)) {
    INTERESTING("Free-SW");
  }
  /*
   * NOT free software and explicitly free software
   */
  else if (INFILE(_PHR_NOT_FREE_SW)) {
    if (INFILE(_LT_NOT_FREE) && INFILE(_CR_WTI)) {
      INTERESTING("WTI.Not-free");
    }
    else {
      INTERESTING("Not-Free");
    }
  }
  cleanLicenceBuffer();
  /*
   * Code Project Open License
   */
  if (INFILE(_LT_CPOL)) {
    if (HASTEXT(_LT_CPOL_V102, REG_EXTENDED)) {
      INTERESTING("CPOL-1.02");
    } else {
      INTERESTING("CPOL");
    }
  }
  cleanLicenceBuffer();
  /*
   * Macrovision
   */
  if (INFILE(_LT_MACROV_IA) && INFILE(_PHR_MACROVISION)) {
    if (INFILE(_PHR_EULA)) {
      INTERESTING("Macrovision-EULA");
    }
    else {
      INTERESTING("Macrovision");
    }
  }
  cleanLicenceBuffer();
  /*
   * VMware
   */
  if (INFILE(_LT_VMWARE) && INFILE(_TITLE_VMWARE)) {
    INTERESTING("VMWare-EULA");
  }
  cleanLicenceBuffer();
  /*
   * UCWARE.com
   */
  if (INFILE(_LT_UCWARE_EULA_1) || INFILE(_LT_UCWARE_EULA_2)) {
    INTERESTING("UCWare-EULA");
  }
  cleanLicenceBuffer();
  /*
   * InfoSeek Corp
   */
  if (INFILE(_LT_INFOSEEK) && INFILE(_CR_INFOSEEK)) {
    INTERESTING("InfoSeek");
  }
  cleanLicenceBuffer();
  /*
   * Trident Microsystems
   */
  if (INFILE(_LT_TRIDENT_EULA) && INFILE(_CR_TRIDENT)) {
    INTERESTING("Trident-EULA");
  }
  cleanLicenceBuffer();
  /*
   * ARJ Software Inc
   */
  if (INFILE(_LT_ARJ) && INFILE(_CR_ARJ)) {
    INTERESTING("ARJ");
  }
  cleanLicenceBuffer();
  /*
   * ArgoUML license (UC Regents, research-purposes clause)
   */
  if (INFILE(_LT_ARGOUML) || INFILE(_LT_ARGOUML_2)) {
    INTERESTING("ArgoUML");
  }
  cleanLicenceBuffer();
  /*
   * Piriform Ltd
   */
  if (INFILE(_LT_PIRIFORM) && INFILE(_CR_PIRIFORM)) {
    INTERESTING("Piriform");
  }
  cleanLicenceBuffer();
  /*
   * Design Science License (DSL)
   */
  if (INFILE(_LT_DSL)) {
    INTERESTING("DSL");
  }
  cleanLicenceBuffer();
  /*
   * Skype
   */
  if (INFILE(_TITLE_SKYPE) && INFILE(_LT_SKYPE)) {
    INTERESTING("Skype-EULA");
  }
  cleanLicenceBuffer();
  /*
   * Hauppauge
   */
  if (INFILE(_LT_HAUPPAUGE)) {
    INTERESTING("Hauppauge");
  }
  cleanLicenceBuffer();
  /*
   * Platform Computing Corp (or a generic on-your-intranet-only restriction)
   */
  if (INFILE(_LT_INTRANET_ONLY)) {
    if (INFILE(_CR_PLATFORM_COMP)) {
      INTERESTING(lDebug ? "Platfm(1)" : "Platform-Computing-RESTRICTED");
    } else {
      MEDINTEREST("Intranet-only");
    }
  } else if (INFILE(_LT_NOT_INTERNET)) {
    if (INFILE(_CR_PLATFORM_COMP)) {
      INTERESTING(lDebug ? "Platfm(2)" : "Platform-Computing-RESTRICTED");
    } else {
      MEDINTEREST("Not-Internet");
    }
  }
  cleanLicenceBuffer();
  /*
   * Curl
   */
  if (URL_INFILE(_URL_CURL)) {
    INTERESTING(lDebug ? "Curl(URL)" : "curl");
  }
  cleanLicenceBuffer();
  /*
   * ID Software
   */
  if (INFILE(_LT_ID_EULA)) {
    INTERESTING("ID-EULA");
  }
  cleanLicenceBuffer();
  /*
   * M+ Fonts Project
   */
  if (INFILE(_LT_MPLUS_FREE_FONT) && INFILE(_CR_MPLUS)) {
    INTERESTING("M-Plus");
  }
  cleanLicenceBuffer();
  /*
   * Powder Development
   */
  if (INFILE(_LT_POWDER)) {
    INTERESTING("Powder-Proprietary");
  }
  cleanLicenceBuffer();
  /*
   * Against DRM
   */
  if (INFILE(_LT_AGAINST_DRM)) {
    INTERESTING("Against-DRM");
  }
  cleanLicenceBuffer();
  /*
   * The TeXinfo exception clause
   */
  if (INFILE(_LT_TEX_EXCEPT)) {
    INTERESTING(lDebug ? "TeX-except" : "TeX-exception");
  }
  cleanLicenceBuffer();
  /*
   * The U.S. Gummint
   */
  if (INFILE(_LT_USGOVT_1)) {
    if (INFILE(_CR_URA)) {
      MEDINTEREST("URA.govt");
    }
    else {
      MEDINTEREST(lDebug ? "Govt-Wk(1)" : "Govt-work");
    }
  }
  else if (INFILE(_LT_USGOVT_2)) {
    /*
     * mpich2
     */
    if (INFILE(_LT_MPICH2)) {
       INTERESTING("mpich2");
    }
    else {
      MEDINTEREST(lDebug ? "Govt-Wk(2)" : "Govt-work");
    }
  }
  else if (INFILE(_LT_USGOVT_RIGHTS1) && INFILE(_LT_PUBLIC)) {
    MEDINTEREST(lDebug ? "US-Govt(1)" : "Govt-rights");
  }
  else if (INFILE(_LT_USGOVT_RIGHTS2)) {
    MEDINTEREST(lDebug ? "US-Govt(2)" : "Govt-rights");
  }
  cleanLicenceBuffer();
  /*
   * AACA (Ada Conformity Assessment Authority)
   */
  if (INFILE(_LT_ACAA_RIGHTS) && INFILE(_LT_PUBLIC)) {
    INTERESTING("ACAA");
  }
  cleanLicenceBuffer();
  /*
   * Zend Engine License
   */
  if (INFILE(_LT_ZEND_1) || URL_INFILE(_URL_ZEND)) {
    INTERESTING("Zend-2.0");
  }
  else if (INFILE(_LT_ZEND_2)) {
    INTERESTING("Zend-1.0");
  }
  cleanLicenceBuffer();
  /*
   * WebM
   * Changed to BSD-3-Clause, WebM is not OSI nor SPDX recognized license
   */
  if (URL_INFILE(_URL_WEBM)) {
    INTERESTING(lDebug ? "WebM" : "BSD-3-Clause");
  }
  cleanLicenceBuffer();
  /* Dyade Public License
   * http://old.koalateam.com/jackaroo/DYADE_PUBLIC_LICENSE.TXT
   */
  if (INFILE(_LT_DYADE) && INFILE(_LT_DYADE_2))
  {
    INTERESTING("Dyade");
  }
  /*
   * Zimbra
   */
  if (INFILE(_TITLE_ZIMBRA_14)) {
    INTERESTING("Zimbra-1.4");
  }
  else if (INFILE(_TITLE_ZIMBRA_13)) {
     INTERESTING("Zimbra-1.3");
  }
  else if (INFILE(_TITLE_ZIMBRA_12)) {
    INTERESTING("Zimbra-1.2");
  }
  else if (INFILE(_TITLE_ZIMBRA)) {
     INTERESTING("Zimbra");
  }
  cleanLicenceBuffer();
  /*
   * Open Database
   */
  if (INFILE(_TITLE_ODBL)) {
     INTERESTING("ODbL-1.0");
     lmem[_fODBL] = 1;
  }
  cleanLicenceBuffer();
  /*
   * Multics
   */
  if (INFILE(_LT_MULTICS)) {
     INTERESTING("Multics");
  }
  cleanLicenceBuffer();
  /*
   * H2
   * Note, H2 title is also checked in MPL section
   */
  if (INFILE(_TITLE_H2_V10)) {
    INTERESTING("H2-1.0");
  }
  cleanLicenceBuffer();
  /*
   * CRYPTOGAMS
   */
  if (INFILE(_LT_CRYPTOGAMS)) {
    INTERESTING("Cryptogams");
  }
  cleanLicenceBuffer();
  /*
   * Cygnus-eCos-1.0
   * Note, Cygnus-eCos title is also checked in MPL section
   */
  if (INFILE(_TITLE_CYGNUS_ECOS_V10)) {
    INTERESTING("Cygnus-eCos-1.0");
  }
  cleanLicenceBuffer();
  /*
   * RHeCos-1.1
   * Note, RHeCos-1.1 title is also checked in MPL section
   */
  if (INFILE(_TITLE_RHeCos_V11)) {
    INTERESTING("RHeCos-1.1");
  }
  cleanLicenceBuffer();
  /*
   * TMate
   * Note, TMate is also recognized with BSD-2-Clause detection
   */
  if (INFILE(_TITLE_TMATE)) {
    INTERESTING("TMate");
  }
  cleanLicenceBuffer();
  /*
   * Abstyles
   */
  if (INFILE(_LT_ABSTYLES_1) && INFILE(_LT_ABSTYLES_2)) {
    INTERESTING("Abstyles");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ABRS)) {
    INTERESTING("ABRS");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ANDRE_ADRIAN_DFS) || INFILE(_LT_ANDRE_ADRIAN_DFS_2)) {
    INTERESTING("Andre-Adrian-DFS");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ACTIVESTATE) || INFILE(_TITLE_ACTIVESTATE)) {
    INTERESTING("ActiveState-Community");
  }
  cleanLicenceBuffer();
  /*
   * Amazon Digital Services License
   */
  if (INFILE(_LT_ADSL) && (INFILE(_CR_AMAZON) || HASTEXT(_TEXT_AMAZON_DIG, REG_ICASE))) {
    INTERESTING("ADSL");
  }
  cleanLicenceBuffer();
  /*
   * CrystalStacker License
   */
  if (HASTEXT(_LT_CRYSTALSTACKER, REG_EXTENDED)) {
    INTERESTING("CrystalStacker");
  }
  cleanLicenceBuffer();
  /*
   * 3GPP
   */
  if (INFILE(_LT_3GPP)) {
    INTERESTING("3GPP");
  }
  cleanLicenceBuffer();
  /*
   * ITU-T
   */
  if (INFILE(_LT_ITU_T_1) || INFILE(_LT_ITU_T_2) || HASTEXT(_TITLE_ITU_T, 0)) {
    INTERESTING("ITU-T");
  }
  cleanLicenceBuffer();
  /*
   * Sun Public License
   */
  if (!lmem[_mSUN] && !lmem[_mMPL]) {
    if (INFILE(_TITLE_SUN_PL10)) {
      INTERESTING("SPL-1.0");
    }
    else if (!lmem[_fREAL] && INFILE(_TITLE_SUN_PL)) {
      INTERESTING("SPL");
    }
  }
  cleanLicenceBuffer();
  /*
   * libtiff, note that license text is detected earlier
   */
  if (INFILE(_PHR_LIBTIFF)) {
     INTERESTING("libtiff");
  }
  cleanLicenceBuffer();
  /*
   * Imlib2
   */
  if (INFILE(_PHR_Imlib2)) {
    INTERESTING("Imlib2");
  }
  cleanLicenceBuffer();
  /*
   * Wide Open License (WOL)
   */
  if (INFILE(_TITLE_WOL) || INFILE(_URL_WOL)) {
    INTERESTING("WOL");
  }
  cleanLicenceBuffer();
  /*
   * naist-2003
   */
  if (INFILE(_LT_NAIST_2003) && HASTEXT(_TEXT_NAIST, 0)) {
    INTERESTING("NAIST-2003");
  }
  cleanLicenceBuffer();
  /*
   * EDL-1.0
   */
  if (INFILE(_TITLE_EDL_V10)) {
    INTERESTING("EDL-1.0");
  }
  cleanLicenceBuffer();
  /*
   * HSQLDB
   */
  if (INFILE(_LT_HSQLDB_1) || INFILE(_LT_HSQLDB_2) || INFILE(_LT_HSQLDB_3)) {
    INTERESTING("HSQLDB");
  }
  cleanLicenceBuffer();
  /*
   * Sony Computer Entertainment (SCEA) Shared Source License
  */
  if (INFILE(_TITLE_SCEA)) {
    INTERESTING("SCEA");
  }
  cleanLicenceBuffer();
  /*
   * OpenMap
   */
  if (INFILE(_TITLE_OPENMAP)) {
    INTERESTING("OpenMap");
    lmem[_fPDDL] = 1;
  }
  cleanLicenceBuffer();
  /*
   * ICU 1.8.1
   */
  if (INFILE(_LT_ICU_1) || INFILE(_TITLE_ICU) || INFILE(_SPDX_ICU)
      || INFILE(_TITLE_ICU_NAMED)) {
    INTERESTING("ICU");
  }
  else if (INFILE(_PHR_ICU_1)) {
    INTERESTING("ICU");
  }
  cleanLicenceBuffer();
  /*
   * Ubuntu Font License
   */
  if (INFILE(_TITLE_UBUNTU_FONT)) {
    INTERESTING("Ubuntu-font-1.0");
    lmem[_fPDDL] = 1;
  }
  cleanLicenceBuffer();
  /*
   * ODC Attribution License
   */
  if (INFILE(_LT_ODC)) {
    INTERESTING("ODC-By-1.0");
    pd = 0;
  }
  cleanLicenceBuffer();
  /*
   * Community Data License Agreement
   */
  if (INFILE(_TITLE_CDLA_Permissive_10)) {
    INTERESTING("CDLA-Permissive-1.0");
  }
  else if (INFILE(_TITLE_CDLA_Sharing_10)) {
    INTERESTING("CDLA-Sharing-1.0");
  }
  cleanLicenceBuffer();
  /*
   * Toolbar2000
   */
  if (INFILE(_TITLE_Toolbar2000) || INFILE(_URL_Toolbar2000)) {
    INTERESTING("Toolbar2000");
  }
  cleanLicenceBuffer();
  /*
   * unboundID-ldap-sdk
   */
  if (INFILE(_TITLE_unboundID_ldap_sdk) || INFILE(_LT_unboundID_ldap_sdk)) {
    INTERESTING("unboundID-ldap-sdk");
  }
  cleanLicenceBuffer();
  /*
   * BlueOak-1.0.0
   */
  if (INFILE(_TITLE_BlueOak_100) || URL_INFILE(_URL_BlueOak_100)) {
    INTERESTING("BlueOak-1.0.0");
  }
  else if (INFILE(_LT_BlueOak_100_Purpose) && INFILE(_LT_BlueOak_100_Acceptance)) {
    INTERESTING("BlueOak-1.0.0");
  }
  cleanLicenceBuffer();
  /*
   * CERN-OHL
   */
  if (INFILE(_TITLE_CERN_OHL_11)) {
    INTERESTING("CERN-OHL-1.1");
  }
  else if (INFILE(_TITLE_CERN_OHL_12)) {
    INTERESTING("CERN-OHL-1.2");
  }
  cleanLicenceBuffer();
  /*
   * MulanPSL
   */
  /* _URL_MulanPSL also matches the v2 URL */
  if (INFILE(_TITLE_MULANPSL_20) || URL_INFILE(_URL_MulanPSL_20)) {
    INTERESTING("MulanPSL-2.0");
  }
  else if (INFILE(_TITLE_MulanPSL_10) || URL_INFILE(_URL_MulanPSL) || INFILE(_LT_MulanPSL_10)) {
    INTERESTING("MulanPSL-1.0");
  }
  cleanLicenceBuffer();
  /*
   * SSH
   */
  if (INFILE(_LT_FREE_72) && INFILE(_LT_SSH)) {
    if (INFILE(_LT_SSH_OpenSSH)) {
      INTERESTING("SSH-OpenSSH");
    }
    else {
      INTERESTING("SSH-short");
    }
    lmem[_fSSH] = 1;
  }
  cleanLicenceBuffer();

  SPDXREF();
  cleanLicenceBuffer();
  EXCEPTIONS();
  cleanLicenceBuffer();

  /*
   * The Stallman paper "Why Software Should Be Free" is a red-herring.
   * His 1986 interview in Byte magazine also is, too.
   */
  if ((INFILE(_TITLE_RMS_WSSBF) && INFILE(_PHR_RMS1) &&
      INFILE(_PHR_RMS2)) || INFILE(_TITLE_RMS_BYTE86)) {
    if (lDiags) {
      printf("... RMS propaganda\n");
    }
    lmem[_fDOC] = 1;
  }
  cleanLicenceBuffer();
  /*
   * If there's a no-warranty statement in the file, remember the regex.
   * Ditto for phrase stating restrictions.
   */
  if (maxInterest != IL_HIGH) {
    for (i = 0; i < NNOWARRANTY; i++) {
      if (INFILE((j = _NO_WARRANTY_first+i))) {
        nw = j;
        break;
      }
    }
  }
  addLicence(cur.theMatches,"NoWarranty");

  /*
   * Statements about IP (Intellectual Property) rights
   */
  if (!lmem[_fIP] && INFILE(_LT_GEN_IP_1)) {
    INTERESTING(lDebug ? "IP(1)" : "IP-claim");
  }
  else if (!lmem[_fIP] && INFILE(_LT_GEN_IP_2) && NOT_INFILE(_TITLE_MIROS)) {
    INTERESTING(lDebug ? "IP(2)" : "IP-claim");
  }
  else if (!lmem[_fIP] && INFILE(_LT_GEN_IP_3)) {
    INTERESTING(lDebug ? "IP(3)" : "IP-claim");
  }
  cleanLicenceBuffer();
  /*
   * Dual licenses
   */
  if (INFILE(_LT_DUAL_LICENSE_0) && NOT_INFILE(_TITLE_NOSL)) {
    MEDINTEREST(lDebug ? "Dual-license(0)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_22)) {
    MEDINTEREST(lDebug ? "Dual-license(22)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_1) && NOT_INFILE(_TITLE_NOSL)) {
    MEDINTEREST(lDebug ? "Dual-license(1)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_2)) {
    MEDINTEREST(lDebug ? "Dual-license(2)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_3) && NOT_INFILE(_LT_DUAL_LICENSE_3_EXHIBIT)) {
    MEDINTEREST(lDebug ? "Dual-license(3)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_4)) {
    MEDINTEREST(lDebug ? "Dual-license(4)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_5)) {
    MEDINTEREST(lDebug ? "Dual-license(5)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_6)) {
    MEDINTEREST(lDebug ? "Dual-license(6)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_7)) {
    MEDINTEREST(lDebug ? "Dual-license(7)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_8)) {
    MEDINTEREST(lDebug ? "Dual-license(8)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_9)) {
    MEDINTEREST(lDebug ? "Dual-license(9)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_10)) {
    MEDINTEREST(lDebug ? "Dual-license(10)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_11)) {
    MEDINTEREST(lDebug ? "Dual-license(11)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_12)) {
    MEDINTEREST(lDebug ? "Dual-license(12)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_13)) {
    INTERESTING(lDebug ? "Dual-license(13)" : "Dual-license");
    INTERESTING("BSD");
    INTERESTING("MIT");
    /*
     * A special case for NomosTestfiles/Dual-license/respond.js
     * that has two dual-license statements.
     */
    if (!lmem[_mGPL]) {
      if (INFILE(_LT_DUAL_LICENSE_16)) {
        INTERESTING(lDebug ? "GPLV2(Dual-license(16))" : "GPL-2.0-only");
      }
    }
  }
  else if (INFILE(_LT_DUAL_LICENSE_14)) {
    INTERESTING(lDebug ? "Dual-license(14)" : "Dual-license");
    INTERESTING("BSD");
    if (!lmem[_mGPL]) {
      INTERESTING("GPL");
    }
  }
  else if (INFILE(_LT_DUAL_LICENSE_15)) {
    MEDINTEREST(lDebug ? "Dual-license(15)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_16)) {
    INTERESTING(lDebug ? "Dual-license(16)" : "Dual-license");
    INTERESTING("MIT");
    INTERESTING(lDebug ? "GPLV2(Dual-license(16))" : "GPL-2.0-only");
  }
  else if (INFILE(_LT_DUAL_LICENSE_17)) {
    MEDINTEREST(lDebug ? "Dual-license(17)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_18)) {
    MEDINTEREST(lDebug ? "Dual-license(18)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_19)) {
    MEDINTEREST(lDebug ? "Dual-license(19)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_20)) {
    MEDINTEREST(lDebug ? "Dual-license(20)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_21)) {
    MEDINTEREST(lDebug ? "Dual-license(21)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_23)) {
    MEDINTEREST(lDebug ? "Dual-license(23)" : "Dual-license");
    /* Report the GPL half of an "LGPL or GPL" notice */
    if (INFILE(_PHR_GPL3_ALTERNATIVE_OR_LATER)) {
      INTERESTING("GPL-3.0-or-later");
    }
    if (INFILE(_PHR_GPL2_ALTERNATIVE_OR_LATER)) {
      INTERESTING("GPL-2.0-or-later");
    }
  }
  else if (INFILE(_LT_DUAL_LICENSE_24)) {
    MEDINTEREST(lDebug ? "Dual-license(24)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_25)) {
    MEDINTEREST(lDebug ? "Dual-license(25)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_26)) {
    MEDINTEREST(lDebug ? "Dual-license(26)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_27)) {
    MEDINTEREST(lDebug ? "Dual-license(27)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_28)) {
    MEDINTEREST(lDebug ? "Dual-license(28)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_29) && NOT_INFILE(_LT_MPL_SECONDARY_LICENSE)) {
    MEDINTEREST(lDebug ? "Dual-license(29)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_30)) {
    MEDINTEREST(lDebug ? "Dual-license(30)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_31)) {
    MEDINTEREST(lDebug ? "Dual-license(31)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_32)) {
    MEDINTEREST(lDebug ? "Dual-license(32)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_33)) {
    MEDINTEREST(lDebug ? "Dual-license(33)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_34)) {
    MEDINTEREST(lDebug ? "Dual-license(34)" : "Dual-license");
  }
  else if (HASTEXT(_LT_DUAL_LICENSE_35, 0)) {
    MEDINTEREST(lDebug ? "Dual-license(35)" : "Dual-license");
    /*
     * GPL is not detected correctly in this case, therefore it is set here.
     */
    INTERESTING("GPL");
  }
  else if (INFILE(_LT_DUAL_LICENSE_36)) {
    MEDINTEREST(lDebug ? "Dual-license(36)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_37)) {
    MEDINTEREST(lDebug ? "Dual-license(37)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_38)) {
    MEDINTEREST(lDebug ? "Dual-license(38)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_39)) {
    MEDINTEREST(lDebug ? "Dual-license(39)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_40)) {
    MEDINTEREST(lDebug ? "Dual-license(40)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_41)) {
    MEDINTEREST(lDebug ? "Dual-license(41)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_42)) {
    MEDINTEREST(lDebug ? "Dual-license(42)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_43)) {
    MEDINTEREST(lDebug ? "Dual-license(43)" : "Dual-license");
  }
  else if (HASTEXT(_LT_DUAL_LICENSE_44, 0)) {
    MEDINTEREST(lDebug ? "Dual-license(44)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_45)) {
    MEDINTEREST(lDebug ? "Dual-license(45)" : "Dual-license");
    INTERESTING("MIT");
  }
  else if (HASTEXT(_LT_DUAL_LICENSE_46, REG_EXTENDED)) {
    MEDINTEREST(lDebug ? "Dual-license(46)" : "Dual-license");
  }
  else if (HASTEXT(_LT_DUAL_LICENSE_47, REG_EXTENDED) && NOT_INFILE(_LT_MPL_SECONDARY_LICENSE)) {
    MEDINTEREST(lDebug ? "Dual-license(47)" : "Dual-license");
  }
  else if (INFILE(_LT_DUAL_LICENSE_48)) {
    MEDINTEREST(lDebug ? "Dual-license(48)" : "Dual-license");
  }
  else if (HASTEXT(_LT_DUAL_LICENSE_49, REG_EXTENDED)) {
    MEDINTEREST(lDebug ? "Dual-license(49)" : "Dual-license");
  }
  cleanLicenceBuffer();
  /*
   * The Beer-ware license(!)
   */
  if (INFILE(_LT_BEERWARE) || INFILE(_TITLE_BEERWARE)) {
    INTERESTING("Beerware");
  }
  cleanLicenceBuffer();
  /*
   * CMake license
   */
  if (URL_INFILE(_URL_CMAKE)) {
    INTERESTING("CMake");
  }
  cleanLicenceBuffer();
  /*
   * unRAR restriction
   */
  if (INFILE(_LT_UNRARref1) || INFILE(_LT_UNRARref2)) {
    INTERESTING("unRAR-restriction");
  }
  cleanLicenceBuffer();
  /*
   * ANTLR Software Rights Notice
   */
  if (INFILE(_LT_ANTLR)) {
    INTERESTING(INFILE(_PHR_ANTLR_PD_FALLBACK) ? "ANTLR-PD-fallback" : "ANTLR-PD");
    lmem[_fANTLR] = 1;
  }
  cleanLicenceBuffer();
  /*
   * Creative Commons Zero v1.0 Universal
   */
  if (INFILE(_SPDX_CC0_10)) {
    INTERESTING("CC0-1.0");
  }
  else if (INFILE(_TITLE_CC0_10_1) || INFILE(_PHR_CC0_1) || INFILE(_PHR_CC0_2) || INFILE(_PHR_CC0_NAMED)) {
    INTERESTING("CC0-1.0");
  }
  else if (INFILE(_SPDX_CC0)) {
    INTERESTING("CC0");
  }
  cleanLicenceBuffer();
  /*
   * PA Font License (IPA)
   */
  if (INFILE(_TITLE_IPA)) {
    INTERESTING("IPA");
  }
  cleanLicenceBuffer();
  /*
   * European Union Public Licence
   */
  if (INFILE(_PHR_EUPL_10) || INFILE(_TITLE_EUPL_10)
      || INFILE(_PHR_EUPL_NAMED_10)) {
    INTERESTING("EUPL-1.0");
  }
  else if (INFILE(_PHR_EUPL_11) || INFILE(_TITLE_EUPL_11)
      || INFILE(_PHR_EUPL_NAMED_11)) {
    INTERESTING("EUPL-1.1");
  }
  else if (INFILE(_TITLE_EUPL_12) || INFILE(_PHR_EUPL_NAMED_12)) {
    INTERESTING("EUPL-1.2");
  }
  else if (INFILE(_PHR_EUPL)) {
	INTERESTING("EUPL");
  }
  cleanLicenceBuffer();
  /* University of Illinois/NCSA Open Source License */
  if (!lmem[_fNCSA] && INFILE(_TITLE_NCSA) && NOT_INFILE(_TITLE_NCSA_EXHIBIT)) {
    INTERESTING(lDebug ? "NCSA(2)" : "NCSA");
    /* OZPLB-1.1 refers both to NCSA and OZPLB-1.1 licenses */
    if (INFILE(_TITLE_OZPLB_11)) {
      INTERESTING("OZPLB-1.1");
    }
    lmem[_fBSD] = 1;
    lmem[_mMIT] = 1;
  }
  cleanLicenceBuffer();
  /* ODC Public Domain Dedication & License 1.0 */
  if (INFILE(_TITLE_PDDL)) {
    INTERESTING("PDDL-1.0");
    lmem[_fPDDL] = 1;
  }
  cleanLicenceBuffer();
  /* PostgreSQL License */
  if (INFILE(_TITLE_POSTGRES) || INFILE(_TITLE_POSTGRES_1)
      || INFILE(_TITLE_POSTGRES_2)) {
    INTERESTING("PostgreSQL");
    lmem[_fBSD] = 1;
  }
  cleanLicenceBuffer();
  /* Sax Public Domain Notice */
  if (INFILE(_LT_SAX_PD)) {
    INTERESTING("SAX-PD");
    lmem[_fSAX] = 1;
  }
  cleanLicenceBuffer();
  /*
   * WTF Public "license"
   */
  if (INFILE(_LT_WTFPL)) {
    INTERESTING("WTFPL");
  }
  else if (INFILE(_LT_WTFPLref)) {
    INTERESTING(lDebug ? "WTFPL(ref)" : "WTFPL");
  }
  else if (INFILE(_LT_WTFPLref_1)) {
    INTERESTING(lDebug ? "WTFPL(ref#1)" : "WTFPL");
  }
  else if (INFILE(_PHR_WTFPL)) {
    INTERESTING(lDebug ? "WTFPL(phr)" : "WTFPL");
  }
  else if (INFILE(_TITLE_WTFPL) || URL_INFILE(_URL_WTFPL)) {
    INTERESTING(lDebug ? "WTFPL(title)" : "WTFPL");
  }
  cleanLicenceBuffer();
  /* Independent JPEG Group License */
  if (!lmem[_fIJG]) {
    if (HASTEXT(_PHR_IJG_1, REG_EXTENDED)) {
      INTERESTING("IJG");
    }
    else if (HASTEXT(_PHR_IJG_2, 0)) {
      INTERESTING("IJG");
    }
    else if (HASTEXT(_TITLE_IJG_1, 0) && !HASTEXT(_PHR_IJG_INTERFACE_1, 0) && !HASTEXT(_PHR_IJG_INTERFACE_2, 0)) {
      INTERESTING("IJG");
    }
    /* the license, not the group */
    else if (HASTEXT(_TITLE_IJG_LICENSE, 0) && !HASTEXT(_PHR_IJG_INTERFACE_1, 0) && !HASTEXT(_PHR_IJG_INTERFACE_2, 0)) {
      INTERESTING("IJG");
    }
    /* Independent JPEG Group can be referenced without IJG license*/
    else if (HASTEXT(_TITLE_IJG_2, 0) && !HASTEXT(_PHR_IJG_INTERFACE_1, 0) && !HASTEXT(_PHR_IJG_INTERFACE_2, 0)) {
      INTERESTING("IJG-possibility");
    }
    cleanLicenceBuffer();
  }
  /* Netizen Open Source License  */
  if (!lmem[_mMPL] && INFILE(_TITLE_NOSL)) {
    INTERESTING(lDebug ? "NOSL(#2)" : "NOSL");
  }
  cleanLicenceBuffer();
  /* Net Boolean Public License v1 */
  if (INFILE(_TITLE_NBPL_V10)) {
    INTERESTING("NBPL-1.0");
  }
  cleanLicenceBuffer();
  /* Flora License */
  if (INFILE(_TITLE_Flora_V10)) {
    INTERESTING("Flora-1.0");
  }
  else if (INFILE(_TITLE_Flora_V11)) {
    INTERESTING("Flora-1.1");
  }
  else if (URL_INFILE(_URL_Flora)) {
    INTERESTING("Flora");
  }
  cleanLicenceBuffer();
  /* Standard ML of New Jersey License */
  if (INFILE(_TITLE_SMLNJ)) {
    INTERESTING("SMLNJ");
  }
  cleanLicenceBuffer();
  /* Mozilla Public License possibility */
  if (!lmem[_mMPL]) {
    if (INFILE(_TEXT_MPLV2) && INFILE(_URL_MPL20)) {
      INTERESTING("MPL-2.0");
      lmem[_mMPL] = 1;
    }
    else if (INFILE(_TEXT_MPL20_UNDER)) {
      INTERESTING("MPL-2.0");
      lmem[_mMPL] = 1;
    }
    /* _URL_MPL_LATEST also matches the NPL paths, and lmem[_mMPL] would
       then stop mplNplVersion() resolving them */
    else if (URL_INFILE(_URL_NPL10)) {
      INTERESTING("NPL-1.0");
      lmem[_mMPL] = 1;
    }
    else if (URL_INFILE(_URL_NPL11)) {
      INTERESTING("NPL-1.1");
      lmem[_mMPL] = 1;
    }
    else if (URL_INFILE(_URL_MPL20) || INFILE(_TITLE_MPL20_NAMED)) {
      INTERESTING(lDebug ? "MPL(2.0 named)" : "MPL-2.0");
      lmem[_mMPL] = 1;
    }
    else if (URL_INFILE(_URL_MPL_LATEST)) {
      INTERESTING(lDebug ? "MPL(latest)" : "MPL");
      lmem[_mMPL] = 1;
    }
  }
  cleanLicenceBuffer();
  /* Citrix License */
  if (INFILE(_TITLE_CITRIX)) {
    INTERESTING("Citrix");
    lmem[_fCITRIX] = 1;
  }
  cleanLicenceBuffer();
  /* CUA office public license */
  if (INFILE(_TITLE_CUA10)) {
    INTERESTING("CUA-OPL-1.0");
  }
  cleanLicenceBuffer();
  /*  the Erlang Public License */
  if (INFILE(_TITLE_ERLPL_ref)) {
    INTERESTING("ErlPL-1.1");
  }
  cleanLicenceBuffer();
  /* German Free Software License */
  if (INFILE(_TITLE_D_FSL_10) || INFILE(_TITLE_D_FSL_DE1_10) || INFILE(_TITLE_D_FSL_DE2_10) || INFILE(_TITLE_D_FSL_DE3_10) || INFILE(_TITLE_D_FSL_DE4_10))
  {
    INTERESTING("D-FSL-1.0");
    lmem[_mGPL] = 1;
  }
  cleanLicenceBuffer();
  /*  CCLRC License */
  if (INFILE(_TITLE_CCLRC)) {
    INTERESTING("CCLRC");
  }
  cleanLicenceBuffer();

  /* Some GPL cases are still missing */
  if (!lmem[_mGPL] && (INFILE(_LT_GPL_V2_ref) || INFILE(_LT_GPL_V2_ref1) || INFILE(_LT_GPL_V2_ref2) || INFILE(_LT_GPL_V2_ref3) || INFILE(_LT_GPL_V2_ref4)))
  {
    INTERESTING(lDebug ? "GPL_V2_ref" : "GPL-2.0-only");
    lmem[_mGPL] = 1;
  }
  else if (!lmem[_mGPL] && INFILE(_LT_GPL_V3_ref))
  {
    INTERESTING(lDebug ? "GPL_V3_ref" : "GPL-3.0-only");
    lmem[_mGPL] = 1;
  }
  else if (!lmem[_mGPL] && !cnriGplHistory && INFILE(_LT_GPLref22))
  {
    INTERESTING(lDebug ? "GPLref22" : "GPL");
    lmem[_mGPL] = 1;
  }
  else if (!lmem[_mGPL] && NOT_INFILE(_LT_IGNORE_CLAUSE_2) && INFILE(_LT_GPLref21) && !cnriGplHistory)
  {
    INTERESTING(lDebug ? "GPLref21" : "GPL");
    lmem[_mGPL] = 1;
  }
  /*
   * SPDX-License-Identifier lines may use a tab separator (e.g. ":\tGPL-2.0"),
   * which prevents _LT_GPL_NAMED3 from firing (it requires printable ASCII before
   * \<gpl\>). Check SPDX GPL identifiers directly here so they are not missed.
   */
  if (!lmem[_mGPL] && HASTEXT(_SPDX_GPL_20_or_later, REG_EXTENDED)
      && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED)) {
    INTERESTING(lDebug ? "GPL-2.0-or-later(SPDX-direct)" : "GPL-2.0-or-later");
    lmem[_mGPL] = 1;
  }
  else if (!lmem[_mGPL] && HASTEXT(_SPDX_GPL_20, REG_EXTENDED)) {
    INTERESTING(lDebug ? "GPL-2.0-only(SPDX-direct)" : "GPL-2.0-only");
    lmem[_mGPL] = 1;
  }
  cleanLicenceBuffer();

  /* MX4J License version 1.0 */
  if (INFILE(_LT_MX4J_V10))
  {
    INTERESTING("MX4J-1.0");
  }
  else if (INFILE(_LT_MX4J))
  {
    INTERESTING("MX4J");
  }
  cleanLicenceBuffer();
  /* postfix license */
  if (INFILE(_TITLE_POSTFIX))
  {
    INTERESTING("Postfix");
  }
  cleanLicenceBuffer();
  /* not public domain */
  if (HASTEXT(_LT_PUBDOM_NOTclaim, REG_EXTENDED)) {
    if (INFILE(_LT_PUBDOM_CC)) {
      INTERESTING(lDebug ? "Pubdom(CC)" : "CC-PDDC");
      pd = 1;
    }
    else {
      INTERESTING(LS_NOT_PD);
      pd = 0;
    }
  }
  cleanLicenceBuffer();
  /* LIBGCJ license */
  if (INFILE(_LT_LIBGCJ))
  {
    INTERESTING("LIBGCJ");
  }
  cleanLicenceBuffer();
  /* open cascade technology public license */
  if (INFILE(_TITLE_OPEN_CASCADE))
  {
    INTERESTING("OCCT-PL");
  }
  cleanLicenceBuffer();
  /*  KnowledgeTree Public License */
  if (INFILE(_LT_KnowledgeTree_V11))
  {
    INTERESTING("KnowledgeTree-1.1");
  }
  cleanLicenceBuffer();
  /* Interbase Public License */
  if (INFILE(_LT_Interbase_V10))
  {
    INTERESTING("Interbase-1.0");
  }
  cleanLicenceBuffer();
  /* ClearSilver license */
  if (INFILE(_LT_ClearSilver))
  {
    INTERESTING("ClearSilver");
  }
  cleanLicenceBuffer();
  /* ACE, TAO, CIAO */
  if(INFILE(_LT_ACE)) {
    INTERESTING("ACE");
  }
  else if(INFILE(_LT_FACE)) {
    INTERESTING("FaCE");
  }
  cleanLicenceBuffer();
  /* JISP */
  if(INFILE(_LT_JISP)) {
    INTERESTING("JISP");
  }
  cleanLicenceBuffer();
  /* Qmail */
  if(INFILE(_LT_QMAIL)) {
    INTERESTING("Qmail");
  }
  cleanLicenceBuffer();
  /* Migemo */
  if(INFILE(_LT_MIGEMO)) {
    INTERESTING("Migemo");
  }
  cleanLicenceBuffer();
  /* Sendmail */
  if(INFILE(_LT_Sendmail_title) ) {
     INTERESTING(INFILE(_TITLE_SENDMAIL_OPEN_SOURCE) ? "Sendmail-Open-Source-1.1" : "Sendmail");
  }
  cleanLicenceBuffer();
  /* Giftware */
  if(INFILE(_LT_GIFTWARE)) {
    INTERESTING("Giftware");
  }
  cleanLicenceBuffer();
  /* Logica opensource */
  if(INFILE(_LT_LOGICA)) {
    INTERESTING("Logica-OSL-1.0");
  }
  cleanLicenceBuffer();
  /* Unidex */
  if(INFILE(_LT_UNIDEX)) {
    INTERESTING("Unidex");
  }
  cleanLicenceBuffer();
  /*  TCL License */
  if (!lmem[_fTCL]) {
    if (INFILE(_TITLE_TCL)) {
      INTERESTING("TCL");
    }
    else if (INFILE(_SPDX_TCL)) {
      INTERESTING("TCL");
    }
    else if (INFILE(_LT_TCL)) {
      INTERESTING("TCL");
    }
  }
  cleanLicenceBuffer();
  /* AndroidSDK-Commercial license */
  if (INFILE(_LT_GOOGLE_SDK)) {
    INTERESTING("AndroidSDK.Commercial");
  }
  cleanLicenceBuffer();
  /* Qhull license */
  if (INFILE(_PHR_Qhull)) {
    INTERESTING("Qhull");
  }
  cleanLicenceBuffer();
  /* OZPLB-1.0 license */
  if (INFILE(_PHR_OZPLB_10)) {
    INTERESTING("OZPLB-1.0");
  }
  cleanLicenceBuffer();
  /* Texas Instruments license */
  if (INFILE(_LT_TI_BASE)) {
    if (INFILE(_LT_TI_TSPA)) {
      INTERESTING("TI-TSPA");
    } else if (INFILE(_LT_TI_TFL)) {
      INTERESTING("TI-TFL");
    }
  }
  cleanLicenceBuffer();

  /*
   * Some licenses say "licensed under the same terms as FOO".
   */
  gl.flags |= FL_SAVEBASE; /* save match buffer (if any) */
  if (*licStr == NULL_CHAR) {
    i = 0;
    if (INFILE(_LT_SAME_LICENSE_1)) {
      INTERESTING(lDebug ? "Same-lic-1" : "Same-license-as");
      i = 1;
    } else if (INFILE(_LT_SAME_LICENSE_2)) {
      INTERESTING(lDebug ? "Same-lic-2" : "Same-license-as");
      i = 2;
    }
    if (i) {
      if (cur.licPara == NULL_STR) {
        saveLicenseParagraph(cur.matchBase, isML, isPS, NO,
            cur.regm.rm_so, cur.regm.rm_eo);
      }
    }
  }
  cleanLicenceBuffer();
  gl.flags |= ~FL_SAVEBASE; /* turn off, regardless */
  /*
   * ... and, there are several generic claims that "you are free to use this
   * software".
   * We call these claims "Freeware", because you can use the software free of charge,
   * but some other copyright holder exclusive rights are not granted in some cases.
   */
  /* Specific freeware-like licenses */
    if (INFILE(_LT_SASH)) {
      INTERESTING("Sash-Notice");
    }
    else if (INFILE(_LT_LILO)) {
      INTERESTING("LILO");
    }
    else if (INFILE(_LT_INNO_SETUP)) {
      INTERESTING("InnoSetup");
    }
    else if (INFILE(_LT_APP_S2P)) {
      INTERESTING("App-s2p");
    }
    else if (INFILE(_LT_FONT_ALIAS)) {
      INTERESTING("font-alias");
    }
    else if (INFILE(_LT_HDPARM)) {
      INTERESTING("hdparm");
    }
    else if (INFILE(_LT_HXD)) {
      INTERESTING("HxD");
    }
    else if (INFILE(_LT_JAM)) {
      INTERESTING("Jam");
    }
    else if (INFILE(_LT_JMAGNETIC)) {
      INTERESTING("JMagnetic");
    }
    else if (INFILE(_LT_PYCRYPTO)) {
      INTERESTING("PyCrypto");
    }
    else if (INFILE(_LT_TESTED_SOFTWARE)) {
      INTERESTING("Tested-Software");
    }
    else if (INFILE(_LT_TSO_LICENSE)) {
      INTERESTING("Theodore-Ts-o");
    }
    else if (INFILE(_LT_RUBY_PTY)) {
      INTERESTING("Ruby-pty");
    }
  if (*licStr == NULL_CHAR || pd >= 0) {
    for (i = 0; i < NFREECLAIM; i++) {
      if (CANSKIP(i, _KW_permission, _FREE_first_perm,
          _FREE_last_perm)) {
        i = _FREE_last_perm;
        continue;
      }
      if (CANSKIP(i, _KW_distribut, _FREE_first_dist,
          _FREE_last_dist)) {
        i = _FREE_last_dist;
        continue;
      }
      /* The SSH notice already covers this claim */
      if (lmem[_fSSH] && _FREECLAIM_first + i == _LT_FREE_72) {
        continue;
      }
      if (INFILE(_FREECLAIM_first+i)) {
        (void) strcpy(name, "Freeware");
        if (lDebug) {
          (void) sprintf(name+8, "(%d)", i+1);
        }
        INTERESTING(name);
        break;
      }
    }
  }
  cleanLicenceBuffer();
  /* Specific public-domain-like licenses */
    if (INFILE(_LT_ZHORN_STICKIES)) {
      INTERESTING("Zhorn-Stickies");
      pd = 1;
    }
    else if (INFILE(_LT_LZMA_SDK_LICENSE)) {
      INTERESTING("LZMA-SDK-license");
      pd = 1;
    }
    else if (INFILE(_LT_CRYPTOPP)) {
      INTERESTING("Crypto");
      pd = 1;
    }
    else if (INFILE(_LT_BITZI_PD)) {
      INTERESTING("Bitzi-PD");
      pd = 1;
    }
    else if (INFILE(_LT_AGENTXPP)) {
      INTERESTING("AgentX");
      pd = 1;
    }
    else if (INFILE(_LT_AES_128_3_0)) {
      INTERESTING("AES-128-3.0");
      pd = 1;
    }
    else if (INFILE(_LT_ALASIR)) {
      INTERESTING("Alasir");
      pd = 1;
    }
    else if (INFILE(_LT_ALTOVA_EULA)) {
      INTERESTING("Altova");
      pd = 1;
    }
    else if (INFILE(_LT_AMS_FONTS)) {
      INTERESTING("AMSFonts");
      pd = 1;
    }
    else if (INFILE(_LT_BRENT_CORKUM)) {
      INTERESTING("Brent-Corkum");
      pd = 1;
    }
    else if (INFILE(_LT_BROADCOM_PROPRIETARY)) {
      INTERESTING("Broadcom-Proprietary");
      pd = 1;
    }
    else if (INFILE(_LT_C_UDA_1_0)) {
      INTERESTING("C-UDA-1.0");
      pd = 1;
    }
    else if (INFILE(_LT_CDLA_PERMISSIVE_2_0)) {
      INTERESTING("CDLA-Permissive-2.0");
      pd = 1;
    }
    else if (INFILE(_LT_DOUG_LEA)) {
      INTERESTING("Doug-Lea");
      pd = 1;
    }
    else if (INFILE(_LT_GREGORY_PIETSCH)) {
      INTERESTING("Gregory-Pietsch-Liberal");
      pd = 1;
    }
    else if (INFILE(_LT_GUTENBERG_2020)) {
      INTERESTING("Gutenberg-2020");
      pd = 1;
    }
    else if (INFILE(_LT_JQUERY_PD)) {
      INTERESTING("jQuery-Tools-PD");
      pd = 1;
    }
    else if (INFILE(_LT_MICHAEL_BARR)) {
      INTERESTING("Michael-Barr");
      pd = 1;
    }
    else if (INFILE(_LT_NCBI)) {
      INTERESTING("NCBI-PD");
      pd = 1;
    }
    else if (INFILE(_LT_NETAPP_SDK_AUG2020)) {
      INTERESTING("NetApp-SDK-rev.-Aug2020");
      pd = 1;
    }
    else if (INFILE(_LT_NIST_PD_FALLBACK)) {
      INTERESTING("NIST-PD-fallback");
      pd = 1;
    }
    else if (INFILE(_LT_NIST_PD)) {
      INTERESTING("NIST-PD");
      pd = 1;
    }
    else if (INFILE(_LT_NUMERICAL_RECIPES_NOTICE)) {
      INTERESTING("Numerical-Recipes-Notice");
      pd = 1;
    }
    else if (INFILE(_LT_O_UDA_1_0)) {
      INTERESTING("O-UDA-1.0");
      pd = 1;
    }
    else if (INFILE(_LT_OCULUS_SDK_3_5)) {
      INTERESTING("Oculus-SDK-v3.5");
      pd = 1;
    }
    else if (INFILE(_LT_OSWEGO_CONCURRENT)) {
      INTERESTING("Oswego-Concurrent");
      pd = 1;
    }
    else if (INFILE(_LT_PHIL_BUNCE)) {
      INTERESTING("Phil-Bunce");
      pd = 1;
    }
    else if (INFILE(_LT_LIBSELINUX_1_0)) {
      INTERESTING("libselinux-1.0");
      pd = 1;
    }
    else if (INFILE(_LT_SNMP4J_SMI)) {
      INTERESTING("SNMP4J-SMI");
      pd = 1;
    }
    else if (INFILE(_LT_SPLUNK_MINT_TOS_2018)) {
      INTERESTING("Splunk-MINT-TOS-2018");
      pd = 1;
    }
    else if (INFILE(_LT_STANFORD_PVRG)) {
      INTERESTING("Stanford-PVRG");
      pd = 1;
    }
    else if (INFILE(_LT_TFL)) {
      INTERESTING("TFL");
      pd = 1;
    }
    else if (INFILE(_LT_TIZEN_SDK)) {
      INTERESTING("Tizen-SDK");
      pd = 1;
    }
    else if (INFILE(_LT_US_GOVT_PUBLIC_DOMAIN)) {
      INTERESTING("US-Government-Public-Domain");
      pd = 1;
    }
    else if (INFILE(_LT_VIC_METCALFE_PD)) {
      INTERESTING("Vic-Metcalfe-Public-Domain");
      pd = 1;
    }
    else if (INFILE(_LT_YOLO_2_0)) {
      INTERESTING("YOLO-v2");
      pd = 1;
    }
  /* Check for Public Domain */
  if (!lmem[_fANTLR] && !lmem[_fCLA] && !lmem[_mPYTHON] && !lmem[_mGFDL] &&
      !lmem[_fODBL] && !lmem[_fPDDL] && !lmem[_fRUBY] && !lmem[_fSAX] && !lmem[_fAPL] && !lmem[_mAPACHE] && !lmem[_mAPACHE10] && !lmem[_mAPACHE11] &&
      !lmem[_fARTISTIC] && !lmem[_fCITRIX] && !lmem[_mLGPL] && !lmem[_fBSD]&& NOT_INFILE(_TITLE_D_FSL_10)
      && !INFILE(_LT_CPOL)) {
    pd = checkPublicDomain(filetext, size, score, kwbm, isML, isPS);
  }
  cleanLicenceBuffer();
  /*
   * Some licenses point you to files/URLs...
   */
  /* Specific licenses that would otherwise be caught by See-URL */
    if (INFILE(_LT_PIXABAY_CONTENT)) {
      INTERESTING("Pixabay-Content");
    }
    else if (INFILE(_LT_MCRAE_PL_4_R53)) {
      INTERESTING("McRae-PL-v4.r53");
    }
    else if (INFILE(_LT_DAY_SPEC)) {
      INTERESTING("Day-Specification");
    }
    else if (INFILE(_LT_996_ICU_1_0)) {
      INTERESTING("Anti-996-1.0");
    }
    else if (INFILE(_LT_ANEPOKIS_1_0)) {
      INTERESTING("Anepokis-1.0");
    }
    else if (INFILE(_LT_ARACHNI_PSL_1_0)) {
      INTERESTING("Arachni-PSL-v1.0");
    }
    else if (INFILE(_LT_ARRAY_INPUT_METHOD_PL)) {
      INTERESTING("Array-Input-Method-Public");
    }
    else if (INFILE(_LT_ATMEL_FIRMWARE)) {
      INTERESTING("Atmel-Firmware");
    }
    else if (INFILE(_LT_BAKOMA_FONTS_1995)) {
      INTERESTING("BaKoMa-Fonts-1995");
    }
    else if (INFILE(_LT_BROADLEAF_FAIR_USE)) {
      INTERESTING("Broadleaf-Fair-Use-v1.0");
    }
    else if (INFILE(_LT_BSD_ARTWORK)) {
      INTERESTING("BSD-Artwork");
    }
    else if (INFILE(_LT_C_FSL_1_1)) {
      INTERESTING("C-FSL-1.1");
    }
    else if (INFILE(_LT_CLASSIC_VB)) {
      INTERESTING("Classic-VB");
    }
    else if (INFILE(_LT_CPM_2022)) {
      INTERESTING("CP-M-2022");
    }
    else if (INFILE(_LT_DUENDE_SLA_2022)) {
      INTERESTING("Duende-2022");
    }
    else if (INFILE(_LT_EGRAPPLER)) {
      INTERESTING("eGrappler");
    }
    else if (INFILE(_LT_FAIR_SOURCE_0_9)) {
      INTERESTING("Fair-Source-v0.9");
    }
    else if (INFILE(_LT_FATFS)) {
      INTERESTING("FatFs");
    }
    else if (INFILE(_LT_FOOBAR2000)) {
      INTERESTING("foobar2000");
    }
    else if (INFILE(_LT_INFONODE_1_1)) {
      INTERESTING("InfoNode-Software-1.1");
    }
    else if (INFILE(_LT_JETTY_CCLA_1_1)) {
      INTERESTING("Jetty-CCLA-1.1");
    }
    else if (INFILE(_LT_JSCHEME)) {
      INTERESTING("Jscheme");
    }
    else if (INFILE(_LT_JSR_107_JCACHE_SPEC_2013)) {
      INTERESTING("JSR-107-JCache-Specification-2013");
    }
    else if (INFILE(_LT_JSR_107_JCACHE_SPEC)) {
      INTERESTING("JSR-107-JCache-Specification");
    }
    else if (INFILE(_LT_LAVANTECH)) {
      INTERESTING("LavanTech");
    }
    else if (INFILE(_LT_LHA)) {
      INTERESTING("lha");
    }
    else if (INFILE(_LT_NORTHWOODS_SLA_2021)) {
      INTERESTING("Northwoods-Software-2021");
    }
    else if (INFILE(_LT_OCSL_1_0)) {
      INTERESTING("OCSL-1.0");
    }
    else if (INFILE(_LT_OCULUS_SDK_2020)) {
      INTERESTING("Oculus-SDK-2020");
    }
    else if (INFILE(_LT_OCULUS_SDK)) {
      INTERESTING("Oculus-SDK");
    }
    else if (INFILE(_LT_OLF_CCLA_1_0)) {
      INTERESTING("OLF-CCLA-1.0");
    }
    else if (INFILE(_LT_OLL_1_0)) {
      INTERESTING("OLL-1.0");
    }
    else if (INFILE(_LT_PDL_1_0)) {
      INTERESTING("PDL-1.0");
    }
    else if (INFILE(_LT_POLYFORM_DEFENSIVE_1_0_0)) {
      INTERESTING("PolyForm-Defensive-1.0.0");
    }
    else if (INFILE(_LT_POLYFORM_FREE_TRIAL_1_0_0)) {
      INTERESTING("PolyForm-Free-Trial-1.0.0");
    }
    else if (INFILE(_LT_POLYFORM_INTERNAL_USE_1_0_0)) {
      INTERESTING("PolyForm-Internal-Use-1.0.0");
    }
    else if (INFILE(_LT_POLYFORM_NONCOMMERCIAL_1_0_0)) {
      INTERESTING("PolyForm-Noncommercial-1.0.0");
    }
    else if (INFILE(_LT_POLYFORM_PERIMETER_1_0_0)) {
      INTERESTING("PolyForm-Perimeter-1.0.0");
    }
    else if (INFILE(_LT_POLYFORM_SHIELD_1_0_0)) {
      INTERESTING("PolyForm-Shield-1.0.0");
    }
    else if (INFILE(_LT_POLYFORM_SMALL_BUSINESS_1_0_0)) {
      INTERESTING("PolyForm-Small-Business-1.0.0");
    }
    else if (INFILE(_LT_POLYFORM_STRICT_1_0_0)) {
      INTERESTING("PolyForm-Strict-1.0.0");
    }
    else if (INFILE(_LT_PROSPERITY_1_0_1)) {
      INTERESTING("Prosperity-Public-1.0.1");
    }
    else if (INFILE(_LT_PROSPERITY_2_0)) {
      INTERESTING("Prosperity-Public-2.0");
    }
    else if (INFILE(_LT_SUSTAINABLE_USE_1_0)) {
      INTERESTING("SUL-1.0");
    }
    else if (INFILE(_LT_TTCL)) {
      INTERESTING("Talis-Community");
    }
    else if (INFILE(_LT_UNSPLASH)) {
      INTERESTING("Unsplash");
    }
    else if (INFILE(_LT_YAHOO_BROWSERPLUS_EULA)) {
      INTERESTING("Yahoo-BrowserPlus");
    }
  if (*licStr == NULL_CHAR) {
    checkFileReferences(filetext, size, score, kwbm, isML, isPS);
  }
  cleanLicenceBuffer();
  /*
   * And, If no other licenses are present but there's a reference to
   * something being non-commercial, better note it now.
   */
#if 0
  if (*licStr == NULL_CHAR && !HASKW(kwbm, _KW_public_domain))
#endif
  /* Specific non-commercial license identification */
    if (INFILE(_LT_MATTKRUSE)) {
      INTERESTING("Matt-Kruse");
    }
    else if (INFILE(_LT_IMAGEN)) {
      INTERESTING("IMAGEN");
    }
    else if (INFILE(_LT_DYNARCH_LINKWARE)) {
      INTERESTING("Dynarch-Linkware");
    }
    else if (INFILE(_LT_ACTUATE_BIRT_IHUB_FTYPE_SLA)) {
      INTERESTING("BIRT-iHub-F-Type-Software");
    }
    else if (INFILE(_LT_ADOBE_AIR_SDK_2014)) {
      INTERESTING("Adobe-AIR-SDK-2014");
    }
    else if (INFILE(_LT_ADOBE_AIR_SDK)) {
      INTERESTING("Adobe-AIR-SDK-2008");
    }
    else if (INFILE(_LT_ADOBE_FLASH_PLAYER_EULA_21_0)) {
      INTERESTING("Adobe-Flash-Player-21.0");
    }
    else if (INFILE(_LT_ADOBE_FLEX_4_SDK)) {
      INTERESTING("Adobe-Flex-4-SDK");
    }
    else if (INFILE(_LT_ADOBE_GENERAL_TOU)) {
      INTERESTING("Adobe-General-TOU");
    }
    else if (INFILE(_LT_AGO_PRIVATE_1_0)) {
      INTERESTING("Ago-Private-1.0");
    }
    else if (INFILE(_LT_BAPL_1_0)) {
      INTERESTING("Booz-Allen-Public-v1.0");
    }
    else if (INFILE(_LT_BITTORRENT_EULA)) {
      INTERESTING("bittorrent-eula");
    }
    else if (INFILE(_LT_BITWARDEN_1_0)) {
      INTERESTING("Bitwarden-v1");
    }
    else if (INFILE(_LT_BRAD_MARTINEZ_VB_32)) {
      INTERESTING("Brad-Martinez-VB-32");
    }
    else if (INFILE(_LT_BROADCOM_COMMERCIAL)) {
      INTERESTING("Broadcom-Commercial-Notice");
    }
    else if (INFILE(_LT_BROADCOM_WICED)) {
      INTERESTING("Broadcom-WICED-SDK");
    }
    else if (INFILE(_LT_CHRISTOPHER_VELAZQUEZ)) {
      INTERESTING("Christopher-Velazquez");
    }
    else if (INFILE(_LT_COM_OREILLY_SERVLET)) {
      INTERESTING("com.oreilly.servlet");
    }
    else if (INFILE(_LT_COMMONS_CLAUSE)) {
      INTERESTING("Commons-Clause");
    }
    else if (INFILE(_LT_CRASHLYTICS_AGREEMENT_2018)) {
      INTERESTING("Crashlytics-2018");
    }
    else if (INFILE(_LT_DYNAMIC_DRIVE_TOU)) {
      INTERESTING("Dynamic-Drive-TOU");
    }
    else if (INFILE(_LT_ETALAB_2_0_FR)) {
      INTERESTING("Etalab-Open-2.0-French");
    }
    /* NOTE: etalab-2.0 and etalab-2.0-fr are identical bilingual texts; only etalab-2.0-fr fires */
    else if (INFILE(_LT_EXAMDIFF)) {
      INTERESTING("ExamDiff");
    }
    else if (INFILE(_LT_FANCYZOOM)) {
      INTERESTING("FancyZoom");
    }
    else if (INFILE(_LT_FIRST_WORKS_APPRECIATIVE_1_2)) {
      INTERESTING("First-Works-Appreciative-1.2");
    }
    else if (INFILE(_LT_GCO_V3_0)) {
      INTERESTING("GCO-v3.0");
    }
    else if (INFILE(_LT_GOAHEAD)) {
      INTERESTING("GoAhead");
    }
    else if (INFILE(_LT_GOOGLE_ANALYTICS_TOS_2015)) {
      INTERESTING("Google-Analytics-Terms-of-Service-2015");
    }
    else if (INFILE(_LT_GOOGLE_ANALYTICS_TOS_2016)) {
      INTERESTING("Google-Analytics-Terms-of-Service-2016");
    }
    else if (INFILE(_LT_GOOGLE_ANALYTICS_TOS_2019)) {
      INTERESTING("Google-Analytics-Terms-of-Service-2019");
    }
    else if (INFILE(_LT_GOOGLE_ANALYTICS_TOS)) {
      INTERESTING("Google-Analytics-Terms-of-Service");
    }
    else if (INFILE(_LT_GOOGLE_MAPS_TOS_2018_02_07)) {
      INTERESTING("Google-Maps-Platform-ToS-2018-02-07");
    }
    else if (INFILE(_LT_GOOGLE_MAPS_TOS_2018_05_01)) {
      INTERESTING("Google-Maps-Platform-ToS-2018-05-01");
    }
    else if (INFILE(_LT_GOOGLE_MAPS_TOS_2018_06_07)) {
      INTERESTING("Google-Maps-Platform-ToS-2018-06-07");
    }
    else if (INFILE(_LT_GOOGLE_MAPS_TOS_2018_07_09)) {
      INTERESTING("Google-Maps-Platform-ToS-2018-07-09");
    }
    else if (INFILE(_LT_GOOGLE_MAPS_TOS_2018_07_19)) {
      INTERESTING("Google-Maps-Platform-ToS-2018-07-19");
    }
    else if (INFILE(_LT_GOOGLE_MAPS_TOS_2018_10_01)) {
      INTERESTING("Google-Maps-Platform-ToS-2018-10-01");
    }
    else if (INFILE(_LT_GOOGLE_MAPS_TOS_2018_10_31)) {
      INTERESTING("Google-Maps-Platform-ToS-2018-10-31");
    }
    else if (INFILE(_LT_GOOGLE_MAPS_TOS_2019_05_02)) {
      INTERESTING("Google-Maps-Platform-ToS-2019-05-02");
    }
    else if (INFILE(_LT_GOOGLE_MAPS_TOS_2019_11_21)) {
      INTERESTING("Google-Maps-Platform-ToS-2019-11-21");
    }
    else if (INFILE(_LT_GOOGLE_MAPS_TOS_2020_04_02)) {
      INTERESTING("Google-Maps-Platform-ToS-2020-04-02");
    }
    else if (INFILE(_LT_GOOGLE_MAPS_TOS_2020_04_27)) {
      INTERESTING("Google-Maps-Platform-ToS-2020-04-27");
    }
    else if (INFILE(_LT_GOOGLE_TOS_2013)) {
      INTERESTING("Google-TOS-2013");
    }
    else if (INFILE(_LT_GOOGLE_TOS_2014)) {
      INTERESTING("Google-TOS-2014");
    }
    else if (INFILE(_LT_GOOGLE_TOS_2017)) {
      INTERESTING("Google-TOS-2017");
    }
    else if (INFILE(_LT_GOOGLE_TOS_2019)) {
      INTERESTING("Google-TOS-2019");
    }
    else if (INFILE(_LT_HELIOS_EULA)) {
      INTERESTING("Helios");
    }
    else if (INFILE(_LT_IRFANVIEW_EULA)) {
      INTERESTING("IrfanView");
    }
    else if (INFILE(_LT_ISO_RECORDER)) {
      INTERESTING("ISO-Recorder");
    }
    else if (INFILE(_LT_ISOTOPE_CLA)) {
      INTERESTING("Isotope-Commercial");
    }
    else if (INFILE(_LT_JAM_STAPL)) {
      INTERESTING("Jam-STAPL-Software");
    }
    else if (INFILE(_LT_JAVA_RESEARCH_1_5)) {
      INTERESTING("Java-Research-1.5");
    }
    else if (INFILE(_LT_JAVA_RESEARCH_1_6)) {
      INTERESTING("Java-Research-1.6");
    }
    else if (INFILE(_LT_JETBRAINS_TOOLBOX_OPEN_SOURCE_3)) {
      INTERESTING("JetBrains-Toolbox-Open-Source-v3");
    }
    else if (INFILE(_LT_JRUNNER)) {
      INTERESTING("JRunner");
    }
    else if (INFILE(_LT_MAME) || INFILE(_TITLE_MAME_NAMED)) {
      INTERESTING("MAME");
    }
    else if (INFILE(_LT_MATTHEW_WELCH_FONT_LICENSE)) {
      INTERESTING("Matthew-Welch-Font");
    }
    else if (INFILE(_LT_METAGEEK_INSSIDER_EULA)) {
      INTERESTING("inSSIDer");
    }
    else if (INFILE(_LT_MIKE95)) {
      INTERESTING("Mike95");
    }
    else if (INFILE(_LT_MS_DEVELOPER_SERVICES_AGREEMENT_2018_06)) {
      INTERESTING("MS-Developer-Services-2018-06");
    }
    else if (INFILE(_LT_MS_INVISIBLE_EULA_1_0)) {
      INTERESTING("MS-Invisible-Computing-1.0");
    }
    else if (INFILE(_LT_MS_RESEARCH_SHARED_SOURCE)) {
      INTERESTING("MS-Research-Shared-Source");
    }
    else if (INFILE(_LT_MS_WINDOWS_CONTAINER_BASE_IMAGE_EULA_2020)) {
      INTERESTING("MS-Windows-Container-Base-Image-2020");
    }
    else if (INFILE(_LT_NVIDIA_ISAAC_EULA_2019_1)) {
      INTERESTING("NVIDIA-ISAAC-v2019.1");
    }
    else if (INFILE(_LT_NVIDIA_NGX_EULA_2019)) {
      INTERESTING("NVIDIA-NGX-2019");
    }
    else if (INFILE(_LT_OCB_NON_MILITARY_2013)) {
      INTERESTING("ocb-non-military-2013");
    }
    else if (INFILE(_LT_ORACLE_BCL_JAVASE_JAVAFX_2012)) {
      INTERESTING("Oracle-BCL-for-JavaSE-and-JavaFX-2012");
    }
    else if (INFILE(_LT_ORACLE_BCL_JAVASE_PLATFORM_JAVAFX_2013)) {
      INTERESTING("oracle-bcl-javase-platform-javafx-2013");
    }
    else if (INFILE(_LT_ORACLE_BCL_JAVASE_PLATFORM_JAVAFX_2017)) {
      INTERESTING("oracle-bcl-javase-platform-javafx-2017");
    }
    else if (INFILE(_LT_ORACLE_WEB_SITES_TOU)) {
      INTERESTING("Oracle-Web-Sites-TOU");
    }
    else if (INFILE(_LT_PFTUS_1_1)) {
      INTERESTING("PFTUS-license");
    }
    else if (INFILE(_LT_PHILIPS_PROPRIETARY_NOTICE_2000)) {
      INTERESTING("Philips-Proprietary-Notice-2000");
    }
    else if (INFILE(_LT_PIVOTAL_TOU)) {
      INTERESTING("Pivotal-Software-Terms-of-Use");
    }
    else if (INFILE(_LT_QUIN_STREET)) {
      INTERESTING("QuinStreet");
    }
    else if (INFILE(_LT_ROGUE_WAVE)) {
      INTERESTING("Rogue-Wave-Software");
    }
    else if (INFILE(_LT_RSA_MD2)) {
      INTERESTING("RSA-MD2");
    }
    else if (INFILE(_LT_RUTE)) {
      INTERESTING("Rute-Users-Tutorial-and-Exposition-0.8.0");
    }
    else if (INFILE(_LT_SCILAB_EN_2005)) {
      INTERESTING("SCILAB-en-2005");
    }
    else if (INFILE(_LT_SCILAB_FR)) {
      INTERESTING("SCILAB-FR");
    }
    else if (INFILE(_LT_SCSL_3_0)) {
      INTERESTING("SCSL-3.0");
    }
    else if (INFILE(_LT_SLYSOFT_EULA)) {
      INTERESTING("SlySoft");
    }
    else if (INFILE(_LT_SMSC_NON_COMMERCIAL_2012)) {
      INTERESTING("SMSC-Non-Commercial-2012");
    }
    else if (INFILE(_LT_STREAM_BENCHMARK)) {
      INTERESTING("STREAM-Benchmark");
    }
    else if (INFILE(_LT_TENABLE_NESSUS)) {
      INTERESTING("Tenable-Nessus");
    }
    else if (INFILE(_LT_TGPPL_1_0)) {
      INTERESTING("TGPPL-1.0");
    }
    else if (INFILE(_LT_THOMAS_BANDT)) {
      INTERESTING("Thomas-Bandt");
    }
    else if (INFILE(_LT_TRIPTRACKER)) {
      INTERESTING("TripTracker");
    }
    else if (INFILE(_LT_VNC_VIEWER_IOS)) {
      INTERESTING("VNCViewer-iOS");
    }
    else if (INFILE(_LT_WIFI_ALLIANCE)) {
      INTERESTING("Wi-Fi-Alliance");
    }
    else if (INFILE(_LT_YAHOO_MESSENGER_EULA)) {
      INTERESTING("Yahoo-Messenger");
    }
    if (maxInterest != IL_HIGH && !HASKW(kwbm, _KW_public_domain) &&
        NOT_INFILE(_PHR_COMMERC_NONCOMM)) {
      if (INFILE(_LT_NONCOMMERCIAL_1)) {
        INTERESTING(lDebug ? "NonC(1)" : "Non-commercial");
      }
      else if (INFILE(_LT_ZZNON_COMMERC1)) {
        INTERESTING(lDebug ? "NonC(2)" : "Non-commercial");
      }
      else if (INFILE(_LT_ZZNON_COMMERC2)) {
        INTERESTING(lDebug ? "NonC(3)" : "Non-commercial");
      }
      else if (HASTEXT(_TEXT_COMMERC, 0) &&
          INFILE(_PHR_NONCOMMERCIAL)) {
        INTERESTING(lDebug ? "NonC(4)" : "Non-commercial");
      }
    }
  if (INFILE(_LT_NOT_OPENSOURCE)) {
    INTERESTING("Not-OpenSource");
  }
  listClear(&whereList, NO);      /* again, clear "unused" matches */
  cleanLicenceBuffer();
  /*
   * Look for footprints that declare something as proprietary... if we such
   * a statement, we care about the Copyright owner, too.
   */
  if (maxInterest != IL_HIGH) { /* if (*licStr == NULL_CHAR) { */
    j = 0;  /* just a flag */
    if (INFILE(_LT_GEN_PROPRIETARY_1)) {
      INTERESTING(lDebug ? "Prop(1)" : "COMMERCIAL");
      j++;
    }
    else if (INFILE(_LT_GEN_PROPRIETARY_2)) {
      INTERESTING(lDebug ? "Prop(2)" : "COMMERCIAL");
      j++;
    }
    else if (INFILE(_LT_GEN_PROPRIETARY_3)) {
      INTERESTING(lDebug ? "Prop(3)" : "COMMERCIAL");
      j++;
    }
    else if (INFILE(_LT_GEN_PROPRIETARY_4)) {
      INTERESTING(lDebug ? "Prop(4)" : "COMMERCIAL");
      j++;
    }
    else if (INFILE(_LT_GEN_PROPRIETARY_5)) {
      INTERESTING(lDebug ? "Prop(5)" : "COMMERCIAL");
      j++;
    }
    else if (INFILE(_LT_GEN_PROPRIETARY_6)) {
      INTERESTING(lDebug ? "Prop(6)" : "COMMERCIAL");
      j++;
    }
    else if (INFILE(_LT_GEN_PROPRIETARY_7)) {
      INTERESTING(lDebug ? "Prop(7)" : "COMMERCIAL");
      j++;
    }
    else if (INFILE(_LT_GEN_PROPRIETARY_8)) {
      INTERESTING(lDebug ? "Prop(8)" : "COMMERCIAL");
      j++;
    }
    if (j) {
      checkCornerCases(filetext, size, score, kwbm, isML,
          isPS, nw, YES);
    }
  }
  listClear(&whereList, NO);      /* again, clear "unused" matches */
  cleanLicenceBuffer();
  /*
   * Haskell Language Report License
   */
  if (INFILE(_LT_HASKELL_REPORT)) {
    INTERESTING("HaskellReport");
  }
  cleanLicenceBuffer();
  /*
   * Scheme Language Report License
   */
  if (INFILE(_LT_SCHEME_REPORT)) {
    INTERESTING("SchemeReport");
  }
  cleanLicenceBuffer();
  /*
   * German Data Licences (DL-DE family)
   */
  if (INFILE(_LT_DL_DE_ZERO_2)) {
    INTERESTING("DL-DE-ZERO-2.0");
  }
  else if (INFILE(_LT_DL_DE_BY_2_EN) || INFILE(_LT_DL_DE_BY_2_DE)) {
    INTERESTING("DL-DE-BY-2.0");
  }
  else if (INFILE(_LT_DL_DE_BY_NC_1_EN) || INFILE(_LT_DL_DE_BY_NC_1_DE)) {
    INTERESTING("DL-DE-BY-NC-1.0");
  }
  else if (INFILE(_LT_DL_DE_BY_1_EN) || INFILE(_LT_DL_DE_BY_1_DE)) {
    INTERESTING("DL-DE-BY-1.0");
  }
  cleanLicenceBuffer();
  /*
   * Norwegian Licence for Open Government Data (NLOD)
   */
  if (INFILE(_LT_NLOD_20_TEXT)) {
    INTERESTING("NLOD-2.0");
  }
  else if (INFILE(_LT_NLOD_10_TEXT)) {
    INTERESTING("NLOD-1.0");
  }
  cleanLicenceBuffer();
  /*
   * Statistics Canada Open License (SCOLA - French)
   */
  if (INFILE(_LT_SCOLA_FR)) {
    INTERESTING("OGL-Canada-SCOL");
  }
  cleanLicenceBuffer();
  /*
   * Canadian Open Government Licences
   */
  if (INFILE(_LT_OGL_TORONTO)) {
    INTERESTING("OGL-Toronto-1.0");
  }
  else if (INFILE(_LT_OGL_ONTARIO)) {
    INTERESTING("OGL-Ontario-1.0");
  }
  else if (INFILE(_LT_OGL_NOVA_SCOTIA)) {
    INTERESTING("OGL-Nova-Scotia-1.0");
  }
  else if (INFILE(_LT_OGL_BC)) {
    INTERESTING("OGL-British-Columbia-2.0");
  }
  else if (INFILE(_LT_OGL_ALBERTA)) {
    INTERESTING("OGL-Alberta-2.1");
  }
  else if (INFILE(_LT_OGL_CANADA_EN) || INFILE(_LT_OGL_CANADA_FR)) {
    INTERESTING("OGL-Canada-2.0");
  }
  cleanLicenceBuffer();
  /*
   * Parity Public License 6.0.0
   */
  if (INFILE(_LT_PARITY_600)) {
    INTERESTING("Parity-6.0.0");
  }
  else if (INFILE(_LT_PARITY_700)) {
    INTERESTING("Parity-7.0.0");
  }
  cleanLicenceBuffer();
  /*
   * Cryptographic Autonomy License
   */
  /* The license text itself shows both notices, so skip it */
  if (INFILE(_LT_CAL_10_CWE) && NOT_INFILE(_LT_CAL_10_NOTICES)) {
    INTERESTING("CAL-1.0-Combined-Work-Exception");
  }
  else if (INFILE(_LT_CAL_10)) {
    INTERESTING("CAL-1.0");
  }
  cleanLicenceBuffer();
  /*
   * Licence Art Libre 1.3
   */
  if (INFILE(_LT_LAL_13)) {
    INTERESTING("LAL-1.3");
  }
  cleanLicenceBuffer();
  /*
   * COIL-1.0 (Copyfree Open Innovation License)
   */
  if (INFILE(_LT_COIL_10)) {
    INTERESTING("COIL-1.0");
  }
  cleanLicenceBuffer();
  /*
   * TTWL (Text-Tabs+Wrap License)
   */
  if (INFILE(_LT_TTWL)) {
    INTERESTING("TTWL");
  }
  cleanLicenceBuffer();
  /*
   * HIDAPI License
   */
  if (INFILE(_LT_HIDAPI)) {
    INTERESTING("HIDAPI");
  }
  cleanLicenceBuffer();
  /*
   * ulem License
   */
  if (INFILE(_LT_ULEM)) {
    INTERESTING("ulem");
  }
  cleanLicenceBuffer();
  /*
   * UnixCrypt License
   */
  if (INFILE(_LT_UNIXCRYPT)) {
    INTERESTING("UnixCrypt");
  }
  cleanLicenceBuffer();
  /*
   * fwlw License
   */
  if (INFILE(_LT_FWLW)) {
    INTERESTING("fwlw");
  }
  cleanLicenceBuffer();
  /*
   * McPhee Slideshow License
   */
  if (INFILE(_LT_MCPHEE_SLIDESHOW)) {
    INTERESTING("McPhee-slideshow");
  }
  cleanLicenceBuffer();
  /*
   * MIPS Computer Systems License
   */
  if (INFILE(_LT_MIPS_CS)) {
    INTERESTING("MIPS");
  }
  cleanLicenceBuffer();
  /*
   * MPEG Software Simulation Group License
   */
  if (INFILE(_LT_MPEG_SSG)) {
    INTERESTING("MPEG-SSG");
  }
  cleanLicenceBuffer();
  /*
   * Kastrup License
   */
  if (INFILE(_LT_KASTRUP)) {
    INTERESTING("Kastrup");
  }
  cleanLicenceBuffer();
  /*
   * swrule License
   */
  if (INFILE(_LT_SWRULE)) {
    INTERESTING("swrule");
  }
  cleanLicenceBuffer();
  /*
   * softSurfer License
   */
  if (INFILE(_LT_SOFTSURFER)) {
    INTERESTING("softSurfer");
  }
  cleanLicenceBuffer();
  /*
   * Widget Workshop License
   */
  if (INFILE(_LT_WIDGET_WORKSHOP)) {
    INTERESTING("Widget-Workshop");
  }
  cleanLicenceBuffer();
  /*
   * LPD-document (Peter Deutsch Document License)
   */
  if (INFILE(_LT_LPD_DOCUMENT)) {
    INTERESTING("LPD-document");
  }
  cleanLicenceBuffer();
  /*
   * Zeeff License
   */
  if (INFILE(_LT_ZEEFF)) {
    INTERESTING("Zeeff");
  }
  cleanLicenceBuffer();
  /*
   * DEC-3-Clause License
   */
  if (INFILE(_LT_DEC_3_CLAUSE)) {
    INTERESTING("DEC-3-Clause");
  }
  cleanLicenceBuffer();
  /*
   * Lucida Bitmap Fonts (Bigelow & Holmes)
   */
  if (INFILE(_LT_LUCIDA_BITMAP)) {
    INTERESTING("Lucida-Bitmap-Fonts");
  }
  cleanLicenceBuffer();
  /*
   * ISO 8879 Permission
   */
  if (INFILE(_LT_ISO_8879)) {
    INTERESTING("ISO-permission");
  }
  cleanLicenceBuffer();
  /*
   * threeparttable License
   */
  if (INFILE(_LT_THREEPARTTABLE)) {
    INTERESTING("threeparttable");
  }
  cleanLicenceBuffer();
  /*
   * OWL-0.9.4 (Open Works License)
   */
  if (INFILE(_LT_OWL_094)) {
    INTERESTING("OWL-0.9.4");
  }
  cleanLicenceBuffer();
  /*
   * vhfPL 1.1
   */
  if (INFILE(_LT_VHFPL_11)) {
    INTERESTING("vhfPL-1.1");
  }
  cleanLicenceBuffer();
  /*
   * NXLOG Public License 1.0
   */
  if (INFILE(_LT_NXLOG_PL_10)) {
    INTERESTING("NXLOG-PL-1.0");
  }
  cleanLicenceBuffer();
  /*
   * Devblocks Public License 1.0
   */
  if (INFILE(_LT_DEVBLOCKS_10)) {
    INTERESTING("Devblocks-1.0");
  }
  cleanLicenceBuffer();
  /*
   * Treeware License
   */
  if (INFILE(_LT_TREEWARE_1) || INFILE(_LT_TREEWARE_2) || INFILE(_LT_TREEWARE_OPT2)) {
    INTERESTING("Treeware");
  }
  cleanLicenceBuffer();
  /*
   * AMD ASPF 2023
   */
  if (INFILE(_LT_AMD_ASPF_2023) && NOT_INFILE(_TITLE_AMD_SEV)) {
    INTERESTING("AMD-ASPF-2023");
  }
  cleanLicenceBuffer();
  /*
   * Bosch Sensortec 2023
   */
  if (INFILE(_LT_BOSCH_SENSORTEC)) {
    INTERESTING("Bosch-Sensortec");
  }
  cleanLicenceBuffer();
  /*
   * Broadcom firmware licenses
   */
  if (INFILE(_LT_BROADCOM_RPI)) {
    INTERESTING("Broadcom-Raspberry-Pi");
  }
  else if (INFILE(_LT_BROADCOM_CONFIDENTIAL)) {
    INTERESTING("Broadcom-Confidential");
  }
  cleanLicenceBuffer();
  /*
   * Marvell Firmware 2019
   */
  if (INFILE(_LT_MARVELL_FW)) {
    INTERESTING("Marvell-Firmware-2019");
  }
  cleanLicenceBuffer();
  /*
   * MediaTek Proprietary 2008
   */
  if (INFILE(_LT_MEDIATEK_2008)) {
    INTERESTING("MediaTek-Proprietary-2008");
  }
  cleanLicenceBuffer();
  /*
   * Microchip Products 2018
   */
  if (INFILE(_LT_MICROCHIP_2018)) {
    INTERESTING("Microchip-Products-2018");
  }
  cleanLicenceBuffer();
  /*
   * Motorola License
   */
  if (INFILE(_LT_MOTOROLA)) {
    INTERESTING("Motorola");
  }
  cleanLicenceBuffer();
  /*
   * Nortel DASA License
   */
  if (INFILE(_LT_NORTEL_DASA)) {
    INTERESTING("Nortel-DASA");
  }
  cleanLicenceBuffer();
  /*
   * NVIDIA with Government Qualifications
   */
  if (INFILE(_LT_NVIDIA_GOV)) {
    INTERESTING("NVIDIA-Gov");
  }
  cleanLicenceBuffer();
  /*
   * NXP Linux Firmware
   */
  if (INFILE(_LT_NXP_LINUX_FW)) {
    INTERESTING("NXP-Linux-Firmware");
  }
  cleanLicenceBuffer();
  /*
   * Rockchip Proprietary (various years)
   */
  if (INFILE(_LT_ROCKCHIP_2023)) {
    INTERESTING("Rockchip-Proprietary-2023");
  }
  else if (INFILE(_LT_ROCKCHIP_2022)) {
    INTERESTING("Rockchip-Proprietary-2022");
  }
  else if (INFILE(_LT_ROCKCHIP_2019)) {
    INTERESTING("Rockchip-Proprietary-2019");
  }
  cleanLicenceBuffer();
  /*
   * Silicon Image 2007
   */
  if (INFILE(_LT_SILICON_IMAGE)) {
    INTERESTING("Silicon-Image-2007");
  }
  cleanLicenceBuffer();
  /*
   * Texas Instruments licenses
   */
  if (INFILE(_LT_TI_RESTRICTED)) {
    INTERESTING("TI-Restricted");
  }
  else if (INFILE(_LT_TI_LINUX_FW) && NOT_INFILE(_LT_TI_TFL)) {
    INTERESTING("TI-Linux-Firmware");
  }
  cleanLicenceBuffer();
  /*
   * Wind River Commercial License
   */
  if (INFILE(_LT_WIND_RIVER)) {
    INTERESTING("Wind-River-Commercial");
  }
  cleanLicenceBuffer();
  /*
   * BigScience/CreativeML RAIL licenses
   */
  if (INFILE(_LT_CREATIVEML_RAIL_M2)) {
    INTERESTING("CreativeML-OpenRAIL-M2");
  }
  else if (INFILE(_LT_STABLE_DIFFUSION)) {
    INTERESTING("CreativeML-OpenRAIL-M");
  }
  else if (INFILE(_LT_BIGSCIENCE_RAIL_M)) {
    INTERESTING("BigScience-OpenRAIL-M");
  }
  else if (INFILE(_LT_BIGCODE_RAIL_M_V1)) {
    INTERESTING("BigCode-OpenRAIL-M-v1");
  }
  else if (INFILE(_LT_BIGSCIENCE_RAIL_1_0)) {
    INTERESTING("BigScience-RAIL-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_COCKROACHDB_SOFTWARE)) {
    INTERESTING("CockroachDB-Software-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CODE_CREDIT_1_1_0)) {
    INTERESTING("Code-Credit-License-1.1.0");
  }
  else if (INFILE(_LT_CODE_CREDIT_1_0_1)) {
    INTERESTING("Code-Credit-License-1.0.1");
  }
  else if (INFILE(_LT_CODE_CREDIT_1_0_0)) {
    INTERESTING("Code-Credit-License-1.0.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_COGNITIVEWEB_OSL_1_1)) {
    INTERESTING("CognitiveWeb-Open-Source-License-1.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_COGVIDEOX)) {
    INTERESTING("The-CogVideoX-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CONFLUENT_COMMUNITY_1_0)) {
    INTERESTING("Confluent-Community-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DEFOLD_1_0)) {
    INTERESTING("Defold-1.0");
  }
  cleanLicenceBuffer();
  /*
   * NYSL 0.9982 (Japanese license)
   */
  if (INFILE(_LT_NYSL_JP)) {
    INTERESTING("NYSL-0.9982");
  }
  cleanLicenceBuffer();
  /*
   * AI/ML model licenses
   */
  if (INFILE(_LT_GEMMA_PUP)) {
    INTERESTING("Gemma-PUP");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GEMINI_TOS)) {
    INTERESTING("Gemini-API-TOS");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PLAYGROUND_V2)) {
    INTERESTING("Playground-v2-Community");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SALESFORCE_AI_AUP)) {
    INTERESTING("Salesforce-AI-AUP");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPENAI_TOU)) {
    INTERESTING("OpenAI-TOU");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GOOGLE_ML_KIT)) {
    INTERESTING("Google-ML-Kit-TOS");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MAX_MOJO)) {
    INTERESTING("MAX-Mojo-Community");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_STACK_TOS)) {
    INTERESTING("The-Stack-TOS");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DATABRICKS_DB)) {
    INTERESTING("Databricks-DB");
  }
  cleanLicenceBuffer();
  /*
   * Patent licenses
   */
  if (INFILE(_LT_CISCO_AVC)) {
    INTERESTING("Cisco-AVC-H264");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_XIPH_PATENT)) {
    INTERESTING("Xiph-Opus-Patent");
  }
  cleanLicenceBuffer();
  /*
   * CERN Attribution 1995
   */
  if (INFILE(_LT_CERN_ATTRIB)) {
    INTERESTING("CERN-Attribution-1995");
  }
  cleanLicenceBuffer();
  /*
   * Font licenses
   */
  if (INFILE(_LT_KFGQPC)) {
    INTERESTING("KFGQPC-Uthmanic-Script");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MANFRED_KLEIN)) {
    INTERESTING("Manfred-Klein-Fonts");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_WADALAB)) {
    INTERESTING("Wadalab");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GENERALUSER_GS)) {
    INTERESTING("GeneralUser-GS-2.0");
  }
  cleanLicenceBuffer();
  /*
   * ASN.1 Object Dumping Code License
   */
  if (INFILE(_LT_ASN1_DUMP)) {
    INTERESTING("ASN1-Object-Dump");
  }
  cleanLicenceBuffer();
  /*
   * musl attribution exception
   */
  if (INFILE(_LT_MUSL_EXCEPTION)) {
    INTERESTING("musl-exception");
  }
  cleanLicenceBuffer();
  /*
   * Commercial/proprietary software licenses
   */
  if (INFILE(_LT_CLEARTHOUGHT_20)) {
    INTERESTING("Clearthought-2.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CODEXIA)) {
    INTERESTING("Codexia");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CRUNCHBASE)) {
    INTERESTING("Crunchbase-Data");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CUBIWARE_10)) {
    INTERESTING("Cubiware-Software-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CWE_TOU)) {
    INTERESTING("CWE-TOU");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DAMAIL)) {
    INTERESTING("DAMAIL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DATAMEKANIX)) {
    INTERESTING("DataMekanix");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DENNIS_FERGUSON)) {
    INTERESTING("Dennis-Ferguson");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DHTMLAB_PUBLIC)) {
    INTERESTING("dhtmlab-Public");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DOKPLOY_DSAL)) {
    INTERESTING("Dokploy-DSAL-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DTREE)) {
    INTERESTING("dtree");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ECFONTS)) {
    INTERESTING("ECFonts-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ECMA_NO_PATENT)) {
    INTERESTING("Ecma-No-Patent");
  }
  else if (INFILE(_LT_ECMA_STD_2024)) {
    INTERESTING("Ecma-Standard-2024");
  }
  else if (INFILE(_LT_ECMA_DOC)) {
    INTERESTING("Ecma-Documentation");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_EPAPERPRESS)) {
    INTERESTING("ePaperPress");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_EQVSL)) {
    INTERESTING("eQVSL-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FABIEN_TASSIN)) {
    INTERESTING("Fabien-Tassin");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FLEXBYTE)) {
    INTERESTING("Flexbyte");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FPL)) {
    INTERESTING("FPL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FTDI)) {
    INTERESTING("FTDI");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GDCL)) {
    INTERESTING("GDCL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GOOD_BOY)) {
    INTERESTING("Good-Boy");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HACKING_LICENSE)) {
    INTERESTING("Hacking-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HERE_PROPRIETARY)) {
    INTERESTING("HERE-Proprietary");
  }
  else if (INFILE(_LT_HERE_DISCLAIMER)) {
    INTERESTING("HERE-Disclaimer");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HOT_POTATO)) {
    INTERESTING("Hot-Potato");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HTML5_SPEC)) {
    INTERESTING("HTML5-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_IAN_KAPLAN)) {
    INTERESTING("Ian-Kaplan");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ICANN_PUBLIC)) {
    INTERESTING("ICANN-Public");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ISSL_2022)) {
    INTERESTING("ISSL-2022");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_JASON_MAYES)) {
    INTERESTING("Jason-Mayes");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_JJ2000)) {
    INTERESTING("JJ2000");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_JSFROMHELL)) {
    INTERESTING("JSFromHell");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_KARL_PETERSON)) {
    INTERESTING("Karl-Peterson");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_KEITH_RULE)) {
    INTERESTING("Keith-Rule");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_KO_MAN_PAGE)) {
    INTERESTING("Korean-Manpage");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LENS_TOS)) {
    INTERESTING("Lens-TOS-2023");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LINUXHOWTOS)) {
    INTERESTING("LinuxHowtos");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MARKUS_MUMMERT)) {
    INTERESTING("Markus-Mummert");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MATTHEW_KWAN)) {
    INTERESTING("Matthew-Kwan");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NCSC_NL)) {
    INTERESTING("NCSC-NL-Disclaimer");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NEWRAN)) {
    INTERESTING("Newran");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NIST_SRD)) {
    INTERESTING("NIST-SRD");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NWHM)) {
    INTERESTING("NWHM");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OOURA_2001)) {
    INTERESTING("OOURA-2001");
  }
  cleanLicenceBuffer();
  /*
   * Oracle licenses
   */
  if (INFILE(_LT_ORACLE_MASTER)) {
    INTERESTING("Oracle-Master-Agreement");
  }
  else if (INFILE(_LT_ORACLE_COMM_DB)) {
    INTERESTING("Oracle-Commercial-DB-11g2");
  }
  else if (INFILE(_LT_ORACLE_FREE)) {
    INTERESTING("Oracle-Free-2018");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_O_YOUNG_JONG)) {
    INTERESTING("O-Young-Jong");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PAUL_HSIEH_DERIV)) {
    INTERESTING("Paul-Hsieh-Derivative");
  }
  cleanLicenceBuffer();
  cleanLicenceBuffer();
  cleanLicenceBuffer();
  if (INFILE(_LT_PAULO_SOARES)) {
    INTERESTING("Paulo-Soares");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PERL_10)) {
    INTERESTING("Perl-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PFE_NOTICE)) {
    INTERESTING("PFE-Proprietary");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_POKE_WIGGLE)) {
    INTERESTING("Poke-Wiggle-Proprietary");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_QUIRKSMODE)) {
    INTERESTING("Quirksmode");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RED_HAT_TM)) {
    INTERESTING("Red-Hat-Trademarks");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RYSZARD_SZOPA)) {
    INTERESTING("Ryszard-Szopa");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SCRIPT_ASYLUM)) {
    INTERESTING("Script-Asylum");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SCRUB)) {
    INTERESTING("SCRUB");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SHITAL_SHAH)) {
    INTERESTING("Shital-Shah");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SNAPEDA_EXCEPTION)) {
    INTERESTING("SnapEDA-Design-Exception-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_STU_NICHOLLS)) {
    INTERESTING("Stu-Nicholls");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TEAMDEV)) {
    INTERESTING("TeamDev-Services");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TCG_SPEC_V2)) {
    INTERESTING("TCG-Spec-License-v2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TIGER_CRYPTO)) {
    INTERESTING("Tiger-Crypto");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TIGRA_CAL)) {
    INTERESTING("Tigra-Calendar-3.2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TIMESTAMP_PICKER)) {
    INTERESTING("Timestamp-Picker");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_UBC_FREE)) {
    INTERESTING("UBC");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_UNPBOOK)) {
    INTERESTING("unpbook");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_VBACCELERATOR)) {
    INTERESTING("vbAccelerator");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_VISUAL_IDIOT)) {
    INTERESTING("Visual-Idiot");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_WHOSONFIRST)) {
    INTERESTING("WhosOnFirst");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_WILLIAM_ALEXANDER)) {
    INTERESTING("William-Alexander");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_WINK)) {
    INTERESTING("Wink");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_WINZIP_SE)) {
    INTERESTING("WinZip-Self-Extractor");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_WROX_DOWNLOAD)) {
    INTERESTING("Wrox-Download");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_WXWINDOWS_U_30)) {
    INTERESTING("wxWindows-Unrestricted-3.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_XXD)) {
    INTERESTING("xxd");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_YALE_CAS)) {
    INTERESTING("Yale-CAS");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_YENSDESIGN)) {
    INTERESTING("Yensdesign");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_YOLO_10)) {
    INTERESTING("YOLO-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ZIPEG)) {
    INTERESTING("Zipeg");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ZUGFERD)) {
    INTERESTING("ZUGFeRD-2.2.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CAREWARE)) {
    INTERESTING("Careware");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CCL_2026)) {
    INTERESTING("CCL-2026");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CCLRC)) {
    INTERESTING("CCLRC");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DBAD_11)) {
    INTERESTING("DBAD-1.1");
  }
  else if (INFILE(_LT_DBAD)) {
    INTERESTING("DBAD");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ASWF_DIGITAL_11)) {
    INTERESTING("ASWF-Digital-Assets-1.1");
  }
  else if (INFILE(_LT_ASWF_DIGITAL_10)) {
    INTERESTING("ASWF-Digital-Assets-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CERN_OHL_S_20)) {
    INTERESTING("CERN-OHL-S-2.0");
  }
  else if (INFILE(_LT_CERN_OHL_W_20)) {
    INTERESTING("CERN-OHL-W-2.0");
  }
  else if (INFILE(_LT_CERN_OHL_P_20)) {
    INTERESTING("CERN-OHL-P-2.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ESA_PL_SC_24)) {
    INTERESTING("ESA-PL-strong-copyleft-2.4");
  }
  else if (INFILE(_LT_ESA_PL_PERM_24)) {
    INTERESTING("ESA-PL-permissive-2.4");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ADOBE_UTOPIA)) {
    INTERESTING("Adobe-Utopia");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ALGLIB_DOC)) {
    INTERESTING("ALGLIB-Documentation");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ARPHIC_1999)) {
    INTERESTING("Arphic-1999");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ASPELL_RU)) {
    INTERESTING("Aspell-RU");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ASTERISK_EXCEPTION)) {
    INTERESTING("Asterisk-exception");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BRIAN_GLADMAN)) {
    INTERESTING("Brian-Gladman-2-Clause");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CAPEC_TOU)) {
    INTERESTING("CAPEC-tou");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CHECK_CVS)) {
    INTERESTING("check-cvs");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CRONYX)) {
    INTERESTING("Cronyx");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CVE_TOU)) {
    INTERESTING("cve-tou");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DANTE_TREGLIA)) {
    INTERESTING("Game-Programming-Gems");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FBM)) {
    INTERESTING("FBM");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FREEBSD_DOC)) {
    INTERESTING("FreeBSD-DOC");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GNOME_EXAMPLES_EXCEPTION)) {
    INTERESTING("GNOME-examples-exception");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HYPHEN_BULGARIAN)) {
    INTERESTING("hyphen-bulgarian");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_IEC_CODE_EULA)) {
    INTERESTING("IEC-Code-Components-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_JOVE)) {
    INTERESTING("jove");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MAGAZ)) {
    INTERESTING("magaz");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MAILPRIO)) {
    INTERESTING("mailprio");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MINECRAFT_MOD)) {
    INTERESTING("MMPL-1.0.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MMIXWARE)) {
    INTERESTING("MMIXware");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MPI_PERMISSIVE)) {
    INTERESTING("mpi-permissive");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MPLUS_FREE_FONT) && NOT_INFILE(_CR_MPLUS)) {
    INTERESTING("mplus");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NTIA_PD)) {
    INTERESTING("NTIA-PD");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OFFIS)) {
    INTERESTING("OFFIS");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPENVISION)) {
    INTERESTING("OpenVision");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPL_UK_30)) {
    INTERESTING("OPL-UK-3.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PARATYPE_FREE_13)) {
    INTERESTING("ParaType-Free-Font-1.3");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PNMSTITCH)) {
    INTERESTING("pnmstitch");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SSH_KEYSCAN)) {
    INTERESTING("ssh-keyscan");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_THIRDEYE)) {
    INTERESTING("ThirdEye");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_UNRAR)) {
    INTERESTING("UnRAR");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_XZOOM)) {
    INTERESTING("xzoom");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_AARDVARK_PY_2014)) {
    INTERESTING("Aardvark-I2C-SPI-2014");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ACCELLERA_SYSTEMC)) {
    INTERESTING("SystemC-Open-Source-License-Agreement");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ACTER_PSL_1_0)) {
    INTERESTING("Acter-Public-Source-License-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ADAPTEC_EULA)) {
    INTERESTING("Adaptec-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ADDTHIS_MOBILE_SDK_1_0)) {
    INTERESTING("AddThis-Mobile-Application-SDK-License-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ADOBE_EULA)) {
    INTERESTING("Adobe-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_AG_GRID_ENTERPRISE)) {
    INTERESTING("AG-Grid-Enterprise-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_AGTPL)) {
    INTERESTING("AGTPL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ALEXISISAAC_FREEWARE)) {
    INTERESTING("Alexisisaac-Freeware-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_AMAZON_REDSHIFT_JDBC)) {
    INTERESTING("Amazon-Redshift-JDBC-Driver-License-Agreement");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_AMAZON_SL)) {
    INTERESTING("Amazon-Software-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_AMD_LINUX_FIRMWARE_EXPORT)) {
    INTERESTING("AMD-Linux-Firmware-Export-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ANACONDA_TOS_2024_03_30)) {
    INTERESTING("Anaconda-TOS-2024-03-30");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ANDROID_SDK_PREVIEW_2015)) {
    INTERESTING("Android-SDK-Preview-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ANSWERCAREFULLY_TOU_2025)) {
    INTERESTING("AnswerCarefully-Dataset-ToU-2025");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_APPFIRE_EULA)) {
    INTERESTING("Appfire-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_APPLE_ATTRIBUTION)) {
    INTERESTING("Apple-Attribution-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_APPLE_MPEG_4)) {
    INTERESTING("Apple-MPEG-4-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_APPSFLYER_FRAMEWORK)) {
    INTERESTING("AppsFlyer-Framework-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ARM_CORTEX_MX)) {
    INTERESTING("ARM-Cortex-Mx-Proprietary");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ARM_LLVM_SGA)) {
    INTERESTING("ARM-LLVM-Grant");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ASMUS)) {
    INTERESTING("ASMUS-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ATLASSIAN_MARKETPLACE_TOU)) {
    INTERESTING("Atlassian-Marketplace-Terms-of-Use");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_AUTHORIZENET_SDK)) {
    INTERESTING("AuthorizeNet-SDK-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_AUTODESK_3D_SFT_3_0)) {
    INTERESTING("Autodesk-3D-Studio-File-Toolkit-for-Release-3");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_AUTOIT_EULA)) {
    INTERESTING("Autoit-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BEA_2_1)) {
    INTERESTING("BEA-2.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BEAL_SCREAMER)) {
    INTERESTING("Beal-Screamer-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BEEGFS_EULA_2024)) {
    INTERESTING("BeeGFS-EULA-2024");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BINARY_LINUX_FIRMWARE)) {
    INTERESTING("Binary-Only-Linux-Firmware-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BIOPYTHON)) {
    INTERESTING("Biopython-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BPEL4WS_SPEC)) {
    INTERESTING("BPEL4WS-Specification-license");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BRANKAS_OPEN_LICENSE_1_0)) {
    INTERESTING("Brankas-Open-License-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BROADCOM_LINUX_FIRMWARE)) {
    INTERESTING("Broadcom-Linux-Firmware-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BROADCOM_LINUX_TIMER)) {
    INTERESTING("Broadcom-Warranty-Disclaimer");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BROADCOM_OPUS_PATENT)) {
    INTERESTING("Broadcom-Opus-Patent-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BROADCOM_STANDARD_TERMS)) {
    INTERESTING("Broadcom-Standard-Terms");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BROADCOM_UNMODIFIED_EXCEPTIO)) {
    INTERESTING("Broadcom-Unmodified-Linking-Exception");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BSD_DPT)) {
    INTERESTING("BSD-DPT");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BUDIBASE_SQS_2023)) {
    INTERESTING("Budibase-SQS-License-2023");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BUGSENSE_SDK)) {
    INTERESTING("BugSense-SDK-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BYTEMARK)) {
    INTERESTING("BYTEmark-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CADENCE_LINUX_FIRMWARE)) {
    INTERESTING("Cadence-Linux-Firmware-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CAMUNDA_1_0)) {
    INTERESTING("Camunda-License-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CANONICAL_HA_CLA_ANY_E_V1_2)) {
    INTERESTING("Canonical-HA-CLA-ANY-E-v1.2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CANONICAL_HA_CLA_ANY_I_V1_2)) {
    INTERESTING("Canonical-HA-CLA-ANY-I-v1.2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CAVIUM_MALLOC)) {
    INTERESTING("Cavium-malloc-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CEXCEPT_2008)) {
    INTERESTING("cexcept-License-2008");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CGIC)) {
    INTERESTING("CGIC-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CHILLICREAM_1_0)) {
    INTERESTING("ChilliCream-License-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CNCF_CORPORATE_CLA_1_0)) {
    INTERESTING("CNCF-Corporate-CLA-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CNCF_INDIVIDUAL_CLA_1_0)) {
    INTERESTING("CNCF-Individual-CLA-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CODEGURU_PERMISSIONS)) {
    INTERESTING("CodeGuru-Permissions");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_COMMONJ_TIMER)) {
    INTERESTING("CommonJ-Timer-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_COUCHBASE_COMMUNITY)) {
    INTERESTING("Couchbase-Community-Edition-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CPP_CORE_GUIDELINES)) {
    INTERESTING("CppCoreGuidelines-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CRAPL_0_1)) {
    INTERESTING("CRAPL-v0-BETA-1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CSLA)) {
    INTERESTING("CSLA-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DCO_1_0)) {
    INTERESTING("DCO-1.0");
  }
  /* 1.0 and 1.1 have the same body; only the 1.0 heading differs */
  else if (INFILE(_LT_DCO_1_1)) {
    INTERESTING("DCO-1.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DEEPSEEK_LA_1_0)) {
    INTERESTING("DeepSeek-License-Agreement-v1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DIFFGRAM_DLV2)) {
    INTERESTING("Diffgram-DLv2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DIVX_OPEN_2_1)) {
    INTERESTING("DivX-Open-License-2.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DO_NO_HARM_0_1)) {
    INTERESTING("Do-No-Harm");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DOUGLAS_YOUNG)) {
    INTERESTING("Douglas-Young-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_DYNARCH_DEVELOPER)) {
    INTERESTING("Dynarch-Developer-Agreement");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ECLIPSE_TCK_1_1)) {
    INTERESTING("Eclipse-TCK-v1.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ECMA_PATENT_COC_0)) {
    INTERESTING("Ecma-Patent-COC");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ECMA_PATENT_COC_1)) {
    INTERESTING("Ecma-Patent-COC-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ECMA_PATENT_COC_2)) {
    INTERESTING("Ecma-Patent-COC-2.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ENHYDRA_1_1)) {
    INTERESTING("Enhydra-1.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ENISA_LEGAL_NOTICE_2025)) {
    INTERESTING("ENISA-Legal-Notice-2025");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ERIC_GLASS)) {
    INTERESTING("Eric-Glass-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ESRI_DEVKIT)) {
    INTERESTING("Esri-Developer-Kit-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_EXCELSIOR_JET_RUNTIME)) {
    INTERESTING("Excelsior-JET-Runtime-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FACEBOOK_NUCLIDE)) {
    INTERESTING("Facebook-Nuclide-Software-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FACEBOOK_PATENT_RIGHTS_2)) {
    INTERESTING("Facebook-Patent-Rights-2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FIRST_EPSS_USAGE)) {
    INTERESTING("FIRST-EPSS-Usage-Agreement");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FISH_AUDIO_RESEARCH_2026_03_)) {
    INTERESTING("Fish-Audio-Research-License-Agreement-2026-03-07");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FRAUNHOFER_ISO_14496_10)) {
    INTERESTING("Fraunhofer-ISO-14496-10-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FTPBEAN)) {
    INTERESTING("FtpBean-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GARETH_MCCAUGHAN)) {
    INTERESTING("Gareth-McCaughan-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GATLING_HIGHCHARTS)) {
    INTERESTING("Gatling-Highcharts-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GEMMA_TOU_2024_04_01)) {
    INTERESTING("Gemma-ToU-2024-04-01");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GEMMA_TOU_2025_03_24)) {
    INTERESTING("Gemma-ToU-2025-03-24");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GENERIC_CLA)) {
    INTERESTING("Generic-CLA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GITHUB_CODEQL_TERMS_2020)) {
    INTERESTING("GitHub-CodeQL-Terms-2020");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GITLEAKS_ACTION_EULA)) {
    INTERESTING("Gitleaks-Action-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GNU_EMACS_GPL_1985)) {
    INTERESTING("GNU-emacs-General-Public-License-1985");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GOOGLE_APIS_TOS_2021)) {
    INTERESTING("Google-APIs-TOS-2021");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GOOGLE_CLA)) {
    INTERESTING("Google-CLA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GOOGLE_CORPORATE_CLA)) {
    INTERESTING("Google-Corporate-CLA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GOOGLE_PATENT_LICENSE_FUCHSI)) {
    INTERESTING("Google-Patent-License-for-Fuchsia");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GOOGLE_PATENT_LICENSE_GOLANG)) {
    INTERESTING("Google-Patent-License-for-Go");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GOOGLE_PATENT_LICENSE)) {
    INTERESTING("Google-Patent-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GOOGLE_TOS_2020)) {
    INTERESTING("Google-TOS-2020");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GRADLE_ENTERPRISE_SLA_2022_1)) {
    INTERESTING("Gradle-Enterprise-SLA-2022-");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GRADLE_TOU_2022_01_13)) {
    INTERESTING("Gradle-Terms-of-Use-2022-01-13");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GSAP_STANDARD_NO_CHARGE_2025)) {
    INTERESTING("Standard-No-Charge-GSAP-License-2025");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GTPL_V2)) {
    INTERESTING("GTPL-v2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HESSLA)) {
    INTERESTING("HESSLA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HFOIL_1_0)) {
    INTERESTING("HFOILv1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HISTORICAL_NTP)) {
    INTERESTING("Historical-Notice-NTP");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HTTPGET)) {
    INTERESTING("httpget-notice-and-disclaimer");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HUGO)) {
    INTERESTING("Hugo-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_IBM_DEVELOPERWORKS_COMMUNITY)) {
    INTERESTING("IBM-developerWorks-Community-Download-Agreement");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_IBM_EMPLOYEE_WRITTEN)) {
    INTERESTING("IBM-Employee-Written-Software-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_IBM_SAMPLE)) {
    INTERESTING("IBM-Sample-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ICOT_FREE)) {
    INTERESTING("ICOT-Free-Software");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_IDT_NOTICE)) {
    INTERESTING("IDT-License-Notice");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_INFINEON_FREE)) {
    INTERESTING("Infineon-Free-Software-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_INSTALLSITE)) {
    INTERESTING("InstallSite-License-Agreement");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_INTEL_SAMPLE_SOURCE_CODE_201)) {
    INTERESTING("Intel-Sample-Source-Code-2015");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_INTEL_SCL)) {
    INTERESTING("Intel-Source-Code-License-Agreement");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_IOZONE)) {
    INTERESTING("IOzone-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ISO_14496_10)) {
    INTERESTING("ISO-14496-10");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ISO_SCHEMATRON_19757_3)) {
    INTERESTING("ISO-IEC-19757-3");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ITC_EULA)) {
    INTERESTING("ITC-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ITU)) {
    INTERESTING("ITU-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ITU_T)) {
    INTERESTING("ITU-T-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_JETBRAINS_PURCHASE_TERMS)) {
    INTERESTING("JetBrains-Purchase-Terms");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_JGRAPH_GENERAL)) {
    INTERESTING("JGraph-General-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_JIDE_SLA)) {
    INTERESTING("JIDE-SLA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_JOINBASE_CELA_2022)) {
    INTERESTING("JoinBase-Community-Edition-License-2022");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_JPEGXR)) {
    INTERESTING("JPEG-XR-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_KEVAN_STANNARD)) {
    INTERESTING("Kevan-Stannard-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_KUMAR_ROBOTICS)) {
    INTERESTING("Kumar-Robotics-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LARABIE)) {
    INTERESTING("Larabie-Fonts-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LATTICE_OSL_2017)) {
    INTERESTING("Lattice-Open-Source-License-2017");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LCS_TELEGRAPHICS)) {
    INTERESTING("LCS-Telegraphics-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LIBRATO_EXCEPTION)) {
    INTERESTING("Librato-Open-License-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LIFERAY_EE)) {
    INTERESTING("Liferay-Portal-EE-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LIFERAY_MARKETPLACE_TOS)) {
    INTERESTING("Liferay-Marketplace-TOS");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LINUX_DEVICE_DRIVERS)) {
    INTERESTING("Linux-Device-Drivers");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LIVEKIT_MODEL_2024)) {
    INTERESTING("LiveKit-Model-License-Agreement-2024");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LLAMA_2_LICENSE_2023)) {
    INTERESTING("Llama-2-Community-License-Agreement-2023");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LLAMA_3_1_LICENSE_2024)) {
    INTERESTING("Llama-3.1-Community-License-Agreement-2024");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LLAMA_3_2_LICENSE_2024)) {
    INTERESTING("Llama-3.2-Community-License-Agreement-2024");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LLAMA_3_3_LICENSE_2024)) {
    INTERESTING("Llama-3.3-Community-License-Agreement-2024");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LLAMA_4_CLA_2025)) {
    INTERESTING("Llama-4-Community-License-Agreement-2025");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LLAMA_4_LICENSE_2025)) {
    INTERESTING("Llama-4-Acceptable-Use-Policy-2025");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MAPBOX_TOS_2021)) {
    INTERESTING("Mapbox-TOS-2021");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MAPBOX_TOS_2024)) {
    INTERESTING("Mapbox-TOS-2024");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MARVELL_FIRMWARE)) {
    INTERESTING("Marvell-Firmware-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MATT_GALLAGHER_ATTRIBUTION)) {
    INTERESTING("Matt-Gallagher-Attribution-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MCAFEE_TOU)) {
    INTERESTING("McAfee-Free-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MEDIATEK_NO_WARRANTY)) {
    INTERESTING("MediaTek-No-Warranty-Clause");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MEDIATEK_PROPRIETARY_2005)) {
    INTERESTING("Mediatek-Proprietary-License-2005");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MEDIATEK_PROPRIETARY_2010)) {
    INTERESTING("Mediatek-Proprietary-License-2010");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MEDIATEK_PROPRIETARY_2016)) {
    INTERESTING("Mediatek-Proprietary-License-2016");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MELANGE)) {
    INTERESTING("Melange-Public-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MICROCHIP_ENC28J60_2009)) {
    INTERESTING("Microchip-ENC28J60-License-2009");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MICROCHIP_LINUX_FIRMWARE)) {
    INTERESTING("Microchip-Linux-Firmware-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MICROCHIP_PK2CMD_2009)) {
    INTERESTING("Microchip-pk2cmd-License-2009");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MICROSOFT_ENTERPRISE_LIBRARY)) {
    INTERESTING("MS-Enterprise-Library-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MINIMAX_MODEL_M2_5)) {
    INTERESTING("MiniMax-Model-License-M2.5");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MIT_NAGY)) {
    INTERESTING("MIT-Nagy-Variant");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MODERNE_SALA_2024)) {
    INTERESTING("Moderne-Source-Available-License-2024");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MOE_SPEECH)) {
    INTERESTING("MoeSpeech-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MOV_AI_1_0)) {
    INTERESTING("Mov.AI-License-version-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MOXA_LINUX_FIRMWARE)) {
    INTERESTING("Moxa-Linux-Firmware-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MPEG_7)) {
    INTERESTING("MPEG-7-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MPEG_ISO)) {
    INTERESTING("MPEG-2-NBC-MPEG-4-Audio-ISO");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_ASP_NET_AJAX_SUPPLEMENTAL)) {
    INTERESTING("MS-Supplemental-License-ASP.NET-2.0-AJAX-EXT");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_AZURE_RTOS)) {
    INTERESTING("MS-Azure-RTOS");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_AZURE_RTOS_2023_05)) {
    INTERESTING("MS-Azure-RTOS-2023-05");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_CONTAINER_EULA)) {
    INTERESTING("Microsoft-Container-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_DIRECT3D_D3D120N7_1_1_0)) {
    INTERESTING("MS-Direct3D-D3D12On7-1.1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_DXSDK_D3DX_9_29_952_3)) {
    INTERESTING("MS-DXSDK.D3DX-9.29.952.3");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_ENTITY_FRAMEWORK_5)) {
    INTERESTING("MS-Entity-Framework-5-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_IIS_CONTAINER_IMAGES_EULA)) {
    INTERESTING("MS-IIS-Container-Images-EULA-2020");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MSJ_SAMPLE_CODE)) {
    INTERESTING("MS-Systems-Journal-Sample-Code-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_LIMITED_COMMUNITY)) {
    INTERESTING("MS-Limited-Community-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_NET_LIBRARY_2019_06)) {
    INTERESTING("MS-.NET-Library-License-2019-06");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_OFFICE_SYSTEM_PROGRAMS_EU)) {
    INTERESTING("MS-Office-System-Programs-Software-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_OPUS_PATENT_2012)) {
    INTERESTING("MS-Opus-Patent-Terms-2012");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_PATENT_PROMISE)) {
    INTERESTING("MS-Patent-Promise-for-.NET");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_PATENT_PROMISE_MONO)) {
    INTERESTING("Microsoft-Patent-Promise-for-Mono");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_PYTHON_VSCODE_PYLANCE_202)) {
    INTERESTING("MS-Pylance-Extension-for-VSCode-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MS_SSPL)) {
    INTERESTING("MS-SS-PL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MSTAR_2007)) {
    INTERESTING("MStar-Proprietary-License-2007");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MSTAR_2012)) {
    INTERESTING("MStar-Proprietary-License-2012");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MTX_LICENSING_STATEMENT)) {
    INTERESTING("MicroType-Express-MTX");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MUT_LICENSE)) {
    INTERESTING("muT-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MYSQL_LINKING_EXCEPTION_2018)) {
    INTERESTING("MySQL-linking-exception-2018");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NAUGHTER)) {
    INTERESTING("Naughter-Software-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NEMOTRON_OPEN_MODEL_2025_12_)) {
    INTERESTING("NVIDIA-Nemotron-Open-Model-2025-12-15");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NETCOMPONENTS)) {
    INTERESTING("NetComponents-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NETDATA_NCUL1)) {
    INTERESTING("Netdata-Cloud-UI-NCUL1-v1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NETRONOME_FIRMWARE)) {
    INTERESTING("Netronome-Firmware-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NEW_RELIC)) {
    INTERESTING("New-Relic-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NON_VIOLENT_4_0)) {
    INTERESTING("NVPL-4.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NON_VIOLENT_7_0) && NOT_INFILE(_LT_NON_VIOLENT_4_0) &&
      NOT_INFILE(_LT_NON_VIOLENT_6_0)) {
    INTERESTING("NVPL-7.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NTLM)) {
    INTERESTING("NTLM-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NVIDIA_APEX_SDK_EULA_2011)) {
    INTERESTING("NVIDIA-APEX-SDK-EULA-2011");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NVIDIA_MODEL_TRAINING_2025)) {
    INTERESTING("NVIDIA-Data-Agreement-for-Model-Training-2025");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NVIDIA_OPEN_MODEL_2025_04_28)) {
    INTERESTING("NVIDIA-Open-Model-License-Agreement-2025-04-28");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NXP_FIRMWARE_PATENT)) {
    INTERESTING("NXP-Firmware-with-Patent-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NXP_MC_FIRMWARE)) {
    INTERESTING("NXP-MC-Firmware-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NXP_WARRANTY_DISCLAIMER)) {
    INTERESTING("NXP-Warranty-Disclaimer");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NYSL_0_9982)) {
    INTERESTING("NYSL-0.9982");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ODIN_2000)) {
    INTERESTING("Odin-Software-License-2000");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ODMG)) {
    INTERESTING("ODMG-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OGL_1_0A)) {
    INTERESTING("OGL-1.0a");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OKNOSOFT_2021)) {
    INTERESTING("Oknosoft-License-2021");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ON2_PATENT)) {
    INTERESTING("On2-VP3-Codec-Software-Patent-grant");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPENAI_TOU_20241211)) {
    INTERESTING("OpenAI-Terms-of-Use-20241211");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPENATOM_MODEL_1_0)) {
    INTERESTING("OpenAtom-Model-License-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPENVPN_AS_EULA)) {
    INTERESTING("OpenVPN-AS-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPEN_WEIGHTS_PERMISSIVE_1_0_)) {
    INTERESTING("Open-Weights-Permissive-License-v1.0.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPERA_EULA_2018)) {
    INTERESTING("Opera-EULA-2018");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPERA_EULA_EEA_2018)) {
    INTERESTING("Opera-EULA-EEA-2018");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPNL_1_0)) {
    INTERESTING("OPNL-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPNL_2_0)) {
    INTERESTING("OPNL-2.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ORACLE_ENTITLEMENT_05_15)) {
    INTERESTING("Oracle-Entitlement-5-plus-15");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ORACLE_GFTC_2023_06_12)) {
    INTERESTING("Oracle-GFTC-2023-06-12");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ORACLE_NFTC_2021)) {
    INTERESTING("Oracle-NFTC-2021");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ORACLE_OTN_JAVASE_2019)) {
    INTERESTING("OTN-for-Oracle-Java-SE-2019");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ORACLE_SQL_DEVELOPER)) {
    INTERESTING("Oracle-SQL-Developer-License-Terms");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OREILLY_NOTICE)) {
    INTERESTING("OReilly-Code-Sample-Notice");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OSGI_SPEC_2_0)) {
    INTERESTING("OSGi-Specification-License-2.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OS_MAINTENANCE_FEE_EULA)) {
    INTERESTING("Open-Source-Maintenance-Fee-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OTN_DEV_DIST_2016)) {
    INTERESTING("OTN-License-2016");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OTNLA_2016_11_30)) {
    INTERESTING("OTNLA-2016-11-30");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OWFA_1_0_2023_05)) {
    INTERESTING("OWFa-1.0-Patent-and-Copyright-Grants-2023-05");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OWFA_1_0)) {
    INTERESTING("OWFa-1.0-Patent-and-Copyright-Grants");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OWFA_1_0_PATENT_ONLY)) {
    INTERESTING("OWFa-1.0-Patent-Only");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OWF_CLA_1_0_COPYRIGHT)) {
    INTERESTING("OWF-CLA-1.0-Copyright");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OWF_CLA_1_0_COPYRIGHT_PATENT)) {
    INTERESTING("OWF-CLA-1.0-Copyright-and-Patent");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OXYGEN_XML_WEBHELP_EULA)) {
    INTERESTING("Oxygen-XML-WebHelp-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PAOLO_MESSINA_2000)) {
    INTERESTING("Paolo-Messina-2000");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PAYPAL_SDK_2013_2016)) {
    INTERESTING("PayPal-SDK-License-2013-2016");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PDF_CREATOR_PILOT)) {
    INTERESTING("PDF-Creator-Pilot-License-Agreement");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PD_PROGRAMMING)) {
    INTERESTING("PDProgramming-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PHASER_CCP4)) {
    INTERESTING("Phaser-Commercial-EULA-CCP4");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PHASER_PHENIX)) {
    INTERESTING("Phaser-Commercial-EULA-Phenix");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PHILIPPE_DE_MUYTER)) {
    INTERESTING("Philippe-De-Muyter-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PLANET_SOURCE_CODE)) {
    INTERESTING("Planet-Source-Code-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PLASTIMATCH_1_0)) {
    INTERESTING("Plastimatch-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PML_2020)) {
    INTERESTING("Amazon-PML-2020");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PNGSUITE)) {
    INTERESTING("PngSuite-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_POWERVR_TOOLS_SOFTWARE_EULA)) {
    INTERESTING("PowerVR-Tools-Software-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PROPRIETARY_LICENSE)) {
    INTERESTING("Proprietary-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PSION_S3AEMUL)) {
    INTERESTING("Psion-User-LIcence-for-S3AEMUL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PSION_SIEMUL)) {
    INTERESTING("Psion-User-LIcence-for-SiEMUL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PSION_WRKAEMUL)) {
    INTERESTING("Psion-User-LIcence-for-WrkAEmul");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_PSYTEC_FREESOFT)) {
    INTERESTING("Psytec-Free-Software-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_QAPLUG)) {
    INTERESTING("QAPlug-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_QCA_LINUX_FIRMWARE)) {
    INTERESTING("QCA-Linux-Firmware-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_QCA_TECHNOLOGY)) {
    INTERESTING("QCA-Technology-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_QTI_LINUX_FIRMWARE)) {
    INTERESTING("QTI-Linux-Firmware");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_QUALCOMM_ISO)) {
    INTERESTING("Qualcomm-ISO-IEC-MPEG-B-DASH");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_QUICKNET_DOCUMENT_1999)) {
    INTERESTING("Quicknet-Document-License-1999");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_QWEN_2024)) {
    INTERESTING("Qwen-License-Agreement-2024");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RACKSPACE)) {
    INTERESTING("Rackspace-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_REDIS_SOURCE_AVAILABLE_1_0)) {
    INTERESTING("Redis-Source-Available-License-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RESPONSIBLE_AI_SOURCE_1_0)) {
    INTERESTING("RAIL-S-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RESPONSIBLE_AI_SOURCE_1_1)) {
    INTERESTING("RAIL-S-1.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RAIL_A)) {
    INTERESTING("RAIL-A");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RETYPE_3_7_0)) {
    INTERESTING("Retype-Software-License-Agreement-v3.7.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RICHARD_BLACK)) {
    INTERESTING("Richard-Black-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ROOT_CERT_3_0)) {
    INTERESTING("Root-Certificate-License-Agreement-v3.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RSA_DEMO)) {
    INTERESTING("RSA-Demo-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RUBYENCODER_COMMERCIAL)) {
    INTERESTING("RubyEncoder-Commercial-Licence");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RUBYENCODER_LOADER)) {
    INTERESTING("RubyEncoder-Loader-Licence");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SAFECOPY_EULA)) {
    INTERESTING("SafeCopy-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SALESFORCESANS_FONT)) {
    INTERESTING("SalesforceSans-Font-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SAM_2025_11_19)) {
    INTERESTING("SAM-License-2025-11-19");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SANDEEP)) {
    INTERESTING("Sandeep-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SCANLOGD_LICENSE)) {
    INTERESTING("scanlogd-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SCOLA_EN)) {
    INTERESTING("Statistics-Canada-Open-Licence-Agreement");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SCRIPT_NIKHILK)) {
    INTERESTING("ScriptSharp-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SEMGREP_REGISTRY)) {
    INTERESTING("Semgrep-Registry-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SEMGREP_RULES_1_0)) {
    INTERESTING("Semgrep-Rules-License-v.1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SERVICE_COMP_ARCH)) {
    INTERESTING("Service-Component-Architecture-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SGI_CID_1_0)) {
    INTERESTING("SGI-CID-Font-Code-Public-License-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SLINT_COMMERCIAL_2_0)) {
    INTERESTING("Slint-Commercial-License-2.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SMARTLABS_FREEWARE)) {
    INTERESTING("SmartLabs-Freeware-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SOCKETXX_2003)) {
    INTERESTING("Socketxx-License-2003");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SOFTFLOAT_2C)) {
    INTERESTING("SoftFloat-Legal-Notice-2c");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SPARK_JIVE)) {
    INTERESTING("Spark-Jive-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SPLUNK_3PP_EULA)) {
    INTERESTING("Splunk-EULA-for-Third-Party-Content");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SQUARE_CLA)) {
    INTERESTING("Square-CLA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_STABILITY_AI_COMMUNITY_2024)) {
    INTERESTING("Stability-AI-Community-License-Agreement-2024");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_STMICROELECTRONICS_LINUX_FIR)) {
    INTERESTING("STMicroelectronics-Linux-Firmware-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SUN_BCL_JAVA_SERVLET_IMP_2_1)) {
    INTERESTING("Sun-BCL-Java-Servlet-Implementation-2.1.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SUN_BSD_EXTRA)) {
    INTERESTING("Sun-BSD-Style-with-Additional-Restrictions");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SUN_CC_PP_1_0)) {
    INTERESTING("Sun-CC-PP-Processing-License-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SUN_EJB_SPEC_3_0)) {
    INTERESTING("Sun-EJB-Specification-3.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SUN_GLASSFISH)) {
    INTERESTING("Sun-GlassFish-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SUN_JAVAMAIL)) {
    INTERESTING("Sun-JavaMail");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SUN_JAVA_TRANSACTION_API)) {
    INTERESTING("Sun-Java-Transaction-API-License");
  }
  cleanLicenceBuffer();
  /* A 2006 Sun copyright line alone is not enough */
  if (INFILE(_LT_SUN_JSR_SPEC_04_2006) && INFILE(_LT_SUN_SPEC_COMPLIANT_GRANT)) {
    INTERESTING("Sun-JSR-Specification-04-2006");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SUN_JTA_SPEC_1_0_1B)) {
    INTERESTING("Sun-JTA-Specification-License-1.0.1B");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SUN_NO_HIGH_RISK_ACTIVITIES)) {
    INTERESTING("Sun-No-High-Risk-Activities-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SYNOPSYS_ATTRIBUTION)) {
    INTERESTING("Synopsys-Attribution-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TALIGENT_JDK)) {
    INTERESTING("Taligent-JDK-Proprietary-Notice");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TANUKI_MAINTENANCE)) {
    INTERESTING("Tanuki-Maintenance-Addendum-1.3");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TENCENT_HUNYUAN_IMAGE_3_0_CL)) {
    INTERESTING("Tencent-Hunyuan-Image-3.0-CLA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_T_ENGINE_PUBLIC)) {
    INTERESTING("T-Engine-Public-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TI_BROADBAND_APPS)) {
    INTERESTING("TI-Broadband-Applications-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_T_LICENSE_1_0)) {
    INTERESTING("T-License-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_T_LICENSE_2_0)) {
    INTERESTING("T-License-2.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_T_LICENSE_2_1)) {
    INTERESTING("T-License-2.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_T_LICENSE_2_2)) {
    INTERESTING("T-License-2.2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_T_LICENSE_AMP_T_KERNEL)) {
    INTERESTING("T-License-for-AMP-T-Kernel");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_T_LICENSE_AMP_TKSE)) {
    INTERESTING("T-License-for-AMP-TKSE");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_T_LICENSE_SMP_T_KERNEL)) {
    INTERESTING("T-License-for-SMP-T-Kernel");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_T_LICENSE_SMP_TKSE)) {
    INTERESTING("T-License-for-SMP-TKSE");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_T_LICENSE_TKSE)) {
    INTERESTING("T-License-for-TKSE");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TONGYI_QIANWEN_2023)) {
    INTERESTING("Tongyi-Qianwen-License-Agreement-2023");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TOPPERS_EDUCATIONAL)) {
    INTERESTING("TOPPERS-Educational");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TOPPERS_LICENSE)) {
    INTERESTING("TOPPERS-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TRCA_ODL_1_0)) {
    INTERESTING("TRCA-Open-Data-Licence-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TREEVIEW_DEVELOPER)) {
    INTERESTING("TreeView-Developer-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TREEVIEW_DISTRIBUTOR)) {
    INTERESTING("TreeView-Distributor-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TRENDMICRO_CL_1_0)) {
    INTERESTING("Trend-Micro-Community-License-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TRUSTONIC_PROPRIETARY_2013)) {
    INTERESTING("Trustonic-Proprietary-License-2013");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TXL_10_5)) {
    INTERESTING("TXL-10.5-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CCAI_CLAUSE)) {
    INTERESTING("CCAI-clause");
  }
  cleanLicenceBuffer();
  /* FatFs uses this same wording */
  if (INFILE(_LT_UGUI) && NOT_INFILE(_LT_FATFS)) {
    INTERESTING("UGUI-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_UNLIMITED_BINARY_USE_EXCEPTI)) {
    INTERESTING("Unlimited-Binary-Use-Exception");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_UNPUBLISHED_SOURCE)) {
    INTERESTING("Unpublished-Source-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_US_GOVT_GEOTRANFORM)) {
    INTERESTING("US-Government-GeoTransform");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_USROBOTICS_PERMISSIVE)) {
    INTERESTING("USRobotics-Permissive-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_UTAH_CSL)) {
    INTERESTING("Utah-CSL-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_VCALENDAR)) {
    INTERESTING("VCalendar-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_VERISIGN)) {
    INTERESTING("VeriSign-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_VICOMSOFT_SOFTWARE)) {
    INTERESTING("Vicomsoft-Software-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_VISUAL_NUMERICS)) {
    INTERESTING("Visual-Numerics-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_VITA_NUOVA_LIBERAL)) {
    INTERESTING("Vita-Nuova-Liberal-Source-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_VITESSE_PROP)) {
    INTERESTING("Vitesse-Proprietary-Notice");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_VPL_1_1)) {
    INTERESTING("VPL-1.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_VPL_1_2)) {
    INTERESTING("VPL-1.2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_VS10X_CODE_MAP)) {
    INTERESTING("VS10x-Code-Map");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_W3C_COMMUNITY_CLA)) {
    INTERESTING("W3C-Community-CLA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_W3C_COMMUNITY_FINAL_SPEC)) {
    INTERESTING("W3C-Community-Final-Specification-Agreement");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_WINCE_50_SHARED_SOURCE)) {
    INTERESTING("MS-Windows-CE-5.0-Shared-Source-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_WINIDEA_SDK_2025)) {
    INTERESTING("winIDEA-SDK-2025");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_XMOS_COMMERCIAL_2017)) {
    INTERESTING("XMOS-Commercial-2017");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ZAPATEC_CALENDAR)) {
    INTERESTING("Zapatec-Calendar-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ZEUSBENCH)) {
    INTERESTING("ZeusBench-notice");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ZIPLIST5_GEOCODE_DUPLICATION)) {
    INTERESTING("ZIPList5-Geocode-Duplication-Addendum");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ZVENO_RESEARCH)) {
    INTERESTING("Zveno-Research-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_EJ_TECHNOLOGIES_EULA)) {
    INTERESTING("ej-technologies-EULA");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_HUGO_LICENSE) && NOT_INFILE(_LT_HUGO)) {
    INTERESTING("Hugo-License");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_MOVAI_1_0)) {
    INTERESTING("Mov.AI-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SBIA_B)) {
    INTERESTING("SBIA-B");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_YANDEXGPT_2025)) {
    INTERESTING("YandexGPT-5-Lite-8B-2025");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ACTIVESTATE_COMMUNITY)) {
    INTERESTING("ActiveState-Community");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CHRIS_STOY)) {
    INTERESTING("Chris-Stoy-Attribution");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GLWTPL)) {
    INTERESTING("GLWTPL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RED_HAT_TRADEMARKS)) {
    INTERESTING("Red-Hat-Trademarks");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_RTOOLS_UTIL)) {
    INTERESTING("RTools-Util");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TGC_SPEC_V2)) {
    INTERESTING("TCG-Spec-License-v2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TIGRA_CALENDAR_32)) {
    INTERESTING("Tigra-Calendar-3.2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TIM_JANIK_2003)) {
    INTERESTING("Tim-Janik-License-2003");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ATMEL_FW_LINUX)) {
    INTERESTING("Atmel-linux-firmware");
  }
  cleanLicenceBuffer();
  cleanLicenceBuffer();
  cleanLicenceBuffer();
  if (INFILE(_LT_KFGQPC_UTHMANIC)) {
    INTERESTING("KFGQPC-Uthmanic-Script-HAFS");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_KICAD_LIB_EXC)) {
    INTERESTING("KiCad-libraries-exception");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_QPL_INRIA_2004)) {
    INTERESTING("QPL-1.0-INRIA-2004-exception");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_BITSTREAM_CHARTER)) {
    INTERESTING("Bitstream-Charter");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_GRAPHICS_GEMS)) {
    INTERESTING("Graphics-Gems");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_KNUTH_CTAN)) {
    INTERESTING("Knuth-CTAN");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LAL_12)) {
    INTERESTING("LAL-1.2");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_LILIQ_P_11)) {
    INTERESTING("LiLiQ-P-1.1");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_NLPL_PROSE)) {
    INTERESTING("NLPL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OSC_10)) {
    INTERESTING("OSC-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SGP4_LIC)) {
    INTERESTING("SGP4");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_SL_LIC)) {
    INTERESTING("SL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_FMT_EXCEPTION)) {
    INTERESTING("fmt-exception");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ADVANCED_CRYPTICS)) {
    INTERESTING("Advanced-Cryptics-Dictionary");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_CFITSIO)) {
    INTERESTING("CFITSIO");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_ELASTIC_20) || INFILE(_TITLE_ELASTIC_20_NAMED)) {
    INTERESTING("Elastic-2.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_OPENMDW_10)) {
    INTERESTING("OpenMDW-1.0");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_TPDL)) {
    INTERESTING("TPDL");
  }
  cleanLicenceBuffer();
  if (INFILE(_LT_WTFNMFPL)) {
    INTERESTING("WTFNMFPL");
  }
  cleanLicenceBuffer();
  /*
   * END of license-footprint checking of known patterns/strings
   ******
   * Plan-B: look for things attorneys generally believe aren't "overly
   * legally-binding" or "uninterestring from a license perspective':
   * ... notable references to commercial, non-commercial, not-for-profit,
   * not-an-open-source-license, etc.
   */
  if (maxInterest != IL_HIGH) {
    if (INFILE(_LT_COMMERCIAL_1)) {
      INTERESTING(lDebug ? "COMM(1)" : "COMMERCIAL");
    }
    else if (INFILE(_LT_COMMERCIAL_2)) {
      INTERESTING(lDebug ? "COMM(2)" : "COMMERCIAL");
    }
    else if (HASTEXT(_LT_COMMERCIAL_3, REG_EXTENDED)) {
      if (HASTEXT(_LT_COMMERCIAL_Intel, REG_EXTENDED)) {
        INTERESTING("Intel.Commercial");
      } else if (HASTEXT(_LT_COMMERCIAL_Broadcom, REG_EXTENDED)) {
        INTERESTING("Broadcom.Commercial");
      } else {
        INTERESTING(lDebug ? "COMM(3)" : "COMMERCIAL");
      }
    }
    else if (INFILE(_LT_COMMERCIAL_4)) {
      if (HASTEXT(_LT_COMMERCIAL_Android_Fraunhofer, 0)) {
        INTERESTING("AndroidFraunhofer.Commercial");
      } else {
        INTERESTING(lDebug ? "COMM(4)" : "COMMERCIAL");
      }
    }
    else if (HASTEXT(_TEXT_BOOK, 0) && INFILE(_LT_BOOKPURCHASE)) {
      INTERESTING(lDebug ? "PurchBook" : "COMMERCIAL");
    }
    else if (INFILE(_LT_COMMERCIAL_5)) {
      INTERESTING(lDebug ? "COMM(5)" : "COMMERCIAL");
    }
    else if (INFILE(_LT_COMMERCIAL_6)) {
      INTERESTING(lDebug ? "COMM(6)" : "COMMERCIAL");
    }
    else if (INFILE(_LT_COMMERCIAL_7)) {
      INTERESTING(lDebug ? "COMM(7)" : "COMMERCIAL");
    }
    if (INFILE(_LT_NONPROFIT_1)) {
      MEDINTEREST(lDebug ? "NonP(1)" : "Non-profit");
    }
    else if (!lmem[_mPYTH_TEXT] && HASTEXT(_TEXT_PROFIT, 0) &&
        INFILE(_PHR_NONPROFIT)) {
      if (!(lmem[_fIETF] + lmem[_fDOC])) {
        MEDINTEREST(lDebug ? "NonP(2)" : "Non-profit");
      }
    }
    if (INFILE(_PHR_NO_SALE)) {
      MEDINTEREST("Not-for-sale");
    }
    if (!lmem[_mALADDIN] && INFILE(_PHR_NOT_OPEN)) {
      MEDINTEREST("NOT-Open-Source");
    }
    if (HASKW(kwbm, _KW_patent) && INFILE(_PHR_PATENT) && NOT_INFILE(_PHR_PATENT_NOT)) {
      MEDINTEREST("Patent-ref");
    }
    if (INFILE(_PHR_RESTRICT_RIGHTS)) {
      if (INFILE(_PHR_USGOVT_RESTRICT)) {
        MEDINTEREST("Govt-restrict");
      }
      else {
        MEDINTEREST("Restricted-rights");
      }
    }
    if (INFILE(_LT_EXPORTS_USA)) {
      MEDINTEREST("US-Export-restrict");
    }
    if (pd < 0) {
      checkPublicDomain(filetext, size, score, kwbm, isML, isPS);
    }
  }
  listClear(&whereList, NO);      /* again, clear "unused" matches */
  cleanLicenceBuffer();
  /*
   * These "minimal-reference possibilities" MUST adhere to a prescribed
   * format: the name to be used MUST be the first of several name to match:
   * "(NAME identifier|NAME license|license NAME)"
   *****
   * Furthermore, licenses should be ordered from the most-specific to the
   * least-specific; e.g., look for LGPL_v3 before looking for LGPL -- the
   * strGrep() calls below ensure reporting only more-specific license
   * versions if found.  For instance, if you order LGPL *before* LGPL_v3
   * we'll get both LGPLv3 and LGPL, which is redundant AND looks stupid.
   */
  if (*licStr == NULL_CHAR && HASKW(kwbm, _KW_license)) {
    for (i = 0, j = _MINlicense_first; i < NMINlicense; i++, j++) {
      if (dbgIdxGrep(j, filetext, lDiags)) {
        cp = strchr(_REGEX(j), ' ');
        if (cp == NULL_STR) {
          Assert(NO, "Bad reference[1] %d", j);
          continue;
        }
        *cp = NULL_CHAR;
        if (!(*licStr) || !strGrep(_REGEX(j)+1, licStr,
            REG_ICASE)) {
          (void) sprintf(name, "%s-possibility",
              _REGEX(j)+1);
          LOWINTEREST(name);
        }
        *cp = ' ';
      }
    }
  }
  listClear(&whereList, NO);      /* again, clear "unused" matches */
  cleanLicenceBuffer();
  if (*licStr == NULL_CHAR && HASTEXT(_TEXT_SOURCE, 0)) {
    for (i = 0, j = _MINsource_first; i < NMINsource; i++, j++) {
      if (dbgIdxGrep(j, filetext, lDiags)) {
        cp = strchr(_REGEX(j), ' ');
        if (cp == NULL_STR) {
          Assert(NO, "Bad reference[2] %d", j);
          continue;
        }
        *cp = NULL_CHAR;
        if (!(*licStr) || !strGrep(_REGEX(j)+1, licStr,
            REG_ICASE)) {
          (void) sprintf(name, "%s-possibility",
              _REGEX(j)+1);
          LOWINTEREST(name);
        }
        *cp = ' ';
      }
    }
  }
  listClear(&whereList, NO);      /* again, clear "unused" matches */
  cleanLicenceBuffer();
  if (*licStr == NULL_CHAR && HASTEXT(_KW_copyright, 0)) {
    for (i = 0, j = _MINcpyrt_first; i < NMINcpyrt; i++, j++) {
      if (dbgIdxGrep(j, filetext, lDiags)) {
        cp = strchr(_REGEX(j), ' ');
        if (cp == NULL_STR) {
          Assert(NO, "Bad reference[2] %d", j);
          continue;
        }
        *cp = NULL_CHAR;
        if (!(*licStr) || !strGrep(_REGEX(j)+1, licStr,
            REG_ICASE)) {
          (void) sprintf(name, "%s-possibility",
              _REGEX(j)+1);
          LOWINTEREST(name);
        }
        *cp = ' ';
      }
    }
  }
  listClear(&whereList, NO);      /* again, clear "unused" matches */
  cleanLicenceBuffer();
  /*
   * NOW look for unclassified licenses, if we haven't found anything yet.
   * And avoid checking .po files -- message catalogues are known to have
   * false-positives.
   *****
   * FIX-ME: if a file contains ONLY a "no warranty" description/clause, it
   * will (currently) get flagged as an UnclassifiedLicense (so the check
   * for no-warranty was moved ABOVE this check in case we can use that info)
   */
  if (maxInterest != IL_HIGH && !lmem[_fDOC]) {
    if (!pd &&
        checkUnclassified(filetext, size, scp->score, isML,
            isPS, nw)) {
      strcpy(name, LS_UNCL);
      if (isPS) {
        strcat(name, "-PS");
      }
      MEDINTEREST(name);
      checkCornerCases(filetext, size, score, kwbm, isML, isPS, nw, YES);
    }
#ifdef  UNKNOWN_CHECK_DEBUG
    else {
      printf("... NOT an Unclassified license, NW %d PD %d\n",
          nw, pd);
    }
#endif  /* UNKNOWN_CHECK_DEBUG */
  }
  /* title-only names; runs late so it cannot displace a fuller match */
  if (NOT_INFILE(_PHR_RPSL_COMPATIBLE_ONLY)
      && NOT_INFILE(_PHR_CC_COMPATIBLE_ONLY)
      && NOT_INFILE(_PHR_EUPL_COMPATIBLE_ONLY)) {
    if (NOT_INFILE(_PHR_APSL_DERIVED)) {
      if (INFILE(_TITLE_APSL12)) {
        INTERESTING(lDebug ? "APSL(title)" : "APSL-1.2");
      }
      else if (INFILE(_TITLE_APSL11)) {
        INTERESTING(lDebug ? "APSL(title)" : "APSL-1.1");
      }
      else if (INFILE(_TITLE_APSL10)) {
        INTERESTING(lDebug ? "APSL(title)" : "APSL-1.0");
      }
    }
    if (INFILE(_TITLE_LUCENT102)) {
      INTERESTING(lDebug ? "LPL(title)" : "LPL-1.02");
    }
    if (INFILE(_TITLE_VOVIDA)) {
      INTERESTING(lDebug ? "VSL(title)" : "VSL-1.0");
    }
    if (INFILE(_TITLE_SMLNJ_NAMED)) {
      INTERESTING(lDebug ? "SMLNJ(title)" : "SMLNJ");
    }
    if (INFILE(_TITLE_SLEEPYCAT_NAMED)) {
      MEDINTEREST(lDebug ? "Sleepycat(title)" : "Sleepycat");
    }
    if (INFILE(_TITLE_CPOL_102)) {
      INTERESTING(lDebug ? "CPOL(title)" : "CPOL-1.02");
    }
    if (INFILE(_TITLE_OCLC20)) {
      INTERESTING(lDebug ? "OCLC(title)" : "OCLC-2.0");
    }
    else if (INFILE(_TITLE_OCLC10)) {
      INTERESTING(lDebug ? "OCLC(title)" : "OCLC-1.0");
    }
    if (INFILE(_TITLE_NASA13)) {
      INTERESTING(lDebug ? "NASA(title)" : "NASA-1.3");
    }
    if (INFILE(_TITLE_ODC_BY_10)) {
      INTERESTING(lDebug ? "ODC(title)" : "ODC-By-1.0");
    }
    if (INFILE(_TITLE_BUSL_11)) {
      INTERESTING(lDebug ? "BUSL(title)" : "BUSL-1.1");
    }
    if (INFILE(_TITLE_NAIST_2003)) {
      INTERESTING(lDebug ? "NAIST(title)" : "NAIST-2003");
    }
    if (INFILE(_TITLE_ETALAB_20)) {
      INTERESTING(lDebug ? "Etalab(title)" : "etalab-2.0");
    }
    if (INFILE(_TITLE_SIMPL_20)) {
      INTERESTING(lDebug ? "SimPL(title)" : "SimPL-2.0");
    }
    /* the ECL block sets _mMIT */
    if (!lmem[_mMIT] && INFILE(_TITLE_ECL_20)) {
      INTERESTING(lDebug ? "ECL(title)" : "ECL-2.0");
    }
    else if (!lmem[_mMIT] && INFILE(_TITLE_ECL_10)) {
      INTERESTING(lDebug ? "ECL(title)" : "ECL-1.0");
    }
    if (INFILE(_TITLE_FREEBSD_DOC)) {
      INTERESTING(lDebug ? "FreeBSD-DOC(title)" : "FreeBSD-DOC");
    }
    if (INFILE(_TITLE_BITSTREAM_VERA)) {
      INTERESTING(lDebug ? "Bitstream(title)" : "Bitstream-Vera");
    }
    if (INFILE(_TITLE_C_UDA_10)) {
      INTERESTING(lDebug ? "C-UDA(title)" : "C-UDA-1.0");
    }
    if (INFILE(_TITLE_SAX_PD_NAMED)) {
      INTERESTING(lDebug ? "SAX(title)" : "SAX-PD");
    }
    if (INFILE(_TITLE_OGDL_TAIWAN_10)) {
      INTERESTING(lDebug ? "OGDL(title)" : "OGDL-Taiwan-1.0");
    }
    if (INFILE(_TITLE_GD) || INFILE(_LT_GD_PERMISSION)) {
      INTERESTING(lDebug ? "GD(title)" : "GD");
    }
    if (INFILE(_TITLE_CDL_10)) {
      INTERESTING(lDebug ? "CDL(title)" : "CDL-1.0");
    }
    if (INFILE(_PHR_LIBPNG_SAME) && NOT_INFILE(_TITLE_ZLIB_LIBPNG)) {
      INTERESTING(lDebug ? "Libpng(same)" : LIBPNG_NAME());
    }
    /* the Entessa branch sits inside the BSD chain */
    if (maxInterest != IL_HIGH && INFILE(_TITLE_ENTESSA)) {
      INTERESTING(lDebug ? "Entessa(title)" : "Entessa");
    }
    if (INFILE(_TITLE_INTERBASE)) {
      INTERESTING(lDebug ? "Interbase(title)" : "Interbase-1.0");
    }
    /* all of these have a body-text path that already reports them */
    if (maxInterest != IL_HIGH) {
      if (INFILE(_TITLE_NLOD_20)) {
        INTERESTING(lDebug ? "NLOD(title)" : "NLOD-2.0");
      }
      else if (INFILE(_TITLE_NLOD_10)) {
        INTERESTING(lDebug ? "NLOD(title)" : "NLOD-1.0");
      }
      if (INFILE(_TITLE_LPL_10)) {
        INTERESTING(lDebug ? "LPL(title)" : "LPL-1.0");
      }
      if (INFILE(_TITLE_WATCOM_10)) {
        INTERESTING(lDebug ? "Watcom(title)" : "Watcom-1.0");
      }
      if (INFILE(_TITLE_RPSL_10)) {
        INTERESTING(lDebug ? "RPSL(title)" : "RPSL-1.0");
      }
      if (INFILE(_TITLE_PCRE_NAMED)) {
        INTERESTING(lDebug ? "PCRE(title)" : "PCRE");
      }
      if (INFILE(_TITLE_AFL)) {
        cp = AFLVERS();
        INTERESTING(lDebug ? "AFL(title)" : cp);
      }
      if (INFILE(_TITLE_BITTORRENT_11)) {
        INTERESTING(lDebug ? "BitTorrent(title)" : "BitTorrent-1.1");
      }
      if (INFILE(_TITLE_OCCT_EXC_10)) {
        INTERESTING(lDebug ? "OCCT(title)" : "OCCT-exception-1.0");
      }
      if (INFILE(_TITLE_AUTOCONF_EXC_30)) {
        INTERESTING(lDebug ? "Autoconf(title)" : "Autoconf-exception-3.0");
      }
      if (INFILE(_TITLE_UNIFOSS_EXC_10)) {
        INTERESTING(lDebug ? "UniFOSS(title)" : "Universal-FOSS-exception-1.0");
      }
      if (INFILE(_TITLE_CATOSL_11)) {
        INTERESTING(lDebug ? "CATOSL(title)" : "CATOSL-1.1");
      }
      if (INFILE(_TITLE_FRAMEWORX_10)) {
        INTERESTING(lDebug ? "Frameworx(title)" : "Frameworx-1.0");
      }
      if (INFILE(_TITLE_EFL_10)) {
        INTERESTING(lDebug ? "EFL(title)" : "EFL-1.0");
      }
    }
    /* the v1.1 text carries a v1.0 notice template in Exhibit A */
    if (INFILE(_TITLE_BITTORRENT_10)
        && NOT_INFILE(_TITLE_BITTORRENT_11)) {
      INTERESTING(lDebug ? "BitTorrent(title)" : "BitTorrent-1.0");
    }
    if (INFILE(_TITLE_BLUEOAK_100)) {
      INTERESTING(lDebug ? "BlueOak(title)" : "BlueOak-1.0.0");
    }
    if (INFILE(_TITLE_ADOBE_GLYPH)) {
      INTERESTING(lDebug ? "AdobeGlyph(title)" : "Adobe-Glyph");
    }
    if (INFILE(_TITLE_ADSL)) {
      INTERESTING(lDebug ? "ADSL(title)" : "ADSL");
    }
    if (INFILE(_TITLE_APAFML)) {
      INTERESTING(lDebug ? "APAFML(title)" : "APAFML");
    }
    if (INFILE(_TITLE_CNRI_JYTHON)) {
      INTERESTING(lDebug ? "CNRI-Jython(title)" : "CNRI-Jython");
    }
    if (INFILE(_TITLE_OSET_PL_21)) {
      INTERESTING(lDebug ? "OSET(title)" : "OSET-PL-2.1");
    }
    if (INFILE(_TITLE_NBPL_10)) {
      INTERESTING(lDebug ? "NBPL(title)" : "NBPL-1.0");
    }
    /* accents do not survive doctoring;
       "reciprocite forte" contains "reciprocite" */
    if (HASTEXT(_TITLE_LILIQ_RPLUS_11, REG_EXTENDED)) {
      INTERESTING(lDebug ? "LiLiQ(title)" : "LiLiQ-Rplus-1.1");
    }
    else if (HASTEXT(_TITLE_LILIQ_R_11, REG_EXTENDED)) {
      INTERESTING(lDebug ? "LiLiQ(title)" : "LiLiQ-R-1.1");
    }
    else if (HASTEXT(_TITLE_LILIQ_P_11, REG_EXTENDED)) {
      INTERESTING(lDebug ? "LiLiQ(title)" : "LiLiQ-P-1.1");
    }
    if (INFILE(_TITLE_NTP_0)) {
      INTERESTING(lDebug ? "NTP-0(title)" : "NTP-0");
    }
    if (INFILE(_TITLE_SPENCER_86)) {
      INTERESTING(lDebug ? "Spencer(title)" : "Spencer-86");
    }
    if (INFILE(_TITLE_SHL_051)) {
      INTERESTING(lDebug ? "SHL(title)" : "SHL-0.51");
    }
    else if (INFILE(_TITLE_SHL_05)) {
      INTERESTING(lDebug ? "SHL(title)" : "SHL-0.5");
    }
    if (INFILE(_TITLE_RPL_11)) {
      INTERESTING(lDebug ? "RPL(title)" : "RPL-1.1");
    }
    if (INFILE(_TITLE_OUDA_10)) {
      INTERESTING(lDebug ? "O-UDA(title)" : "O-UDA-1.0");
    }
    if (INFILE(_TITLE_TORQUE_11)) {
      INTERESTING(lDebug ? "TORQUE(title)" : "TORQUE-1.1");
    }
    if (INFILE(_TITLE_ZEND_20)) {
      INTERESTING(lDebug ? "Zend(title)" : "Zend-2.0");
    }
    /* Python-2.0 also starts with the PSF agreement */
    if (INFILE(_TITLE_PSF_20) && NOT_INFILE(_TITLE_PYTHON_20_1) && NOT_INFILE(_TITLE_PYTHON_20_2)) {
      INTERESTING(lDebug ? "PSF(title)" : "PSF-2.0");
    }
    if (INFILE(_TITLE_UBOOT_EXC_20)) {
      INTERESTING(lDebug ? "U-Boot(title)" : "u-boot-exception-2.0");
    }
    if (INFILE(_TITLE_QWT_EXC_10)) {
      INTERESTING(lDebug ? "Qwt(title)" : "Qwt-exception-1.0");
    }
    if (INFILE(_TITLE_SYSCALL_NOTE)) {
      INTERESTING(lDebug ? "Syscall(title)" : "Linux-syscall-note");
    }
    if (INFILE(_TITLE_389_EXC)) {
      INTERESTING(lDebug ? "389(title)" : "389-exception");
    }
    if (INFILE(_TITLE_BISON_EXC)) {
      INTERESTING(lDebug ? "Bison(title)" : "Bison-exception-2.2");
    }
    if (INFILE(_TITLE_LLVM_EXC)) {
      INTERESTING(lDebug ? "LLVM(title)" : "LLVM-exception");
    }
    if (INFILE(_TITLE_LIBTOOL_EXC)) {
      INTERESTING(lDebug ? "Libtool(title)" : "Libtool-exception");
    }
    if (INFILE(_TITLE_SWIFT_EXC)) {
      INTERESTING(lDebug ? "Swift(title)" : "Swift-exception");
    }
    if (INFILE(_TITLE_DIGIRULE_EXC)) {
      INTERESTING(lDebug ? "DigiRule(title)" : "DigiRule-FOSS-exception");
    }
    if (INFILE(_TITLE_MIF_EXC)) {
      INTERESTING(lDebug ? "mif(title)" : "mif-exception");
    }
    if (INFILE(_TITLE_WXWIN_EXC_31)) {
      INTERESTING(lDebug ? "WxWin(title)" : "WxWindows-exception-3.1");
    }
    if (INFILE(_TITLE_BOOTLOADER_EXC)) {
      INTERESTING(lDebug ? "Bootloader(title)" : "Bootloader-exception");
    }
    if (INFILE(_TITLE_PSPDF_FONT_EXC)) {
      INTERESTING(lDebug ? "PSPDF(title)" : "PS-or-PDF-font-exception-20170817");
    }
    if (INFILE(_TITLE_ERLPL_11)) {
      INTERESTING(lDebug ? "ErlPL(title)" : "ErlPL-1.1");
    }
    if (INFILE(_TITLE_CONDOR_11)) {
      INTERESTING(lDebug ? "Condor(title)" : "Condor-1.1");
    }
    if (INFILE(_TITLE_CURL_NAMED)) {
      INTERESTING(lDebug ? "curl(title)" : "curl");
    }
    if (INFILE(_TITLE_SPENCER_94)) {
      INTERESTING(lDebug ? "Spencer(title)" : "Spencer-94");
    }
    if (INFILE(_TITLE_IMATIX)) {
      INTERESTING(lDebug ? "iMatix(title)" : "iMatix");
    }
    if (INFILE(_TITLE_TAPR_OHL_10)) {
      INTERESTING(lDebug ? "TAPR(title)" : "TAPR-OHL-1.0");
    }
    if (INFILE(_TITLE_OGC_10)) {
      INTERESTING(lDebug ? "OGC(title)" : "OGC-1.0");
    }
    if (INFILE(_TITLE_DRL_10)) {
      INTERESTING(lDebug ? "DRL(title)" : "DRL-1.0");
    }
    if (INFILE(_TITLE_CSL_10)) {
      INTERESTING(lDebug ? "CSL(title)" : "Community-Spec-1.0");
    }
    if (INFILE(_TITLE_APL_10)) {
      INTERESTING(lDebug ? "APL(title)" : "APL-1.0");
    }
    if (INFILE(_TITLE_UCL_10)) {
      INTERESTING(lDebug ? "UCL(title)" : "UCL-1.0");
    }
    if (INFILE(_TITLE_TUB_20)) {
      INTERESTING(lDebug ? "TUB(title)" : "TU-Berlin-2.0");
    }
    else if (INFILE(_TITLE_TUB_10)) {
      INTERESTING(lDebug ? "TUB(title)" : "TU-Berlin-1.0");
    }
    if (INFILE(_TITLE_PARITY_600)) {
      INTERESTING(lDebug ? "Parity(title)" : "Parity-6.0.0");
    }
    if (INFILE(_TITLE_JSON_NAMED)) {
      INTERESTING(lDebug ? "JSON(title)" : "JSON");
    }
    if (INFILE(_TITLE_JASPER_NAMED)) {
      INTERESTING(lDebug ? "JasPer(title)" : "JasPer-2.0");
    }
    if (INFILE(_TITLE_POLYFORM_SB_100)) {
      INTERESTING(lDebug ? "PolyForm(title)" : "PolyForm-Small-Business-1.0.0");
    }
    if (INFILE(_TITLE_POLYFORM_NC_100)) {
      INTERESTING(lDebug ? "PolyForm(title)" : "PolyForm-Noncommercial-1.0.0");
    }
    if (INFILE(_TITLE_PARITY_700)) {
      INTERESTING(lDebug ? "Parity(title)" : "Parity-7.0.0");
    }
    if (INFILE(_PHR_USGOVT_WORK)) {
      MEDINTEREST(lDebug ? "Govt-Wk(title)" : "Govt-work");
    }
    if (INFILE(_TITLE_OPENPUBL10)) {
      INTERESTING(lDebug ? "OpenPubl(title)" : "Open-PL-1.0");
    }
    if (INFILE(_TITLE_UPL_10)) {
      INTERESTING(lDebug ? "UPL(title)" : "UPL-1.0");
    }
    if (INFILE(_TITLE_HTMLTIDY)) {
      INTERESTING(lDebug ? "Tidy(title)" : "HTMLTIDY");
    }
    if (INFILE(_TITLE_SUGARCRM_113)) {
      INTERESTING(lDebug ? "SugarCRM(title)" : "SugarCRM-1.1.3");
    }
    if (INFILE(_TITLE_SHL_21)) {
      INTERESTING(lDebug ? "SHL(title)" : "SHL-2.1");
    }
    else if (INFILE(_TITLE_SHL_20)) {
      INTERESTING(lDebug ? "SHL(title)" : "SHL-2.0");
    }
    if (INFILE(_TITLE_RPL15)) {
      INTERESTING(lDebug ? "RPL(title)" : "RPL-1.5");
    }
    if (INFILE(_TITLE_HIPPOCRATIC_21)) {
      INTERESTING(lDebug ? "Hippocratic(title)" : "Hippocratic-2.1");
    }
    if (INFILE(_TITLE_APSL20)) {
      INTERESTING(lDebug ? "APSL(title)" : "APSL-2.0");
    }
    /* doubles up with the BSD name a fuller match already gave */
    if (maxInterest != IL_HIGH && URL_INFILE(_URL_FREEBSD_LICENSE)) {
      INTERESTING(lDebug ? "FreeBSD(url)" : "BSD-2-Clause-Views");
    }
    if (INFILE(_TITLE_BSD_4CLAUSE_UC)) {
      INTERESTING(lDebug ? "BSD-UC(title)" : "BSD-4-Clause-UC");
    }
    else if (INFILE(_TITLE_BSD_4CLAUSE_NAMED)) {
      INTERESTING(lDebug ? "BSD4(title)" : "BSD-4-Clause");
    }
    if (INFILE(_TITLE_ZLIB_ACK)) {
      INTERESTING(lDebug ? "zlib-ack(title)" : "zlib-acknowledgement");
    }
    else if (INFILE(_TITLE_NUNIT)) {
      INTERESTING(lDebug ? "Nunit(title)" : "Nunit");
    }
    if (URL_INFILE(_URL_CDDL_ALT)) {
      INTERESTING(lDebug ? "CDDL(url)" : "CDDL-1.0");
    }
  }
  cleanLicenceBuffer();
  listClear(&whereList, NO);      /* clear "unused" matches */
  cleanLicenceBuffer();
  /*
   * If we still haven't found anything, check for the really-low interest
   * items such as copyrights, and references to keywords (patent/trademark)
   */
  if (maxInterest != IL_HIGH && pd <= 0) {
    checkCornerCases(filetext, size, score, kwbm, isML, isPS,
        nw, NO);
  }
#ifdef  MEMSTATS
  printf("DEBUG: static lists in parseLicenses():\n");
  listDump(&searchList, -1);
  memStats("parseLicenses: pre-Free");
#endif  /* MEMSTATS */
  listClear(&searchList, NO);
#ifdef  MEMSTATS
  memStats("parseLicenses: EOP");
#endif  /* MEMSTATS */
#ifdef  LTSR_DEBUG
  showLTCache("LTSR-results AFTER:");
#endif  /* LTSR_DEBUG */
#ifdef  FLAG_NO_COPYRIGHT
  if (!SEEN(_CR_ZZZANY)) {
    (void) INFILE(_CR_ZZZANY);
  }
  if (!SEEN(_CR_ZZZWRONG_1)) {
    (void) INFILE(_CR_ZZZWRONG_1);
  }
  if (LVAL(_CR_ZZZANY)+LVAL(_CR_ZZZWRONG_1)+
      HASREGEX(_CR_ZZZWRONG_2, filetext) == 0) {
    gl.flags |= FL_NOCOPYRIGHT;
  }
#endif  /* FLAG_NO_COPYRIGHT */
  listClear(&whCacheList, NO);
  if (whereList.used) {
    listClear(&whereList, NO);      /* may already be cleared! */
  }
  return(licStr+1);       /* don't include the leading comma */
}

/**
 * \brief Check for SISSL versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return SISSL license shortname
 */
char *sisslVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;

#ifdef  PROC_TRACE
  traceFunc("== sisslVersion()\n");
#endif  /* PROC_TRACE */

  if (INFILE(_TITLE_SISSL_V11)) {
    lstr = "SISSL-1.1";
  }
  else if (INFILE(_TITLE_SISSL_V12)) {
    lstr = "SISSL-1.2";
  } else {
    lstr = "SISSL";
  }
  return lstr;
}

/**
 * \brief Check for the Unicode data files and software license versions
 * \param filetext file content
 * \param size file size
 * \param isML file is HTML/XML
 * \param isPS file is PostScript
 * \return the Unicode license shortname
 */
char *unicodeVersion(char *filetext, int size, int isML, int isPS)
{
  /* Older copies list the ICU repository, newer ones point to the terms of use */
  if (INFILE(_LT_UNICODE_DFS_2016) || INFILE(_LT_UNICODE_DFS_DEFINITIONS)) {
    return "Unicode-DFS-2016";
  }
  if (INFILE(_LT_UNICODE_DFS_2015)) {
    return "Unicode-DFS-2015";
  }
  return "Unicode";
}

/**
 * \brief Get the shortname for an MIT-CMU style permission notice
 * \param filetext file content
 * \param size file size
 * \param isML file is HTML/XML
 * \param isPS file is PostScript
 * \return the license shortname
 */
char *cmuVersion(char *filetext, int size, int isML, int isPS)
{
  /* MIT-CMU starts with "by obtaining, using, and/or copying" */
  if (INFILE(_CR_CMU_1) || INFILE(_CR_CMU_2) || INFILE(_CR_BSDCAL) ||
      (INFILE(_LT_MIT_CMU_PREAMBLE) && NOT_INFILE(_LT_SECRET_LABS_NAME))) {
    return "MIT-CMU";
  }
  /* No name clause, only a one-line disclaimer */
  if (INFILE(_LT_HPND_PBMPLUS)) {
    return "HPND-Pbmplus";
  }
  /* The HPND disclaimer, whoever the copyright holder is */
  if (INFILE(_LT_HPND_DISCLAIMS)) {
    return "HPND";
  }
  char *variant = hpndVariant(PARSE_ARGS);
  return variant ? variant : "MIT-CMU-style";
}

/**
 * \brief Check for ASL Apache versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return ASL Apache license shortname
 */
char *aslVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;

#ifdef  PROC_TRACE
  traceFunc("== aslVersion()\n");
#endif  /* PROC_TRACE */

  /*
   * Exclude first non-Apache licenses
   */
  if (INFILE(_TITLE_PHORUM) || INFILE(_CR_PHORUM)) {
    lstr = "Phorum";
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_CR_IMAGEMAGICK)) {
    lstr = "ImageMagick-Apache";
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_LT_MODIFIED_APACHE)) {
    /* modified text, not the pristine license */
    lstr = "Apache-style";
    lmem[_mAPACHE] = 1;
  }
  /*
   * Apache-2.0 cases
   */
  else if (INFILE(_SPDX_Apache_20)) {
    lstr = (lDebug ? "Apache-2.0(SPDX)" : "Apache-2.0");
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_TITLE_Apache_20)) {
    lstr = (lDebug ? "Apache-2(f)" : "Apache-2.0");
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_PHR_Apache_20_ref1) || INFILE(_PHR_Apache_20_ref2) || INFILE(_PHR_Apache_20_ref3))
  {
    lstr = (lDebug ? "PHR_Apache_20_ref(1-5)" : "Apache-2.0");
    lmem[_mAPACHE] = 1;
  }
  else if (URL_INFILE(_URL_Apache_20)) {
    lstr = (lDebug ? "Apache-2.0(u)" : "Apache-2.0");
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_LT_Apache_20) && NOT_INFILE(_TITLE_Flora_V10) && NOT_INFILE(_TITLE_Flora_V11) && !URL_INFILE(_URL_Flora))
  {
    lstr = (lDebug ? "Apache(2.0#2)" : "Apache-2.0");
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_PHR_Apache_20_ref4) || INFILE(_PHR_Apache_20_ref5) || INFILE(_PHR_Apache_20_ref6) || INFILE(_PHR_Apache_20_ref7)) {
    lstr = (lDebug ? "Apache(2.0#3)" : "Apache-2.0");
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_TITLE_Apache_20)) {
    lstr = (lDebug ? "Apache(2.0#4)" : "Apache-2.0");
    lmem[_mAPACHE] = 1;
  }
  else if (URL_INFILE(_URL_Apache_20_1)) {
    lstr = (lDebug ? "Apache2(url#1)" : "Apache-2.0");
    lmem[_mAPACHE] = 1;
  }
  else if (URL_INFILE(_URL_Apache_20_2)) {
    lstr = (lDebug ? "Apache2(url#2)" : "Apache-2.0");
    lmem[_mAPACHE] = 1;
  }
  /*
   * Apache-1.1 cases
   */
  else if (INFILE(_SPDX_Apache_11)) {
    lstr = (lDebug ? "Apache-1.1(SPDX)" : "Apache-1.1");
    lmem[_mAPACHE11] = 1;
  }
  else if (INFILE(_TITLE_Apache_11)) {
    lstr = (lDebug ? "Apache-1.1(f)" : "Apache-1.1");
    lmem[_mAPACHE11] = 1;
  }
  else if (URL_INFILE(_URL_Apache_11)) {
    lstr = (lDebug ? "Apache-1.1(u)" : "Apache-1.1");
    lmem[_mAPACHE11] = 1;
  }
  else if (INFILE(_LT_Apache_11_CLAUSE_3) && INFILE(_LT_Apache_11_CLAUSE_4) && INFILE(_LT_Apache_11_CLAUSE_5)) {
    lstr = (lDebug ? "Apache-1.1(clauses)" : "Apache-1.1");
    lmem[_mAPACHE11] = 1;
  }
  else if (INFILE(_PHR_Apache_11_ref1)) {
    lstr = (lDebug ? "Apache(1.1#phr)" : "Apache-1.1");
    lmem[_mAPACHE11] = 1;
  }
  /*
   * Apache-1.0 cases
   */
  else if (INFILE(_SPDX_Apache_10)) {
    lstr = (lDebug ? "Apache-1.0(SPDX)" : "Apache-1.0");
    lmem[_mAPACHE10] = 1;
  }
  else if (INFILE(_PHR_Apache_ref2)) {
    lstr = (lDebug ? "Apache-1.0(f)" : "Apache-1.0");
    lmem[_mAPACHE10] = 1;
  }
  else if (INFILE(_LT_Apache_10_CLAUSE_4)) {
    lstr = (lDebug ? "Apache-1.0(g)" : "Apache-1.0");
    lmem[_mAPACHE10] = 1;
  }
  else if (URL_INFILE(_URL_Apache_10)) {
    lstr = (lDebug ? "Apache-1.0(u)" : "Apache-v1.0");
    lmem[_mAPACHE10] = 1;
  }
  /*
   * BSD-style cases
   */
  else if (INFILE(_LT_BSD_1)) {
    if (INFILE(_CR_APACHE) || INFILE(_TITLE_Apache)) {
      if (INFILE(_PHR_Apache_20_ref6)) {
        lstr = (lDebug ? "Apache-20_ref6" : "Apache-2.0");
        lmem[_mAPACHE] = 1;
      }
      else if (INFILE(_PHR_Apache_11_ref2)) {
        lstr = (lDebug ? "Apache(1.1#2)" : "Apache-1.1");
        lmem[_mAPACHE11] = 1;
      }
      else if ((INFILE(_PHR_Apache_ref2) || INFILE(_LT_Apache_10_CLAUSE_4))) {
        lstr = (lDebug ? "Apache(1.0#2)" : "Apache-1.0");
        lmem[_mAPACHE10] = 1;
      }
      else {
        lstr = (lDebug ? "Apache(title)" : "Apache");
        lmem[_mAPACHE] = 1;
      }
    }
  }
  /*
   * Apache without versions
   */
  else if (!lmem[_fREAL] && INFILE(_SPDX_Apache)) {
    lstr = (lDebug ? "Apache(SPDX)" : "Apache");
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_PHR_Apache_ref1)) {
    INTERESTING(lDebug ? "Apache(ref#1)" : "Apache");
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_PHR_Apache_ref4)) {
    lstr = (lDebug ? "Apache(ref#3)" : "Apache");
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_PHR_Apache_ref3)) {
    lstr = (lDebug ? "Apache(ref#4)" : "Apache");
    lmem[_mAPACHE] = 1;
  }
  else if (URL_INFILE(_URL_Apache_1)) {
    lstr = (lDebug ? "Apache(url#1)" : "Apache");
    lmem[_mAPACHE] = 1;
  }
  else if (URL_INFILE(_URL_Apache_2)) {
    lstr = (lDebug ? "Apache(url#2)" : "Apache");
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_PHR_Apache_ref6)) {
    lstr = (lDebug ? "Apache(ref#6)" : "Apache");
    lmem[_mAPACHE] = 1;
  }
  /*
   * _LT_Apache_1 and _2 cannot be identified in any Apache license
   * versions. They have been defined in very early nomos versions. They
   * are kept here, although, there are no special test cases for them.
   */
  else if (INFILE(_LT_Apache_1)) {
    lstr = (lDebug ? "Apache(1)" : "Apache");
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_LT_Apache_2)) {
    lstr = (lDebug ? "Apache(2)" : "Apache");
    lmem[_mAPACHE] = 1;
  }
  else if (INFILE(_LT_APACHESTYLEref)) {
    lstr = ("Apache-style");
    lmem[_mAPACHE] = 1;
  }
  return lstr;
}

/**
 * \brief Check for MPL|NPL versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *mplNplVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;

#ifdef  PROC_TRACE
  traceFunc("== mplNplVersion()\n");
#endif  /* PROC_TRACE */

  if (INFILE(_TITLE_MPL11_OR_LATER)) {
    lstr = "MPL-1.1+";
  }
  else if (INFILE(_LT_MPL11_ref)) {
    lstr = "MPL-1.1";
  }
  else if (INFILE(_TITLE_NPL11_MPL)) {
    lstr = "NPL-1.1";
  }
  else if (INFILE(_TITLE_MPL11) && INFILE(_TITLE_MPL_style)) {
    lstr = "MPL-1.1-style";
  }
  else if (INFILE(_TITLE_SUGARCRM_PL)) {
    lstr = "SugarCRM-1.1.3";
    lmem[_mMPL] = 1;
    lmem[_fATTRIB] = 1;
  }
  else if (INFILE(_TITLE_MPL11) && !HASTEXT(_LT_NP_AME, REG_EXTENDED)) {
    lstr = "MPL-1.1";
  }
  else if ((INFILE(_TITLE_MPL20_EXCEPTION) || INFILE(_TITLE_MPL20_NO_COPYLEFT_NAMED))
      && NOT_INFILE(_LT_MPL20_BODY)) {
    lstr = "MPL-2.0-no-copyleft-exception";
  }
  else if (INFILE(_TITLE_MPL20) || URL_INFILE(_URL_MPL20) || HASTEXT(_LT_MPL20_ref, REG_EXTENDED)) {
    lstr = "MPL-2.0";
  }
  else if (INFILE(_TITLE_MPL10) && INFILE(_TITLE_ERLPL)) {
    lstr = "ErlPL-1.1";
  }
  else if (INFILE(_TITLE_MPL10)) {
    lstr = "MPL-1.0";
  }
  else if (INFILE(_TITLE_MPL_EULA_30)) {
    lstr = "MPL-EULA-3.0";
  }
  else if (INFILE(_TITLE_MPL_EULA_20)) {
    lstr = "MPL-EULA-2.0";
  }
  else if (INFILE(_TITLE_MPL_EULA_11)) {
    lstr = "MPL-EULA-1.1";
  }
  else if (URL_INFILE(_URL_NPL10)) {
    lstr = (lDebug ? "NPL1.0(url)" : "NPL-1.0");
  }
  else if (URL_INFILE(_URL_NPL11)) {
    lstr = (lDebug ? "NPL1.1(url)" : "NPL-1.1");
  }
  else if (URL_INFILE(_URL_MPL10)) {
    lstr = (lDebug ? "MPL1.0(url)" : "MPL-1.0");
  }
  else if (URL_INFILE(_URL_MPL11)) {
    lstr = (lDebug ? "MPL1.1(url)" : "MPL-1.1");
  }
  else if (INFILE(_FILE_MPL10)) {
    lstr = (lDebug ? "MPL1.0(file)" : "MPL-1.0");
  }
  else if (INFILE(_FILE_MPL11)) {
    lstr = (lDebug ? "MPL1.1(file)" : "MPL-1.1");
  }
  else if (INFILE(_TITLE_NPL11_OR_LATER)) {
    lstr = "NPL-1.1+";
  }
  else if (INFILE(_TITLE_NPL11)) {
    lstr = "NPL-1.1";
  }
  else if (INFILE(_TITLE_NPL10)) {
    lstr = "NPL-1.0";
  }
  else if (URL_INFILE(_URL_NPL)) {
    lstr = (lDebug ? "NPL(url)" : "NPL");
  }
  else if (INFILE(_SPDX_MPL_10)) {
    lstr = "MPL-1.0";
  }
  else if (INFILE(_SPDX_MPL_11)) {
    lstr = "MPL-1.1";
  }
  else if (INFILE(_SPDX_MPL_20_no_copyleft_exception)) {
    lstr = "MPL-2.0-no-copyleft-exception";
  }
  else if (INFILE(_SPDX_MPL_20)) {
    lstr = "MPL-2.0";
  }
  else if (URL_INFILE(_URL_MPL_LATEST)) {
    lstr = (lDebug ? "MPL(latest)" : "MPL");
  }
  else if (URL_INFILE(_URL_MPL)) {
    lstr = (lDebug ? "MPL(url)" : "MPL");
  }
  else if (INFILE(_TITLE_NPL)) {
    lstr = "NPL";
  }
  else if (INFILE(_TITLE_MPL)) {
    lstr = "MPL";
  }
  else {
    lstr = (lDebug ? "MPL(last)" : "MPL");
  }
  return lstr;
}

/**
 * \brief Check for RPSL versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *realVersion(char *filetext, int size, int isML, int isPS, int ref)
{
  char *lstr = NULL_STR;

#ifdef  PROC_TRACE
  traceFunc("== realVersion()\n");
#endif  /* PROC_TRACE */

  if (ref == _TITLE_RPSL) {
    if (INFILE(_TITLE_RPSL_V30)) {
      lstr = "RPSL-3.0";
    }
    else if (INFILE(_TITLE_RPSL_V20)) {
      lstr = "RPSL-2.0";
    }
    else if (INFILE(_TITLE_RPSL_V10)) {
      lstr = "RPSL-1.0";
    }
    else if (INFILE(_TITLE_RPSL)) {
      lstr = "RPSL";
    }
  }
  else if (ref == _TITLE_RCSL) {
    if (INFILE(_TITLE_RCSL_V30)) {
      lstr = "RCSL-3.0";
    }
    else if (INFILE(_TITLE_RCSL_V20)) {
      lstr = "RCSL-2.0";
    }
    else if (INFILE(_TITLE_RCSL_V10)) {
      lstr = "RCSL-1.0";
    }
    else if (INFILE(_TITLE_RCSL)) {
      lstr = "RCSL";
    }
  }
  else {
    lstr = "RealNetworks-Unknown";
  }
  return lstr;
}

/**
 * \brief Check for python versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *pythonVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;

#ifdef  PROC_TRACE
  traceFunc("== pythonVersion()\n");
#endif  /* PROC_TRACE */

  if (INFILE(_TITLE_PYTHON201)) {
    lstr = "Python-2.0.1";
  }
  else if (INFILE(_TITLE_PYTHON202)) {
    lstr = "Python-2.0.2";
  }
  else if (INFILE(_TITLE_PYTHON211)) {
    lstr = "Python-2.1.1";
  }
  else if (INFILE(_TITLE_PYTHON213)) {
    lstr = "Python-2.1.3";
  }
  else if (INFILE(_TITLE_PYTHON223)) {
    lstr = "Python-2.2.3";
  }
  else if (INFILE(_TITLE_PYTHON227)) {
    lstr = "Python-2.2.7";
  }
  else if (INFILE(_TITLE_PYTHON237)) {
    lstr = "Python-2.3.7";
  }
  else if (INFILE(_TITLE_PYTHON244)) {
    lstr = "Python-2.4.4";
  }
  else if (INFILE(_TITLE_PYTHON22)) {
    lstr = "Python-2.2";
  }
  else if (INFILE(_TITLE_PYTHON23)) {
    lstr = "Python-2.3";
  }
  else if (INFILE(_TITLE_PYTHON_20_1) || INFILE(_TITLE_PYTHON_20_2)) {
    lstr = "Python-2.0";
  }
  /* Only the PSF agreement, without BeOpen and CNRI */
  else if (INFILE(_TITLE_PSF_20)) {
    lstr = "PSF-2.0";
  }
  else {
    lstr = "Python-2.0";
  }
  return lstr;
}

/**
 * \brief Check for AFL versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *aflVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;

#ifdef  PROC_TRACE
  traceFunc("== aflVersion()\n");
#endif  /* PROC_TRACE */

  if (INFILE(_TITLE_AFL30)) {
    lstr = lDebug? "AFL(v3.0#1)" : "AFL-3.0";
  }
  else if (INFILE(_TITLE_AFL21)) {
    lstr = lDebug? "AFL(v2.1#1)" : "AFL-2.1";
  }
  else if (INFILE(_TITLE_AFL20)) {
    lstr = lDebug? "AFL(v2.0#1)" : "AFL-2.0";
  }
  else if (INFILE(_TITLE_AFL12)) {
    lstr = lDebug? "AFL(v1.2#1)" : "AFL-1.2";
  }
  else if (INFILE(_TITLE_AFL11)) {
    lstr = lDebug? "AFL(v1.1#1)" : "AFL-1.1";
  }
  else if (INFILE(_TITLE_AFL10)) {
    lstr = lDebug? "AFL(v1.0#1)" : "AFL-1.0";
  }
  else {
    lstr = "AFL";
  }
  return lstr;
}

/**
 * \brief Check for OSL versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *oslVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;
  /* */
#ifdef  PROC_TRACE
  traceFunc("== oslVersion()\n");
#endif  /* PROC_TRACE */
  /* */
  if (INFILE(_TITLE_NON_PROFIT_OSL30)) {
    lstr = "NPOSL-3.0";
  }
  else if (INFILE(_TITLE_OSL30)) {
    lstr = lDebug? "OSL(v3.0#1)" : "OSL-3.0";
  }
  else if (INFILE(_TITLE_OSL21)) {
    lstr = lDebug? "OSL(v2.1#1)" : "OSL-2.1";
  }
  else if (INFILE(_TITLE_OSL20)) {
    lstr = lDebug? "OSL(v2.0#1)" : "OSL-2.0";
  }
  else if (INFILE(_TITLE_OSL11)) {
    lstr = lDebug? "OSL(v1.1#1)" : "OSL-1.1";
  }
  else if (INFILE(_TITLE_OSL10)) {
    lstr = lDebug? "OSL(v1.0#1)" : "OSL-1.0";
  }
  else {
    lstr = "OSL";
  }
  return lstr;
}

/**
 * \brief Check for CDDL versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *cddlVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;
  /* */
#ifdef  PROC_TRACE
  traceFunc("== cddlVersion()\n");
#endif  /* PROC_TRACE */
  /* */
  if (INFILE(_TITLE_CDDL_10)) {
    lstr = "CDDL-1.0";
  }
  else if (INFILE(_SPDX_CDDL_10)) {
    INTERESTING("CDDL-1.0");
  }
  else if (URL_INFILE(_URL_CDDL_10)) {
    lstr = "CDDL-1.0";
  }
  else if (INFILE(_TITLE_CDDL_11)) {
    lstr = "CDDL-1.1";
  }
  else if (INFILE(_SPDX_CDDL_11)) {
    INTERESTING("CDDL-1.1");
  }
  else if (URL_INFILE(_URL_CDDL)) {
    lstr = "CDDL";
  }
  else {
    lstr = "CDDL";
  }
  return lstr;
}

/**
 * \brief Check for LPPL versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *lpplVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;
  /* */
#ifdef  PROC_TRACE
  traceFunc("== lpplVersion()\n");
#endif  /* PROC_TRACE */
  /* */
  if (INFILE(_PHR_LATEX_PL13A_OR_LATER_1) ||
      INFILE(_PHR_LATEX_PL13A_OR_LATER_2)) {
    if (INFILE(_LT_LATEX_PREAMBLE)) {
      lstr = lDebug ? "LPPL-v1.3a(#1)" : "LPPL-1.3a";
    }
    else {
      lstr = "LPPL-1.3a+";
    }
  }
  else if (INFILE(_TITLE_LATEX_PL13A) || INFILE(_PHR_LATEX_PL13A)) {
    lstr = lDebug ? "LPPL-v1.3a(#2)" : "LPPL-1.3a";
  }
  else if (INFILE(_PHR_LATEX_PL13B_OR_LATER_1) ||
      INFILE(_PHR_LATEX_PL13B_OR_LATER_2)) {
    if (INFILE(_LT_LATEX_PREAMBLE)) {
      lstr = lDebug ? "LPPL-v1.3b(#1)" : "LPPL-1.3b";
    }
    else {
      lstr = "LPPL-1.3b+";
    }
  }
  else if (INFILE(_TITLE_LATEX_PL13B) || INFILE(_PHR_LATEX_PL13B)) {
    lstr = lDebug ? "LPPL-v1.3b(#2)" : "LPPL-1.3b";
  }
  else if (INFILE(_PHR_LATEX_PL13C_OR_LATER_1) ||
      INFILE(_PHR_LATEX_PL13C_OR_LATER_2)) {
    if (INFILE(_LT_LATEX_PREAMBLE)) {
      lstr = lDebug ? "LPPL-v1.3c(#1)" : "LPPL-1.3c";
    }
    else {
      lstr = "LPPL-1.3c+";
    }
  }
  else if (INFILE(_TITLE_LATEX_PL13C) || INFILE(_PHR_LATEX_PL13C)) {
    lstr = lDebug ? "LPPL-v1.3c(#2)" : "LPPL-1.3c";
  }
  else if (INFILE(_PHR_LATEX_PL13_OR_LATER_1) ||
      INFILE(_PHR_LATEX_PL13_OR_LATER_2)) {
    if (INFILE(_LT_LATEX_PREAMBLE)) {
      lstr = lDebug ? "LPPL-v1.3(#1)" : "LPPL-1.3";
    }
    else {
      lstr = "LPPL-1.3+";
    }
  }
  else if (INFILE(_TITLE_LATEX_PL13) || INFILE(_PHR_LATEX_PL13)) {
    lstr = lDebug ? "LPPL-v1.3(#2)" : "LPPL-1.3";
  }
  else if (INFILE(_PHR_LATEX_PL12_OR_LATER_1) ||
      INFILE(_PHR_LATEX_PL12_OR_LATER_2)) {
    if (INFILE(_LT_LATEX_PREAMBLE)) {
      lstr = lDebug ? "LPPL-v1.2(#1)" : "LPPL-1.2";
    }
    else {
      lstr = "LPPL-1.2+";
    }
  }
  else if (INFILE(_TITLE_LATEX_PL12) || INFILE(_PHR_LATEX_PL12)) {
    lstr = lDebug ? "LPPL-v1.2(#2)" : "LPPL-1.2";
  }
  else if (INFILE(_PHR_LATEX_PL11_OR_LATER_1) ||
      INFILE(_PHR_LATEX_PL11_OR_LATER_2)) {
    if (INFILE(_LT_LATEX_PREAMBLE)) {
      lstr = lDebug ? "LPPL-v1.1(#1)" : "LPPL-1.1";
    }
    else {
      lstr = "LPPL-1.1+";
    }
  }
  else if (INFILE(_TITLE_LATEX_PL11) || INFILE(_PHR_LATEX_PL11)) {
    lstr = lDebug ? "LPPL-v1.1(#2)" : "LPPL-1.1";
  }
  else if (INFILE(_PHR_LATEX_PL10_OR_LATER_1) ||
      INFILE(_PHR_LATEX_PL10_OR_LATER_2)) {
    if (INFILE(_LT_LATEX_PREAMBLE)) {
      lstr = lDebug ? "LPPL-v1.0(#1)" : "LPPL-1.0";
    }
    else {
      lstr = "LPPL-1.0+";
    }
  }
  else if (INFILE(_TITLE_LATEX_PL10) || INFILE(_PHR_LATEX_PL10)) {
    lstr = lDebug ? "LPPL-v1.0(#2)" : "LPPL-1.0";
  }
  else {
    lstr = "LPPL";
  }
  return lstr;
}

/**
 * \brief Check for AGPL versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *agplVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;
  /* */
#ifdef  PROC_TRACE
  traceFunc("== agplVersion()\n");
#endif  /* PROC_TRACE */
  /* */
  /*
   * Look for version 1 BEFORE version 3; the text of version 1 license says
   * you can also license it under GPL version 3... same reasoning goes with
   * the actual v3 license (vs the reference).
   */
  /* v2 text grants v3-or-later, so test it before the v1 and v3 patterns */
  if (INFILE(_LT_AGPL_20)) {
    lstr = "AGPL-2.0";
  }
  else if (INFILE(_PHR_AGPL_10_or_later)
      || INFILE(_TITLE_AGPL_10_or_later)
      || INFILE(_TITLE_AGPL_10_NAMED_or_later)
      || INFILE(_SPDX_AGPL_10_or_later)
      || HASTEXT(_SPDX_AGPL_10plus, REG_EXTENDED)
      || HASTEXT(_PHR_AGPL_10plus, REG_EXTENDED))
  {
    lstr = "AGPL-1.0-or-later";
  }
  else if (INFILE(_PHR_FSF_V1_ONLY)
      || INFILE(_TITLE_AGPL_10_only)
      || INFILE(_SPDX_AGPL_10))
  {
    lstr = "AGPL-1.0-only";
  }
  else if (INFILE(_PHR_AGPL_30_or_later)
      || INFILE(_TITLE_AGPL_30_or_later_ref1)
      || INFILE(_TITLE_AGPL_30_or_later)
      || INFILE(_TITLE_AGPL_30_NAMED_or_later)
      || INFILE(_SPDX_AGPL_30_or_later)
      || HASTEXT(_SPDX_AGPL_30plus, REG_EXTENDED)
      || HASTEXT(_PHR_AGPL_30plus, REG_EXTENDED))
  {
    if (INFILE(_LT_AGPL_30)) {
      lstr = lDebug ? "Affero-v3(#1)" : "AGPL-3.0-only";
    }
    else {
      lstr = "AGPL-3.0-or-later";
    }
  }
  else if (HASTEXT(_PHR_AGPL_30_1, REG_EXTENDED) || INFILE(_SPDX_AGPL_30)) {
    lstr = "AGPL-3.0-only";
  }
  else if (GPL_INFILE(_PHR_FSF_V3_ONLY)) {
    if (INFILE(_TITLE_GPL3)) {
      lstr = lDebug ? "GPLv3(Affero#1)" : "GPL-3.0-only";
    }
    else if (INFILE(_LT_GPL3ref3)){
      lstr = lDebug ? "GPLv3(special)" : "GPL-3.0-only";
    }
    else {
      lstr = lDebug ? "Affero-v3(#2)" : "AGPL-3.0-only";
    }
  }
  else if (INFILE(_TITLE_AGPL_30_only)) {
    lstr = lDebug ? "Affero-v3(#3)" : "AGPL-3.0-only";
  }
  else if (INFILE(_TITLE_GPL3)) {
    lstr = lDebug ? "GPLv3(Affero#2)" : "GPL-3.0-only";
  }
  else if (URL_INFILE(_URL_AGPL3)) {
    lstr = lDebug ? "Affero-v3(url)" : "AGPL-3.0-only";
  }
  else {
    lstr = "AGPL";
  }
  return lstr;
}

/**
 * \brief Get the SPDX invariants variant of a GFDL shortname
 * \param base GFDL-1.x-only or GFDL-1.x-or-later
 * \param invariants 1 if invariant sections or cover texts are named
 * \return the variant shortname, or base if there is none
 */
static char *gfdlInvariantsVariant(char *base, int invariants)
{
  static const char *names[][3] = {
    {"GFDL-1.1-only", "GFDL-1.1-invariants-only", "GFDL-1.1-no-invariants-only"},
    {"GFDL-1.1-or-later", "GFDL-1.1-invariants-or-later", "GFDL-1.1-no-invariants-or-later"},
    {"GFDL-1.2-only", "GFDL-1.2-invariants-only", "GFDL-1.2-no-invariants-only"},
    {"GFDL-1.2-or-later", "GFDL-1.2-invariants-or-later", "GFDL-1.2-no-invariants-or-later"},
    {"GFDL-1.3-only", "GFDL-1.3-invariants-only", "GFDL-1.3-no-invariants-only"},
    {"GFDL-1.3-or-later", "GFDL-1.3-invariants-or-later", "GFDL-1.3-no-invariants-or-later"},
  };
  for (size_t i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
    if (strcmp(base, names[i][0]) == 0) {
      return (char *) names[i][invariants ? 1 : 2];
    }
  }
  return base;
}

/**
 * \brief Check for GFDL versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *gfdlVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;
  int fullText = 0;
  /* */
#ifdef  PROC_TRACE
  traceFunc("== gfdlVersion()\n");
#endif  /* PROC_TRACE */
  /* */
  /*
   * Have to be careful here; the text of the 1.2 license says it's licensed
   * under 1.1 or later - have to be careful what we're looking for, and in a
   * specific order
   */
  /* A manual can include the full license and still say "or any later version" */
  if (INFILE(_TITLE_GFDL_V13_FULL_LICENSE)) {
    lstr = INFILE(_PHR_GFDL_V13_REAL_OR_LATER) ? "GFDL-1.3-or-later" : "GFDL-1.3-only";
    fullText = 1;
    /* Full GFDL-1.3 license text has a reference to Creative Commons */
    if (HASTEXT(_LT_CC_ref, REG_EXTENDED)) {
      lmem[_fCCBY] = 1;
    }
  }
  else if (INFILE(_TITLE_GFDL_V13_OR_LATER)) {
    lstr = "GFDL-1.3-or-later";
  }
  else if (INFILE(_TITLE_GFDL_V13_ONLY)) {
    lstr = lDebug ? "GFDL-1.3-only(#1)" : "GFDL-1.3-only";
  }
  else if (INFILE(_TITLE_GFDL_V12_FULL_LICENSE)) {
    lstr = lDebug ? "GFDL-1.2-only(#1)" : (INFILE(_PHR_GFDL_V12_REAL_OR_LATER) ? "GFDL-1.2-or-later" : "GFDL-1.2-only");
    fullText = 1;
  }
  else if (INFILE(_PHR_FSF_V12_OR_LATER) ||
      INFILE(_TITLE_GFDL_V12_OR_LATER)) {
    lstr = "GFDL-1.2-or-later";
  }
  else if (INFILE(_TITLE_GFDL_V12_ONLY)) {
    lstr = lDebug ? "GFDL-1.2-only(#1)" : "GFDL-1.2-only";
  }
  else if (INFILE(_TITLE_GFDL_V11_FULL_LICENSE)) {
    lstr = lDebug ? "GFDL-1.1-only(#1)" : (INFILE(_PHR_GFDL_V11_REAL_OR_LATER) ? "GFDL-1.1-or-later" : "GFDL-1.1-only");
    fullText = 1;
  }
  else if (INFILE(_PHR_FSF_V11_OR_LATER) ||
      INFILE(_TITLE_GFDL_V11_OR_LATER)) {
    lstr = "GFDL-1.1-or-later";
  }
  else if (INFILE(_TITLE_GFDL_V11_ONLY)) {
    lstr = lDebug ? "GFDL-1.1-only(#1)" : "GFDL-1.1-only";
  }
  else if (INFILE(_PHR_FSF_V12_ONLY)) {
    lstr = lDebug ? "GFDL-1.2-only(#2)" : "GFDL-1.2-only";
  }
  else if (INFILE(_PHR_FSF_V11_ONLY)) {
    lstr = lDebug ? "GFDL-1.1-only(#2)" : "GFDL-1.1-only";
  }
  else {
    lstr = "GFDL";
  }
  if (!lDebug && strcmp(lstr, "GFDL") != 0) {
    /* With the full license text, ignore its example notice and use the real one */
    if (fullText ? INFILE(_PHR_GFDL_REAL_INVARIANTS) : INFILE(_PHR_GFDL_INVARIANTS_BEING)) {
      lstr = gfdlInvariantsVariant(lstr, 1);
    }
    else if (fullText ? INFILE(_PHR_GFDL_REAL_NO_INVARIANTS) : INFILE(_PHR_GFDL_NO_INVARIANTS)) {
      lstr = gfdlInvariantsVariant(lstr, 0);
    }
  }
  return lstr;
}

/**
 * \brief Check for LGPL versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *lgplVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;
  /* */
#ifdef  PROC_TRACE
  traceFunc("== lgplVersion()\n");
#endif  /* PROC_TRACE */
  /* */
  if ((INFILE(_PHR_LGPL21_OR_LATER_1)
      || INFILE(_PHR_LGPL21_OR_LATER_2)
      || INFILE(_PHR_LGPL21_OR_LATER_5)
      || HASTEXT(_PHR_LGPL21_OR_LATER_3, REG_EXTENDED)
      || HASTEXT(_PHR_LGPL21_OR_LATER_4, REG_EXTENDED))
      && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED))
  {
    if (INFILE(_TITLE_LGPL_KDE)) {
      lstr = "LGPL-2.1-or-later-KDE-exception";
    }
    else {
      lstr = "LGPL-2.1-or-later";
    }
  }
  else if ((INFILE(_PHR_LGPL3_OR_LATER)
      || INFILE(_PHR_LGPL3_OR_LATER_ref1)
      || INFILE(_PHR_LGPL3_OR_LATER_ref2)
      || HASTEXT(_PHR_LGPL3_OR_LATER_ref3, REG_EXTENDED)
      || HASTEXT(_SPDX_LGPL_30plus, REG_EXTENDED)
      || HASTEXT(_PHR_LGPL_30plus, REG_EXTENDED))
      && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED))
  {
    lstr = "LGPL-3.0-or-later";
  }
  else if (INFILE(_LT_LGPL3ref) && NOT_INFILE(_PHR_NOT_UNDER_LGPL)) {
    lstr = "LGPL-3.0-only";
    lmem[_mLGPL] = 1;
  }
  else if (GPL_INFILE(_PHR_LGPL3_ONLY)
      || INFILE(_FILE_LGPLv3)
      || GPL_INFILE(_PHR_LGPL3_ONLY_ref1)
      || GPL_INFILE(_PHR_LGPL3_ONLY_ref2))
  {
    lstr = "LGPL-3.0-only";
  }
  else if (INFILE(_PHR_LGPL21_ONLY)
      || INFILE(_FILE_LGPLv21)
      || URL_INFILE(_URL_LGPL_V21)
      || INFILE(_PHR_LGPL21_ONLY_ref)
      || INFILE(_PHR_LGPL21_ONLY_ref2)
      || INFILE(_PHR_LGPL21_ONLY_ref3)
      || INFILE(_PHR_LGPL21_ONLY_ref4))
  {
    lstr = "LGPL-2.1-only";
  }
  else if ((INFILE(_PHR_LGPL2_OR_LATER)
      || HASTEXT(_PHR_LGPL2_OR_LATER_2, REG_EXTENDED)
      || HASTEXT(_PHR_LGPL2_OR_LATER_3, REG_EXTENDED))
      && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED))
  {
    lstr = "LGPL-2.0-or-later";
  }
  else if (RM_INFILE(_PHR_LGPL2_ONLY) || RM_INFILE(_PHR_LGPL2_ONLY_ref1) || INFILE(_FILE_LGPLv2)) {
    lstr = "LGPL-2.0-only";
  }
  else if (INFILE(_PHR_LGPL1_OR_LATER) && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED)) {
    lstr = "LGPL-1.0-or-later";
  }
  else if (INFILE(_PHR_LGPL1_ONLY) || INFILE(_PHR_FSF_V1_ONLY)) {
    lstr = "LGPL-1.0-only";
  }
  else if (URL_INFILE(_URL_CCLGPL_V21)) {
    lstr = lDebug ? "CC-LGPL-2.1" : "LGPL-2.1-only";
  }
  else if (INFILE(_LT_CC_GPL) || INFILE(_TITLE_CC_LGPL)) {
    lstr = "CC-LGPL";
  }
  else if (NY_INFILE(_TEXT_LGPLV3) && NOT_INFILE(_TEXT_LGPLV3_FOOTNOTE) &&
      HASREGEX(_TEXT_LGPLV3, filetext)) {
    lstr = lDebug ? "LGPL-v3(#2)" : "LGPL-3.0-only";
  }
  else if (INFILE(_TEXT_LGPLV21) &&
      HASREGEX(_TEXT_LGPLV21, filetext)) {
    lstr = lDebug ? "LGPL-v2.1(#2)" : "LGPL-2.1-only";
  }
  else if (INFILE(_TEXT_LGPLV2) &&
      HASREGEX(_TEXT_LGPLV2, filetext)) {
    lstr = lDebug ? "LGPL-v2(#2)" : "LGPL-2.0-only";
  }
  else if (INFILE(_SPDX_LGPL_20)) {
    lstr = "LGPL-2.0-only";
  }
  else if (INFILE(_SPDX_LGPL_21)) {
    lstr = "LGPL-2.1-only";
  }
  else if (INFILE(_SPDX_LGPL_30)) {
    lstr = "LGPL-3.0-only";
  }
  /* A grant that names no version allows any version; "Lesser" first names 2.1 */
  else if (INFILE(_PHR_LGPL_UNVERSIONED_GRANT) && NOT_INFILE(_PHR_LGPL_COPYING_POINTER)
      && NOT_INFILE(_PHR_LGPL_GRANT_VERSIONED)) {
    lstr = INFILE(_PHR_LGPL_LIBRARY_UNVERSIONED_GRANT) ? "LGPL-2.0-or-later" : "LGPL-2.1-or-later";
  }
  else {
    lstr = "LGPL";
  }
  return lstr;
}

/**
 * \brief Check for GPL versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *gplVersion(char *filetext, int size, int isML, int isPS)
{
  char *cp, *lstr = NULL_STR;
  /* */
#ifdef  PROC_TRACE
  traceFunc("== gplVersion()\n");
#endif  /* PROC_TRACE */
  /* */

  /*
   * GPL-3.0-only cases
   */
  if (GPL_INFILE(_PHR_GPL3_OR_LATER_ref2)
      || GPL_INFILE(_PHR_GPL3_OR_LATER_ref3)
      || GPL_INFILE(_PHR_GPL3_OR_LATER)
      || GPL_INFILE(_PHR_GPL3_OR_LATER_ref1)
      || HASTEXT(_SPDX_GPL_30plus, REG_EXTENDED)
      || HASTEXT(_PHR_GPL_30plus, REG_EXTENDED))
  {
    if (!HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED)) {
      lstr = "GPL-3.0-or-later";
      if (INFILE(_PHR_GPL2_OR_LATER_1)) {
        lstr = "GPL-2.0-or-later,GPL-3.0-or-later";
      }
    }
  }
  else if (GPL_INFILE(_PHR_FSF_V3_ONLY)
      || GPL_INFILE(_PHR_GPL3_ONLY)
      || INFILE(_FILE_GPLv3)
      || GPL_INFILE(_PHR_GPL3_ONLY_ref1)
      || GPL_INFILE(_PHR_GPL3_ONLY_ref2)) {
    lstr = lDebug ? "GPL-v3(#2)" : "GPL-3.0-only";
    if (INFILE(_PHR_GPL2_OR_LATER_1))
    {
      lstr = "GPL-2.0-or-later,GPL-3.0-only";
    }
  }
  else if (NY_INFILE(_TEXT_GPLV3) && NOT_INFILE(_TEXT_GPLV3_FOOTNOTE) &&
      HASREGEX(_TEXT_GPLV3, filetext)) {
    lstr = lDebug ? "GPL-v3(#3)" : "GPL-3.0-only";
  }
  /*
   * GPL-2.0-only cases
   */
  else if (HASTEXT(_LT_GPL_V2_NAMED_later, REG_EXTENDED) || INFILE(_TITLE_GPL2_ref1_later)) {
    lstr = lDebug ? "GPLV2+(named)" : "GPL-2.0-or-later";
  }
  else if (HASTEXT(_SPDX_GPL_20_or_later, REG_EXTENDED)) {
    lstr = lDebug ? "GPL-2.0-or-later(SPDX)" : "GPL-2.0-or-later";
  }
  else if (INFILE(_PHR_GPL2_OR_LATER_1)) {
    if (INFILE(_TITLE_GPL_KDE)) {
      lstr = "GPL-2.0-or-later-with-KDE-upgrade-clause";
    }
    /* _PHR_GPL2_OR_LATER_1 also fires on "and no later version" */
    else if (INFILE(_PHR_GPL2_ONLY_2) || INFILE(_PHR_GPL2_ONLY_3)
        || INFILE(_PHR_GPL2_ONLY_6) || INFILE(_PHR_GPL2_ONLY_7)) {
      lstr = "GPL-2.0-only";
    }
    else if (!HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED)) {
      lstr = lDebug ? "PHR(GPL2_OR_LATER#3)" : "GPL-2.0-or-later";
    }
    else if (INFILE(_TITLE_GPL2_ref1) || INFILE(_TITLE_GPL2_ref2)) {
      lstr = lDebug ? "GPL-2.0-only(title)" : "GPL-2.0-only";
    }
  }
  else if (HASTEXT(_SPDX_GPL_20, REG_EXTENDED)) {
    lstr = lDebug ? "GPL-2.0-only(SPDX)" : "GPL-2.0-only";
  }
  else if (INFILE(_PHR_GPL2_ONLY_4)) {
    lstr = "GPL-2.0-only";
  }
  else if (INFILE(_PHR_GPL2_ONLY_5)) {
    lstr = "GPL-2.0-only";
  }
  else if (GPL_INFILE(_PHR_GPL2_OR_GPL3)) {
    lstr = "GPL-2.0-only,GPL-3.0-only";
  }
  else if (INFILE(_PHR_FSF_V2_ONLY) || INFILE(_PHR_GPL2_ONLY) || INFILE(_PHR_GPL2_ONLY_1) ||
      INFILE(_FILE_GPLv2) || INFILE(_LT_GPL_V2_NAMED)) {
    lstr = lDebug ? "GPL-v2(#2)" : "GPL-2.0-only";
  }
  else if (INFILE(_LT_GPL_V2_ref5)) {
    lstr = lDebug ? "GPL-2.0-only(ref5)" : "GPL-2.0-only";
  }
  else if (NY_INFILE(_TEXT_GPLV2)) {
    lstr = lDebug ? "GPL-v2(#3)" : "GPL-2.0-only";
  }
  /*
   * GPL-1.0-only cases
   */
  else if (GPL_INFILE(_PHR_FSF_V1_OR_LATER)
      || INFILE(_PHR_GPL1_OR_LATER)
      || HASTEXT(_SPDX_GPL_10plus, REG_EXTENDED)
      || HASTEXT(_PHR_GPL_10plus, REG_EXTENDED))
  {
    if (INFILE(_TITLE_GPL1)) {
      lstr = lDebug ? "GPL-v1(#1)" : "GPL-1.0-only";
    }
    else if (!HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED)) {
      lstr = "GPL-1.0-or-later";
    }
  }
  else if (INFILE(_PHR_FSF_V1_ONLY) || INFILE(_PHR_GPL1_ONLY)) {
    lstr = lDebug ? "GPL-v1(#2)" : "GPL-1.0-only";
  }
  else if (URL_INFILE(_URL_CCGPL_V2)) {
    lstr = "GPL-2.0-only";
  }
  else if (INFILE(_LT_CC_GPL) || INFILE(_TITLE_CC_GPL)) {
    lstr = lDebug ? "GPL(CC_GPL)" : "GPL";
  }
  else if (NY_INFILE(_TEXT_GPLV1) &&
      HASREGEX(_TEXT_GPLV1, filetext)) {
    lstr = lDebug ? "GPL-v1(#3)" : "GPL-1.0-only";
  }
  else if (HASTEXT(_SPDX_GPL_10, REG_EXTENDED)) {
    lstr = lDebug ? "GPL-1.0-only(SPDX)" : "GPL-1.0-only";
  }
  else if (HASTEXT(_SPDX_GPL_30, REG_EXTENDED)) {
    lstr = lDebug ? "GPL-3.0-only(SPDX)" : "GPL-3.0-only";
  }
  /* special case for Debian copyright files
     Moved from the beginning here under else if ... is this anymore needed
   */
  else if (INFILE(_TEXT_GPLV3_CR) && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED)) {
    lstr = "GPL-3.0-only";
  }
  else if (INFILE(_FILE_GPL1) || INFILE(_FILE_GPL2)) {
    lstr = lDebug ? "GPL(deb)" : "GPL";
  }
  /*
   * MODULE("GPL") cannot be unambiguously interpreted as GPL-2.0-only
   * license. Same statement is used also outside Linux kernel.
   * Furthermore, many of the files which have this MODULE statement,
   * have explicit GPL license statement. Therefore this is changed
   * to GPL.
   */
  else if (INFILE(_TITLE_MODULE_LICENSE_GPL)) {
    lstr = lDebug ? "GPL(linux-kernel)" : "GPL";
  }
  /*
   * Finally let's see if there is a type error in license version
   */
  else if (INFILE(_PHR_GPL21_OR_LATER) && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED)) {
    lstr = "GPL-2.1-or-later-sic";
  }
  else if (INFILE(_PHR_FSF_V21_ONLY) || INFILE(_PHR_GPL21_ONLY)) {
    lstr = lDebug ? "GPL-v2.1[sic]" : "GPL-2.1-sic";
  }
  /*
   * Special case, HACK: "Debian packaging ... licensed under GPL"
   *****
   * IF we've scanned the regex that might contain it, then kludge.buf != NULL.
   * Make darn sure that pointer IS set to NULL before leaving this routine.
   */
  if (lstr == NULL_STR && kludge.base != NULL_STR) {
#ifdef  PHRASE_DEBUG
    printf("GPL-META-CHECK: base %p, so %d eo %d\n",
        kludge.base, kludge.sso, kludge.seo);
#endif  /* PHRASE_DEBUG */
    cp = kludge.base + (kludge.sso < 256 ? 0 : kludge.sso-256);
    if (HASREGEX(_LT_GPL_META_DEBIAN, cp)) {
      lstr = "GPL-Meta";
    }
    kludge.base = NULL_STR;
  }
  if (lstr == NULL_STR && NOT_INFILE(_PHR_JYTHON_NOTGPL) && !HASTEXT(_TITLE_QT_GPL_EXCEPTION_10, 0) && !HASTEXT(_LT_OPENBSD_GPL_EXCEPTION, 0)) {
    lstr = lDebug ? "GPL(NULL)" : "GPL";
    /* A grant that names no version allows any version, unless COPYING says which */
    if (INFILE(_PHR_GPL_UNVERSIONED_GRANT) && NOT_INFILE(_PHR_GPL_COPYING_POINTER)
        && NOT_INFILE(_PHR_GPL_GRANT_VERSIONED)) {
      lstr = "GPL-1.0-or-later";
    }
  }
  return lstr;
}

/**
 * \brief Check for CPL versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *cplVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;
  /* */
#ifdef  PROC_TRACE
  traceFunc("== cplVersion()\n");
#endif  /* PROC_TRACE */
  /* */
  if (INFILE(_TITLE_CPL_10)) {
    lstr = "CPL-1.0";
  }
  else if (URL_INFILE(_URL_CPL_10)) {
    lstr = "CPL-1.0";
  }
  else if (INFILE(_TITLE_CPL_05)) {
    lstr = "CPL-0.5";
  }
  else {
    lstr = "CPL";
  }
  return lstr;
}

/**
 * \brief Name an HPND or MIT variant by its own wording
 * \return The variant name, or NULL for none
 */
static char *hpndVariant(char *filetext, int size, int isML, int isPS)
{
  if (INFILE(_PHR_HPND_SMC)) {
    return "HPND-SMC";
  }
  if (INFILE(_PHR_HPND_INRIA_IMAG)) {
    return "HPND-INRIA-IMAG";
  }
  if (INFILE(_PHR_HPND_FENNEBERG)) {
    return "HPND-Fenneberg-Livingston";
  }
  if (INFILE(_PHR_HPND_INTEL)) {
    return "HPND-Intel";
  }
  if (INFILE(_PHR_HPND_UC)) {
    return INFILE(_PHR_HPND_UC_EXPORT) ? "HPND-UC-export-US" : "HPND-UC";
  }
  if (INFILE(_PHR_HPND_DOC)) {
    return INFILE(_PHR_HPND_DOC_SELL) ? "HPND-doc-sell" : "HPND-doc";
  }
  if (INFILE(_PHR_HPND_NETREK)) {
    return "HPND-Netrek";
  }
  if (INFILE(_PHR_HPND_MERCHANTABILITY)) {
    return "HPND-merchantability-variant";
  }
  if (INFILE(_PHR_HPND_SELL_REGEXPR) && INFILE(_PHR_HPND_SELL_GRANT)) {
    return "HPND-sell-regexpr";
  }
  if (INFILE(_PHR_HPND_SELL_XSERVER)) {
    return "HPND-sell-MIT-disclaimer-xserver";
  }
  if (INFILE(_PHR_HPND_SELL_MIT_REV)) {
    return "HPND-sell-variant-MIT-disclaimer-rev";
  }
  if (INFILE(_PHR_HPND_SELL_MIT_DISCLAIMER)) {
    return "HPND-sell-variant-MIT-disclaimer";
  }
  if (INFILE(_PHR_HPND_MIT_DISCLAIMER)) {
    return "HPND-MIT-disclaimer";
  }
  if (INFILE(_PHR_ISC_VEILLARD)) {
    return "ISC-Veillard";
  }
  if (INFILE(_PHR_MIT_TESTREGEX)) {
    return "MIT-testregex";
  }
  return NULL;
}

/**
 * \brief Check for CC_BY-X versions
 * \param filetext  File content
 * \param size      File size
 * \param isML      File is HTML/XML
 * \param isPS      File is PostScript
 * \return Return license shortname
 */
char *ccVersion(char *filetext, int size, int isML, int isPS)
{
  char *lstr = NULL_STR;
  /* */
#ifdef  PROC_TRACE
  traceFunc("== ccVersion()\n");
#endif  /* PROC_TRACE */
  /* ports start with the unported name, so test them first */
  /* Ports in their own language carry only the native title */
  if (INFILE(_TITLE_CC_BY_30_AT_NATIVE)) {
    lstr = "CC-BY-3.0-AT";
  }
  else if (INFILE(_TITLE_CC_BY_30_DE_NATIVE)) {
    lstr = "CC-BY-3.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_NC_30_DE_NATIVE)) {
    lstr = "CC-BY-NC-3.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_NC_ND_30_DE_NATIVE)) {
    lstr = "CC-BY-NC-ND-3.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_NC_SA_30_DE_NATIVE)) {
    lstr = "CC-BY-NC-SA-3.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_ND_30_DE_NATIVE)) {
    lstr = "CC-BY-ND-3.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_SA_30_DE_NATIVE)) {
    lstr = "CC-BY-SA-3.0-DE";
  }
  /* These titles name no country, so the governing law decides */
  else if (INFILE(_TITLE_CC_BY_NC_SA_20_DE_NATIVE) && INFILE(_PHR_CC_GERMAN_LAW)) {
    lstr = "CC-BY-NC-SA-2.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_NC_SA_20_FR_NATIVE) && INFILE(_PHR_CC_FRENCH_LAW)) {
    lstr = "CC-BY-NC-SA-2.0-FR";
  }
  else if (INFILE(_TITLE_CC_BY_30_NL_NATIVE) && INFILE(_PHR_CC_DUTCH_LAW)) {
    lstr = "CC-BY-3.0-NL";
  }
  else if (INFILE(_TITLE_CC_BY_25_AU)) {
    lstr = "CC-BY-2.5-AU";
  }
  else if (INFILE(_TITLE_CC_BY_30_AT)) {
    lstr = "CC-BY-3.0-AT";
  }
  else if (INFILE(_TITLE_CC_BY_30_AU)) {
    lstr = "CC-BY-3.0-AU";
  }
  else if (INFILE(_TITLE_CC_BY_30_DE)) {
    lstr = "CC-BY-3.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_30_IGO)) {
    lstr = "CC-BY-3.0-IGO";
  }
  else if (INFILE(_TITLE_CC_BY_30_NL)) {
    lstr = "CC-BY-3.0-NL";
  }
  else if (INFILE(_TITLE_CC_BY_30_US)) {
    lstr = "CC-BY-3.0-US";
  }
  else if (INFILE(_TITLE_CC_BY_NC_30_DE)) {
    lstr = "CC-BY-NC-3.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_NC_ND_30_DE)) {
    lstr = "CC-BY-NC-ND-3.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_NC_ND_30_IGO)) {
    lstr = "CC-BY-NC-ND-3.0-IGO";
  }
  else if (INFILE(_TITLE_CC_BY_NC_SA_20_DE)) {
    lstr = "CC-BY-NC-SA-2.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_NC_SA_20_FR)) {
    lstr = "CC-BY-NC-SA-2.0-FR";
  }
  else if (INFILE(_TITLE_CC_BY_NC_SA_20_UK)) {
    lstr = "CC-BY-NC-SA-2.0-UK";
  }
  else if (INFILE(_TITLE_CC_BY_NC_SA_30_DE)) {
    lstr = "CC-BY-NC-SA-3.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_NC_SA_30_IGO)) {
    lstr = "CC-BY-NC-SA-3.0-IGO";
  }
  else if (INFILE(_TITLE_CC_BY_ND_30_DE)) {
    lstr = "CC-BY-ND-3.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_SA_20_UK)) {
    lstr = "CC-BY-SA-2.0-UK";
  }
  else if (INFILE(_TITLE_CC_BY_SA_21_JP)) {
    lstr = "CC-BY-SA-2.1-JP";
  }
  else if (INFILE(_TITLE_CC_BY_SA_30_AT)) {
    lstr = "CC-BY-SA-3.0-AT";
  }
  else if (INFILE(_TITLE_CC_BY_SA_30_DE)) {
    lstr = "CC-BY-SA-3.0-DE";
  }
  else if (INFILE(_TITLE_CC_BY_SA_30_IGO)) {
    lstr = "CC-BY-SA-3.0-IGO";
  }
  /*
   * Creative Commons Attribution-ShareAlike
   */
  else if (INFILE(_TITLE_CC_BY_SA_10) || URL_INFILE(_URL_CC_BY_SA_10)) {
    lstr = "CC-BY-SA-1.0";
  }
  else if (INFILE(_TITLE_CC_BY_SA_20) || URL_INFILE(_URL_CC_BY_SA_20)) {
    lstr = "CC-BY-SA-2.0";
  }
  else if (INFILE(_TITLE_CC_BY_SA_25) || URL_INFILE(_URL_CC_BY_SA_25)) {
    lstr = "CC-BY-SA-2.5";
  }
  else if (INFILE(_TITLE_CC_BY_SA_30) || URL_INFILE(_URL_CC_BY_SA_30)) {
    lstr = "CC-BY-SA-3.0";
  }
  else if (INFILE(_PHR_CC_BY_SA_30)) {
    lstr = "CC-BY-SA-3.0";
  }
  else if (INFILE(_TITLE_CC_BY_SA_40) || URL_INFILE(_URL_CC_BY_SA_40)) {
    lstr = "CC-BY-SA-4.0";
  }
  else if (URL_INFILE(_URL_CC_BY_SA_20)) {
    lstr = "CC-BY-SA-2.0";
  }
  else if (INFILE(_TITLE_CC_BY_SA) || URL_INFILE(_URL_CC_BY_SA)) {
    lstr = lDebug ? "CCA-SA(1)" : "CC-BY-SA";
  }
  /*
   * Creative Commons Attribution-NonCommercial-ShareAlike
   */
  else if (INFILE(_TITLE_CC_BY_NC_SA_40) || URL_INFILE(_URL_CC_BY_NC_SA_40)) {
    lstr = "CC-BY-NC-SA-4.0";
  }
  else if (INFILE(_TITLE_CC_BY_NC_SA_30) || URL_INFILE(_URL_CC_BY_NC_SA_30)) {
    lstr = "CC-BY-NC-SA-3.0";
  }
  else if (INFILE(_TITLE_CC_BY_NC_SA_25) || URL_INFILE(_URL_CC_BY_NC_SA_25)) {
    lstr = "CC-BY-NC-SA-2.5";
  }
  else if (INFILE(_TITLE_CC_BY_NC_SA_20) || URL_INFILE(_URL_CC_BY_NC_SA_20)) {
    lstr = "CC-BY-NC-SA-2.0";
  }
  else if (INFILE(_TITLE_CC_BY_NC_SA_10) || URL_INFILE(_URL_CC_BY_NC_SA_10)) {
    lstr = "CC-BY-NC-SA-1.0";
  }
  /*
   * Creative Commons NonCommercial NoDerivs
   */
  else if (INFILE(_TITLE_CC_BY_NC_ND_40) || URL_INFILE(_URL_CC_BY_NC_ND_40)) {
    lstr = "CC-BY-NC-ND-4.0";
  }
  else if (INFILE(_TITLE_CC_BY_NC_ND_30) || INFILE(_TITLE_CC_BY_NC_ND_30_1) || URL_INFILE(_URL_CC_BY_NC_ND_30)) {
    lstr = "CC-BY-NC-ND-3.0";
  }
  else if (INFILE(_TITLE_CC_BY_NC_ND_25) || INFILE(_TITLE_CC_BY_NC_ND_25_1) || URL_INFILE(_URL_CC_BY_NC_ND_25)) {
    lstr = "CC-BY-NC-ND-2.5";
  }
  else if (INFILE(_TITLE_CC_BY_NC_ND_20) || INFILE(_TITLE_CC_BY_NC_ND_20_1) || URL_INFILE(_URL_CC_BY_NC_ND_20)) {
    lstr = "CC-BY-NC-ND-2.0";
  }
  else if (INFILE(_TITLE_CC_BY_NC_ND_10) || INFILE(_TITLE_CC_BY_NC_ND_10_1) || INFILE(_TITLE_CC_BY_NC_ND_10_2) || URL_INFILE(_URL_CC_BY_NC_ND_10)) {
    lstr = "CC-BY-NC-ND-1.0";
  }
  /*
   * Creative Commons NonCommercial
   */
  else if (INFILE(_TITLE_CC_BY_NC_40) || URL_INFILE(_URL_CC_BY_NC_40)) {
      lstr = "CC-BY-NC-4.0";
  }
  else if (INFILE(_TITLE_CC_BY_NC_30) || URL_INFILE(_URL_CC_BY_NC_30)) {
      lstr = "CC-BY-NC-3.0";
  }
  else if (INFILE(_TITLE_CC_BY_NC_25) || URL_INFILE(_URL_CC_BY_NC_25)) {
      lstr = "CC-BY-NC-2.5";
  }
  else if (INFILE(_TITLE_CC_BY_NC_20) || URL_INFILE(_URL_CC_BY_NC_20)) {
      lstr = "CC-BY-NC-2.0";
  }
  else if (INFILE(_TITLE_CC_BY_NC_10) || URL_INFILE(_URL_CC_BY_NC_10)) {
      lstr = "CC-BY-NC-1.0";
  }
  /*
   * Creative Commons Attribution-NoDerivatives
   */
  else if (INFILE(_TITLE_CC_BY_ND_40) || URL_INFILE(_URL_CC_BY_ND_40)) {
      lstr = "CC-BY-ND-4.0";
  }
  else if (INFILE(_TITLE_CC_BY_ND_30) || URL_INFILE(_URL_CC_BY_ND_30)) {
      lstr = "CC-BY-ND-3.0";
  }
  else if (INFILE(_TITLE_CC_BY_ND_25) || URL_INFILE(_URL_CC_BY_ND_25)) {
      lstr = "CC-BY-ND-2.5";
  }
  else if (INFILE(_TITLE_CC_BY_ND_20) || URL_INFILE(_URL_CC_BY_ND_20)) {
      lstr = "CC-BY-ND-2.0";
  }
  else if (INFILE(_TITLE_CC_BY_ND_10) || URL_INFILE(_URL_CC_BY_ND_10)) {
    lstr = "CC-BY-ND-1.0";
  }
  /*
   * Creative Commons Attribution
   */
  else if (INFILE(_TITLE_CC_BY_10) || URL_INFILE(_URL_CC_BY_10)) {
    lstr = "CC-BY-1.0";
  }
  else if (INFILE(_TITLE_CC_BY_20) || URL_INFILE(_URL_CC_BY_20)) {
    lstr = "CC-BY-2.0";
  }
  else if (INFILE(_TITLE_CC_BY_25) || URL_INFILE(_URL_CC_BY_25)) {
    lstr = "CC-BY-2.5";
  }
  else if (INFILE(_TITLE_CC_BY_30) || URL_INFILE(_URL_CC_BY_30)) {
    lstr = "CC-BY-3.0";
  }
  else if (INFILE(_PHR_CC_BY_40) || INFILE(_TITLE_CC_BY_40) || URL_INFILE(_URL_CC_BY_40)) {
    lstr = "CC-BY-4.0";
  }
  /*
   * Creative Commons CC0
   */
  else if (INFILE(_TITLE_CC0_10_2)) {
    lstr = lDebug ? "CC0(2)" : "CC0-1.0";
  }
  else if (INFILE(_PHR_CC0_2)) {
    lstr = lDebug ? "CC0(2)" : "CC0-1.0";
  }
  else if (URL_INFILE(_URL_CC0)) {
    lstr = lDebug ? "CC0(URL)" : "CC0-1.0";
  }
  else if (URL_INFILE(_URL_CC_PDDC)) {
    lstr = lDebug ? "CC(PD)" : "CC-PDDC";
    pd = 1;
  }
  else if (INFILE(_TITLE_CCPL)) {
    INTERESTING("CCPL");
  }
  else if (INFILE(_TITLE_CC_BY) && NOT_INFILE(_TITLE_CC_RESTRICTED)) {
    lstr = lDebug ? "CCA(1)" : "CC-BY";
  }
  else {
    /* unidentified Creative Commons: report the family, not CC-BY */
    lstr = lDebug ? "CCA(def)" : "CCPL";
  }
  lmem[_fCCBY] = 1;
  return lstr;
}

/**
 * \brief Check for the presence of a phrase in a file by first searching for
 * the search key provided.
 *
 * Cache the search results of, as we are very likely to be looking up the
 * same word/phrase again.
 *
 * @param index index of the phrase to be searched for
 * @param filetext the text to search
 * @param size the size of file
 * @param isML Is HTML/XML file?
 * @param isPS Is postscript file?
 * @param qtype ??
 *
 * @return int ?? 0 means ??
 */
int findPhrase(int index, char *filetext, int size, int isML, int isPS,
    int qType)
{
  char *ptr = NULL_STR;
  char *q = ltsr+index;
  char *cp = 0;
  int ret;
  int i;
  int j;
  int n;
  int wordMatch = 0;
  int metaKludge = 0;
  int saved = 0;
  int sso;
  int seo;
  item_t *sp;
  item_t *op;
  list_t *lp;
  licText_t *ltp;
#ifdef  PARSE_STOPWATCH
  DECL_TIMER;     /* timer declaration */
  char timerName[64];
#endif  /* PARSE_STOPWATCH */

#if defined(PROC_TRACE) || defined(PHRASE_DEBUG) || defined(DOCTOR_DEBUG)
  traceFunc("== findPhrase(%d, %p, %d, %d, %d, %d)\n", index, filetext,
      size, isML, isPS, qType);
  traceFunc("... (regex) \"%s\"\n", _REGEX(index));
  traceFunc("... (seed) \"%s\"\n", _SEED(index));
#endif  /* PROC_TRACE || PHRASE_DEBUG || DOCTOR_DEBUG */

  ltp = licText + index;                    /* &licText[index] */
  if (ltp->tseed == NULL_STR) {
    LOG_FATAL("Regex #%d not suitable for findPhrase()", index)
              Bail(-__LINE__);
  }
  *q |= LTSR_SMASK;                       /* init: tested, no match */
#ifdef  PARSE_STOPWATCH
  (void) sprintf(timerName, "findPhrase(%03d): ", index);
  START_TIMER;
#endif  /* PARSE_STOPWATCH */
#if     (DEBUG > 5)
  printf("findPhrase: firstword[%d] == \"%s\", used = %d\n", index,
      ltp->tseed, searchList.used);
#endif  /* DEBUG > 5 */
  /*
   * See if the first-word of the requested entry has been searched
   * previously.  The entry we get from listGetItem() refCount (val) field is:
   *      =0 if this is the first search for this word (non-zero == "seen it"!)
   *      <0 if the word was NOT FOUND
   *      >0 if we have doctored-text results cached
   */
  if ((sp = listGetItem(&searchList, ltp->tseed)) == NULL_ITEM) {
    LOG_FATAL("search cache")
              Bail(-__LINE__);
  }
  if (sp->refCount < 0) {         /* tseed not found in text */
    sp->refCount--;
#ifdef  PARSE_STOPWATCH
    END_TIMER;      /* stop the timer */
    (void) strcat(timerName, "Cache-NO - ");
    (void) strcat(timerName, ltp->tseed);
    PRINT_TIMER(timerName, 0);
#endif  /* PARSE_STOPWATCH */
    return(0);
  }
  else if (sp->refCount == 0) {   /* e.g., first occurence */

    /*
     * Since this is the first search of this word, see if it's in the text.
     * NOTE: getInstances() returns a pointer to static (non-allocated) storage
     */
    if ((cur.nLines) <= 5) {
      i = 1;
      j = 2;
    } else if ((size / cur.nLines) <= 10) {
      i = 2;
      j = 4;
    } else {
      i = 3;
      j = 6;
    }

    /* change to not get record offsets since there is a good sized memory
     leak in that code */
    //ptr = getInstances(filetext, size, i, j, sp->str, YES);
    ptr = getInstances(filetext, size, i, j, sp->str, NO);

    if (ptr == NULL_STR) {
      sp->refCount = -1;
      /* sp->buf = NULL_STR; */
#ifdef  PARSE_STOPWATCH
      END_TIMER;      /* stop the timer */
      (void) strcat(timerName, "tseed-NO - ");
      (void) strcat(timerName, ltp->tseed);
      PRINT_TIMER(timerName, 0);
#endif  /* PARSE_STOPWATCH */
      return(0);      /* known !match */
    }
    sp->buf = copyString(ptr, "paragraph");
#ifdef  MEMSTATS
    printf("... adding %d bytes (search-lookup: \"%s\")\n",
        strlen(sp->buf), sp->str);
#endif  /* MEMSTATS */
    /*
     * If the search-seed and regex are the same, we found what we're looking
     * for.  Else, use doctorBuffer() to strip out punctuation, XML/HTML
     * directives, etc.
     */
#ifdef  PARSE_STOPWATCH
    START_TIMER;
#endif  /* PARSE_STOPWATCH */
#ifdef  DOCTOR_DEBUG
    printf(" ... doctoring buffer for \"%s\"\n", sp->str);
#endif  /* DOCTOR_DEBUG */
    (void) doctorBuffer(sp->buf, isML, isPS, NO);
#ifdef  PARSE_STOPWATCH
    RESET_TIMER;
    (void) sprintf(timerName, "... doctor(%03d): %s (%d)",
        index, ltp->tseed, strlen(sp->buf));
    PRINT_TIMER(timerName, 0);
#endif  /* PARSE_STOPWATCH */
  }
  sp->refCount++;                 /* incr ref-count for this seed */
  /*
   * We need populate the list of "paragraph matches" with offsets in the
   * doctored-up buffers; this seems the best place to do it.
   */
  op = listGetItem(&cur.offList, sp->str);
  if (op->nMatch <= 0) {
    LOG_FATAL("File-offset list, nMatch(%s): bad entry", sp->str)
              Bail(-__LINE__);
  }
#if     DEBUG>5
  printf("matches for key \"%s\": %d\n", sp->str, op->nMatch);
#endif  /* DEBUG>5 */
  n = strlen(sp->buf);
  lp = (list_t *)op->bList;
  if ((lp) && (lp->items[0].bDocLen == 0)) {
    if (op->nMatch == 1) {
      lp->items[0].bDocLen = n;
    } else {
      ptr = sp->buf;
      i = j = 0;      /* i is index, j is total offset */
      while (strGrep(" xyzzy ", ptr, REG_ICASE)) {
        lp->items[i++].bDocLen = j + cur.regm.rm_so;
        ptr += cur.regm.rm_eo;
        j += (cur.regm.rm_eo + 7);   /* strlen(" xyzzy ") */
      }
      lp->items[i].bDocLen = n + 7;     /* last paragraph */
    }
  }
  if  (ltp->tseed == ltp->regex) {        /* e.g., regex IS seed/key */
    wordMatch++;
    ret = 1;
  } else {
    metaKludge = ((qType == 2) && (index == _LT_GPLref1));
    if (metaKludge || qType == 4) {
      saved = 1;
      gl.flags |= FL_SAVEBASE;
    }
    ret = HASREGEX_RI(index, sp->buf);
    if (saved) {
      if (ret) {
        kludge.base = cur.matchBase;
        kludge.sso = cur.regm.rm_so;
        kludge.seo = cur.regm.rm_eo;
      }
      gl.flags &= ~FL_SAVEBASE;
    }
  }
  sso = cur.regm.rm_so;            /* do NOT modify this!! */
  seo = cur.regm.rm_eo;            /* ... or this, either! */
  if (ret && !wordMatch) {
    *q = LTSR_YES;  /* remember this "yes" search result */

    /*
     * VERY low-level string-search kludges happen here.  This is VERY ugly!!
     *****
     * If we used idxGrep to search for "GPL" in a "doctored" buffer, we do NOT
     * want to match "lesser GPL" or "library GPL" in our searches (it's the
     * wrong license name/title).  Unfortunately, two aliases for LGPL are
     * exactly those above.  If we match "GPL" with a wildcard preceeding it, it
     * JUST MIGHT BE those words.  Rather than perform 2 exclusionary searches
     * one for "lesser gpl" and another for "library gpl", look here and if we
     * find it, (ugh) KLUDGE the return value to indicate "no match"...
     *****
     * However, since it's here, it's now extensible.  Next search-string kludge
     * (that cannot be quickly fixed via changing a regex) should be number 2.
     * Just make a new macro (defined above parseLicenses), ala GPL_INFILE().
     */
    if ((qType > 0) && !wordMatch) {
      if ((qType > 4) || (qType < 0)) {
        LOG_FATAL("Unknown string-search kludge %d", qType)
                Bail(-__LINE__);
      }
      /*
       * Special filter #1: over-write matched text with commas -- this choice is
       * significant because doctorBuffer() ensures 'stripped' text has no commas
       */
      if (qType == 1) {       /* destroy text-match */
        cp = sp->buf+seo;
        ptr = sp->buf+sso;
        ltsr[index] = 0;        /* reset search cache */
        while (ptr <= cp) {
          *ptr++ = ',';
        }
#ifdef  DEBUG
        if (lDiags) {
          printf("Now, buf %p contains:\n%s\n",
              sp->buf, (char *)sp->buf);
        }
#endif  /* DEBUG */
        /*
         * Special filter #2: various checks to make sure LGPL/GFDL/GPL license
         * references are not confused -- they CAN look quite similar.  Specifically
         * we don't want to confuse a SINGLE reference to the LGPL as a reference to
         * the GPL.  BUT -- sometimes references to BOTH are in the same file.
         */
      }
      if ((qType == 2) &&
          HASREGEX(_TEXT_LGPL_NOT_GPL, sp->buf+sso) &&
          !HASREGEX(_TEXT_GPL_NOT_LGPL, sp->buf+sso) &&
          NOT_INFILE(_TEXT_LGPL_DETAILS) &&
          NOT_INFILE(_TEXT_LICSET)) {
        if (lDiags) {
          printf("... \"GPL\" -> LGPL (%d)\n",
              index);
        }
        ltsr[_TEXT_LGPL_NOT_GPL] = LTSR_YES;
        ret = 0;
        *q = LTSR_NO;   /* oops, make that a "no" */
      } else if ((qType == 2) &&
          HASREGEX(_TEXT_GFDL_NOT_GPL, sp->buf+sso)) {
        if (lDiags) {
          printf("... \"GPL\" -> GFDL (%d)\n",
              index);
        }
        ltsr[_TEXT_GFDL_NOT_GPL] = LTSR_YES;
        ret = 0;
        *q = LTSR_NO;
      } else if ((index == _LT_GPL3ref) && (qType == 2)) {
        if (HASREGEX(_PHR_QEMU_NOT_GPLV3, sp->buf+sso)) {
          if (lDiags) {
            printf("... \"GPL\" -> QEMU\n");
          }
          ltsr[_PHR_QEMU_NOT_GPLV3] = LTSR_YES;
          ret = 0;
          *q = LTSR_NO;
        } else if (INFILE(_PHR_SCF_HOWTO)) {
          if (lDiags) {
            printf("... SCF-Howto\n");
          }
          ret = 0;
          *q = LTSR_NO;
        } else if (HASREGEX(_TEXT_DRBD_NOT_GPL3, sp->buf)) {
          if (lDiags) {
            printf("... mysgl/DRBD\n");
          }
          ltsr[_TEXT_DRBD_NOT_GPL3] = LTSR_YES;
          ret = 0;
          *q = LTSR_NO;
        }
#ifdef  GPLV2_BEATS_GPLV3
        else if (strNbuf(sp->buf+sso, "version 2")) {
          if (sp->buf + sso + cur.regm.rm_eo <
              sp->buf + seo) {
            if (lDiags) {
              printf("... v%c!\n", *cp);
            }
            ret = 0;
            *q = LTSR_NO;
          }
        }
#endif  /* GPLV2_BEATS_GPLV3 */
      } else if ((index == _PHR_GPL3_OR_LATER) &&
          (qType == 2) &&
          strNbuf(sp->buf+sso, "v2 ")) {
        if (lDiags) {
          printf("... v2 and version 3\"\n");
        }
        ret = 0;
        *q = LTSR_NO;
      } else if ((index == _PHR_GPL3_OR_LATER) &&
          (qType == 2) &&
          HASREGEX(_TEXT_NOT_GPLV3_DRAFT, sp->buf+sso)) {
        if (lDiags) {
          printf("... exclude \"GPLv3 draft\"\n");
        }
        ltsr[_TEXT_NOT_GPLV3_DRAFT] = LTSR_YES;
        ret = 0;
        *q = LTSR_NO;
      } else if ((index == _PHR_GPL3_ONLY) &&
          (qType == 2) &&
          HASREGEX(_TEXT_NOT_LIBSTDC, sp->buf+sso)) {
        if (lDiags) {
          printf("... exclude libstdc vers\"\n");
        }
        ltsr[_TEXT_NOT_LIBSTDC] = LTSR_YES;
        ret = 0;
        *q = LTSR_NO;
      }
      /*
       * POSIX regex matches the longest string possible, and a '3' can follow a
       * "version 2 or later phrase" -- we want to match the '2'. "Vim" has this:
       *****
       *    e) When the GNU General Public License (GPL) applies to the changes,
       *       you may distribute the modified code under the GNU GPL version 2 or
       *       any later version.
       * 3) A message must be added, at least in the output of the ":version"
       *    command and in the intro screen, such that the user ...
       *****
       * So... if there's a NUMBER (!= '3') between the word "version" and the
       * end-of-match (at sp->buf+seo), that matches the number AND NOT the 3.
       */
      else if ((qType == 2) &&
          ((index == _PHR_GPL3_ONLY) || (index == _PHR_LGPL3_ONLY))) {
        if (strNbuf(sp->buf+sso, "version") ||
            strNbuf(sp->buf+sso, "v3")) {
          cp = sp->buf + cur.regm.rm_eo;
        } else {
          cp = sp->buf + seo;       /* "nil" loop */
        }
        for (ptr = sp->buf+seo; cp < ptr; cp++) {
          /* the 0 of "3.0" is the same version */
          if (*cp == '0' && cp - 1 >= (char *) sp->buf
              && (*(cp - 1) == '3' || (cp - 2 >= (char *) sp->buf && *(cp - 2) == '3' && !isalnum(*(cp - 1))))) {
            continue;
          }
          if (isdigit(*cp) && *cp != '3') {
            if (lDiags) {
              printf("... vers %c!\n",
                  *cp);
            }
            ret = 0;
            *q = LTSR_NO;
            break;
          }
        }
      } else if (index == _PHR_FSF_V3_ONLY && qType == 2) {
        if (strNbuf(sp->buf+sso, "version")) {
#ifdef  GPLV2_BEATS_GPLV3
          ptr = sp->buf + sso + cur.regm.rm_so + 7;
#endif  /* GPLV2_BEATS_GPLV3 */
          cp = strchr(sp->buf+sso, '3');
          if (strncasecmp(cp, "3 tlb", 5) == 0) {
            if (lDiags) {
              printf("... v3 tlb\n");
            }
            ret = 0;
            *q = LTSR_NO;
          }
#ifdef  GPLV2_BEATS_GPLV3
          else if ((*ptr == ' ') && (*(ptr+1) == '2')) {
            if (lDiags) {
              printf("... v2, !v3\n");
            }
            ret = 0;
            *q = LTSR_NO;
          }
#endif  /* GPLV2_BEATS_GPLV3 */
        }
        else if (strNbuf(sp->buf+sso, "v3")) {
          cp = sp->buf + sso + cur.regm.rm_so;
          if (strncasecmp(cp-4, "arm ", 4) == 0) {
            if (lDiags) {
              printf("... arm v3\n");
            }
            ret = 0;
            *q = LTSR_NO;
          } else if (strncasecmp(cp, "v3020 ",
              6) == 0) {
            if (lDiags) {
              printf("... v3020\n");
            }
            ret = 0;
            *q = LTSR_NO;
          }
        }
      } else if ((index == _LT_LGPL_OR) &&
          (strncasecmp(sp->buf+sso, "or fitness f", 12) == 0)) {
        if (lDiags) {
          printf("... merch-or-fitness\n");
        }
        ret = 0;
        *q = LTSR_NO;
      } else if ((index == _LT_GPLref1) &&
          (qType == 2) &&
          INFILE(_PHR_LIC_CHANGE)) {
        if (lDiags) {
          printf("... exclude lic-change\"\n");
        }
        ret = 0;
        *q = LTSR_NO;
      } else if ((qType == 2) && (sso > 4)) {
        cp = sp->buf+sso-4;
        if (strncasecmp(cp, "not ", 4) == 0) {
          if (lDiags) {
            printf("... NOT l?gpl-ish\n");
          }
          ret = 0;
          *q = LTSR_NO;   /* "no" */
        }
      } else if (qType == 3 && INFILE(_PHR_ARTISTIC_DESC1)) {
        /*
        Special filter #3: match specific versions of Perl
        references, but not all
         */
        if (lDiags) {
          printf("... exclude artistic defn\"\n");
        }
        ret = 0;
        *q = LTSR_NO;
      } else if (qType == 4) {
        /*
        Special filter #4: look for a numerical version
        number IFF NOT IN a  string of (at least) 4 numerical
        characters (signifying a year/datestamp)
         */
        char *x;
        x = cp = cur.matchBase + sso;
        ptr = cp - (sso < 100 ? sso : 100);
        while (!isdigit(*cp)) {
          cp++;
        }
        if (isdigit(*(cp+1)) && isdigit(*(cp+2)) && isdigit(*(cp+3))) {
          if (lDiags) {
            printf("... don't want year\n");
          }
          ret = 0;
          *q = LTSR_NO;
        } else if (HASREGEX(_TEXT_GNU_HELLO_23, ptr)) {
          if (lDiags) {
            printf("... gnu example\n");
          }
          ret = 0;
          *q = LTSR_NO;
        }
#ifdef  GPLV2_BEATS_GPLV3
        else if (strncasecmp(x-5, "v2 or ", 5) == 0) {
          if (lDiags) {
            printf("... v2 or v3\n");
          }
          ret = 0;
          *q = LTSR_NO;
        }
#endif  /* GPLV2_BEATS_GPLV3 */
        /*
         * Special case - don't know where better to look for this... other strings
         * match TEXT_GPLV3 and should be filtered.  This should be a fairly low
         * frequency check.
         */
        else if (index == _TEXT_GPLV3) {
          x = cur.matchBase + seo;
          if (isdigit(*x) && *x != '0') {
            if (lDiags) {
              printf("... v3#!0\n");
            }
            ret = 0;
            *q = LTSR_NO;
          }
        }
      }
    }
#if     (DEBUG > 5)
    printf(">>===> \"%s\"\n", ltp->regex);
#endif  /* DEBUG > 5 */
  }
#ifdef  PARSE_STOPWATCH
  END_TIMER;      /* stop the timer */
  (void) sprintf(timerName, "findPhrase(%03d): RET=%d (%s:%d)", index,
      ret, ltp->tseed, strlen(sp->buf));
  PRINT_TIMER(timerName, 0);
#endif  /* PARSE_STOPWATCH */
  if (lDiags && ret) {
    printRegexMatch(index, NO);
    /* locateRegex(filetext, op, index, size, sso, seo); */
  }
  return(ret);
}

/**
 * \brief Locate a regex in a given file
 *
 * Function first looks in raw text, then goes for doctored buffer if not found
 * in the file.
 *
 * Save location using saveRegexLocation()
 * \param text  Raw file to check
 * \param op    List
 * \param index Index of regex
 * \param size  Size of file
 * \param sso   Match start
 * \param seo   Match end
 */
void locateRegex(char *text, item_t *op, int index, int size, int sso, int seo)
{
  int i;
  int j;
  int n;
  int off;
  int len;
  item_t *sp;
  list_t *lp = (list_t *)op->bList;
  char *cp;
  char *ptr;
  char *start;
  char save;

#if defined(PROC_TRACE) || defined(PHRASE_DEBUG)
  traceFunc("== locateRegex(%p, %p, %d, %d, %d, %d)\n", text, op, index,
      size, sso, seo);
#endif  /* PROC_TRACE || PHRASE_DEBUG */

  /*
   * First step, simplest case - try to locate the regex in the file.  It
   * *might* be that easy (but not very often, it turns out).
   */
  if (idxGrep(index, text, REG_ICASE|REG_EXTENDED)) {
    saveRegexLocation(index, cur.regm.rm_so,
        cur.regm.rm_eo - cur.regm.rm_so, YES);
    return;
  }
  /*
   * Regex is not directly in the raw text file, so now we need to try to
   * map a location from a 'doctored buffer' to a location in the original
   * text file.  Not impossible, yet not overly straight-forward.
   */
#ifdef  DEBUG
  listDump(lp, NO);
  printf("Doc-buffer match @ %d:%d\n", sso, seo);
  printf("Possible \"%s\" entries to search: %d (%d)\n", op->str,
      op->nMatch, lp->used);
  for (n = i = 0; (sp=listIterate(lp)); i++) {
    printf("Ent[%d]: bDocLen %d (len %d) == file %d+%d (%d)\n",
        i, sp->bDocLen, (sp->bDocLen)-n, sp->bStart, sp->bLen,
        sp->bStart+sp->bLen);
    n = sp->bDocLen;
  }
#endif  /* DEBUG */
  /*
   * At this point, the matched phrase should be bounded by {sso} and {seo}
   * as offsets within the doctored buffer we're scanning.  We also have a
   * mapping of offsets within the doctored buffer to more-or-less where it
   * exists in the original (raw text) file -- so go find it.  Walk through the
   * offsets-list; the entry with the LOWEST end-of-doctored-buffer offset
   * exceeding the value of 'sso' IS the paragraph where we found the regex.
   */
  i = -1;
  j = -1;
  n = 0;
  while ((sp = listIterate(lp))) {
    if (sso > sp->bDocLen) {
      n = sp->bDocLen;
      continue;
    }
    i = sp->bStart;
    j = sp->bLen;
#ifdef  DEBUG
    printf("sso(%d), limit(%d), Possible: @%d+%d\n", sso,
        sp->bDocLen, i, j);
#endif  /* DEBUG */
    listIterationReset(lp);
    break;
  }
  if (i < 0) {    /* something is wrong... */
    LOG_FATAL("Cannot map reduced-text to raw file contents (#%d)", index)
              Bail(-__LINE__);
  }
  /*
   * Remember, the length of text matched in the doctored-buffer will likely
   * not match the length of the "same" (unmodified) text in the raw file!
   * And, an offset within the doctored buffer CANNOT be any larger than the
   * corresponding text segment in the raw file (we only _remove_ characters).
   * Next, find the last occurrence (in the raw file) of the last word in
   * the license-footprint
   */
  sso -= n;
  seo -= n;
  off = i + sso;
  len = j - sso;
#ifdef  DEBUG
  printf("WINDOW-first: offset %d, len %d\n", off, len);
#endif  /* DEBUG */
  /*printf("BUF: %s\n", sp->buf);*/
  start = _REGEX(index);
  cp = start + licSpec[index].text.csLen - 1; /* 'end' of regex */
#ifdef  DEBUG
  printf("EO-Regex, cp == '%c'\n", *cp);
#endif  /* DEBUG */
  n = 0;
  while (*cp == ' ') {
    cp--;
  }
  while ((n == 1) || ((cp != start) && (*cp != ' ') && (*cp != ')') &&
      (*cp != '}'))) {
    if (*cp == ']') {
      n = 1;
    } else if (*cp == '[') {
      n = 0;
    }
    if (cp == _REGEX(index)) {
      cp = ":no:match";
      break;
    }
    cp--;
  }
  if (*cp == ')') {
    cp--;
    n = 1;
    while (n) {
      if (*cp == '(') {
        n--;
      } else if (*cp == ')') {
        n++;
      }
      /*printf("'%c' -- n %d\n", *cp, n);*/
      if (cp != start) {
        cp--;
      }
    }
    while ((cp != start) && (*cp != ' ') && (*cp != '.') && (*cp != ')')
        && (*cp != ']') && (*cp != '}')) {
      /*printf("skip '%c'...\n", *cp);*/
      cp--;
    }
#ifdef  DEBUG
    printf("_END_@%ld '%c'\n", cp-_REGEX(index), *cp);
#endif  /* DEBUG */
  }
  if (cp != start) {
    if (*cp != '.') {
      cp++;
    }
    if ((*cp == '?') || (*cp == '+')) {
      cp++;
    }
  }
  ptr = sp->buf + sso;
  i = j = 0;
#ifdef  DEBUG
  printf("SEARCH @foot is now \"%s\"\n", cp);
#endif  /* DEBUG */
  while (strGrep(cp, ptr, REG_ICASE|REG_EXTENDED)) {
    i++;
    ptr += cur.regm.rm_eo;
    j += cur.regm.rm_eo;
#ifdef  DEBUG
    printf("Found match (%d bytes) @ offset %d (%d tot)\n",
        cur.regm.rm_eo - cur.regm.rm_so, cur.regm.rm_so, j);
#endif  /* DEBUG */
  }
#ifdef  DEBUG
  printf("Total # of matches == %d\n", i);
#endif  /* DEBUG */
  if (i && j) {
    len = j;
#ifdef  DEBUG
    printf("WINDOW-adjst: offset %d, len %d\n", off, len);
#endif  /* DEBUG */
  } else {
    Assert(NO, "Regex \"%s\" (foot-end) not in raw text", cp);
  }
  /*
   * Then, find the first occurrence (in the raw file) of the first word
   * in the license-footprint; the exception here is that if the "last word"
   * turned out to be the entire regex, then the "first word" will be, too.
   */
  if (cp != start) {
    cp = _REGEX(index);
    j = 1;
#ifdef  DEBUG
    printf("BO-Regex, cp == '%c'\n", *cp);
#endif  /* DEBUG */
    while (*cp == ' ') {
      cp++;
    }
    while (*cp && (*cp != ' ') && (*cp != '.') && (*cp != '(') &&
        (*cp != '{')) {
      if (*cp == '[') {
        if (*(cp + 1) == '^') {
          j = 0;
        }
        while (*cp && (*cp != ']')) {
          cp++;
        }
        if (*(cp+1) && (*(cp+1) == '?')) {
          cp++;
        }
        if (j) {
          cp++;
          break;
        }
      }
      cp++;
    }
    if (*cp == '(') {
      /*printf("Start@%d '%c'\n", cp-_REGEX(index), *cp);*/
      for (n = 1, cp++; n; cp++) {
        /*printf("... '%c'\n", *cp);*/
        if ((*cp == '(') && (*(cp-1) != '\\')) {
          n++;
        } else if ((*cp == ')') && (*(cp-1) != '\\')) {
          n--;
        }
      }
      while (*cp && (*cp != ' ') && (*cp != '.') && (*cp != '(') &&
          (*cp != '[')) {
        cp++;
      }
      /*printf("_END_@%d '%c'\n", cp-_REGEX(index), *cp);*/
    }
    if ((*cp == '?') ||
        (*cp == '+') ||
        ((*cp == '.') && (*(cp-1) == '\\'))) {
      cp++;
    }
    if (*cp) {
      save = *cp;
      *cp = NULL_CHAR;
#ifdef  DEBUG
      printf("SEARCH @head is now \"%s\"\n", _REGEX(index));
#endif  /* DEBUG */
      ptr = sp->buf+sso;
      if (strGrep(_REGEX(index), ptr,
          REG_ICASE|REG_EXTENDED)) {
        len -= cur.regm.rm_so;
        off += cur.regm.rm_so;
      } else {
        LOG_NOTICE("Regex \"%s\" (foot-start) not in raw text", _REGEX(index));
      }
      *cp = save;     /* restore to original text */
    }
#ifdef  DEBUG
    else {
      LOG_NOTICE("Nothing to trim from the front (*cp == NULL)");
    }
#endif  /* DEBUG */
  }
#ifdef  DEBUG
  else {
    printf("Hey, last-word IS the entire regex!\n");
  }
#endif  /* DEBUG */
  saveRegexLocation(index, off, len, YES);
#ifdef  DEBUG
  printf("WINDOW-FINAL: offset %d, len %d\n", off, len);
#endif  /* DEBUG */
  /*
   * At this point, the window is as small as we can (reasonably) make it,
   * given that we mundged the original file-text and didn't make a complete
   * map of every character.  The variable off contains the start of the
   * window (the absolute offset within the raw file) and the variable len
   * contains the length of the text window.
   *****
   * DON'T FORGET that some license-footprints are determined merely by
   * searching for a string in the raw-text file (calling idxGrep()), e.g.,
   * not using the doctored buffers.  See fileHasPatt() for details.
   *****
   * And finally, note how the list of entries matched (in 'whereList') is
   * manipulated -- see the very bottom of "addRef()".
   */
  if ((off + len) > size) {
    LOG_FATAL("off %d + len %d (== %d) exceeds filesize %d!", off, len, off + len, size);
    Bail(-__LINE__);
  }
  return;
}

/**
 * \brief Save a regex in whereList
 * \param index     Index of the regex
 * \param offset    Regex match start
 * \param length    Regex match length
 * \param saveCache Set YES to save in whChacheList
 */
void saveRegexLocation(int index, int offset, int length, int saveCache)
{
  item_t *ip;
  item_t *sp;

#if defined(PROC_TRACE) || defined(PHRASE_DEBUG)
  traceFunc("== saveRegexLocation(%d, %d, %d, %d)\n", index, offset, length,
      saveCache);
#endif  /* PROC_TRACE || PHRASE_DEBUG */

  (void) sprintf(name, "reg%04d", index);
  sp = listGetItem(&whereList, name);
  sp->bIndex = whereList.used;
  sp->bStart = offset;
  sp->bLen = length;
  if (saveCache) {
    ip = listGetItem(&whCacheList, name);
    ip->bIndex = index;
    ip->bStart = offset;
    ip->bLen = length;
  }
  return;
}


void saveUnclBufLocation(int bufNum)
{
  item_t *p;
  item_t *bp;
  list_t *lp;

#if defined(PROC_TRACE) || defined(PHRASE_DEBUG)
  traceFunc("== saveUnclBufLocation(%d, %d, %d, %d)\n", bufNum);
#endif  /* PROC_TRACE || PHRASE_DEBUG */

  listClear(&whereList, NO);      /* empty all prior matches */
  p = listGetItem(&cur.offList, _REGEX(_LEGAL_first));
  lp = (list_t *) p->bList;
  (void) sprintf(name, "buf%05d", bufNum);
  p = listGetItem(lp, name);
  bp = listGetItem(&whereList, LS_UNCL);
  bp->bStart = p->bStart;
  bp->bLen = p->bLen;
  bp->bIndex = -1;
  return;
}

/**
 * \brief This function fills in a character-buffer for a license of a CURRENT
 * file being evaluated, and enqueues a list if components to help make
 * a package-level summary.
 */
void addRef(char *str, int interest)
{
  item_t *p;
  char *bp;
  char *sp = str;
  if(!(str && str[0]))
    return;

#ifdef  PROC_TRACE
  traceFunc("== addRef(\"%s\", %d)\n", str, interest);
#endif  /* PROC_TRACE */

#if defined(DEBUG)
  listDump(&whereList, YES);
#endif  /* DEBUG */
  /*
   * Add this to the list of individual pieces found, and mark the license
   * to make generating a license-summary easier.  The general strategy is
   * to COMPLETELY ignore anything NOT considered 'noteworthy'.  So if the
   * license is noteworthy, we add one to the count, so that we can call
   * listCount() on the list to find if there's a 'real license' in here.
   * see makeLicenseSummary() in license.c for more details.
   *****
   * This little trick is also used in distroReport() and rawSourceReport(),
   * see report.c
   */
  if (str == NULL_STR) {
    Assert(YES, "license detected != NULL");
  }
  if (*str == NULL_CHAR) {
    Assert(YES, "license string not start with NULL");
  }
  bp = licStr+refOffset;
  *bp++ = ',';
  /*
      CDB - Opportunity for optimization via memcpy
   */
  while (*sp) {
    *bp++ = *sp++;
  }
  *bp = NULL_CHAR;
  refOffset = bp - licStr;
  /*
   * Stuff this license in to several lists:
   * - parseList is used to create a package "computed license summary"
   * - briefList is used to compute a "terse/brief" license summary
   */
  p = listGetItem(&cur.parseList, str);
  if (interest) {
    p->iFlag++;
    if (interest > IL_LOW) {
      p->iLevel = interest;
    }
  }
  if (interest > maxInterest) {
    maxInterest = interest;
  }
  if (lDiags && whereList.used) {
    int i = 0;
    listSort(&whereList, SORT_BY_COUNT_ASC);
    printf("WINDOW for \"%s\": ", str);
    while ((p = listIterate(&whereList))) {
      if (i++ > 0) {
        printf(", ");
      }
      printf("%d+%d", p->bStart, p->bLen);
    }
    printf("\n");
  }
  listClear(&whereList, NO);
#ifdef DEBUG
  if (lDiags) {
    printf("++ \"%s\" [int=%d]\n", str, interest);
  }
#endif /* DEBUG */

  addLicence(cur.theMatches,str);

  return;
}

/**
 * \brief Utility function to search for OpenLDAP licenses.  So many different
 * footprints are used by OpenLDAP, we had to either duplicate code in
 * several places, or funnel it all into one function.
 */
int famOPENLDAP(char *filetext, int size, int isML, int isPS)
{
  int ret = 0;

  if (lmem[_tOPENLDAP]) {
    if (INFILE(_TITLE_OPENLDAP25)) {
      INTERESTING("OLDAP-2.5");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP26)) {
      INTERESTING("OLDAP-2.6");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP27)) {
      INTERESTING("OLDAP-2.7");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP28)) {
      INTERESTING("OLDAP-2.8");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP201)) {
      INTERESTING("OLDAP-2.0.1");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP20)) {
      INTERESTING("OLDAP-2.0");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP21)) {
      INTERESTING("OLDAP-2.1");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP221) || INFILE(_SPDX_OLDAP_221)) {
      INTERESTING("OLDAP-2.2.1");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP222) || INFILE(_SPDX_OLDAP_222)) {
      INTERESTING("OLDAP-2.2.2");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP22)) {
      INTERESTING("OLDAP-2.2");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP11)) {
      INTERESTING("OLDAP-1.1");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP23)) {
      INTERESTING("OLDAP-2.3");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP24)) {
      INTERESTING("OLDAP-2.4");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP12)) {
      INTERESTING("OLDAP-1.2");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP13)) {
      INTERESTING("OLDAP-1.3");
      ret = 1;
    }
    else if (INFILE(_TITLE_OPENLDAP14)) {
      INTERESTING("OLDAP-1.4");
      ret = 1;
    }
    else if (INFILE(_CR_OPENLDAP) && INFILE(_TITLE_OPENLDAP)) {
      INTERESTING("OLDAP");
      ret = 1;
    }
  }
  lmem[_fOPENLDAP] = ret;
  return(ret);
}


/**
 * \brief This function is called when all the above license-checks don't turn
 * up anything useful.  Now we need to determine if the current file
 * likely contains a license or not.
 *
 * Basic strategy is to look for 4 classes (groups) of words all within
 * the same paragraph-or-two.  Here we estimate the size of a paragaph
 * to be 6 lines of legal text.  To be conservative, we'll look for 6
 * contiguous lines ABOVE AND BELOW the line that matches our first
 * search.  In order words, we're using "grep -A6 -B6 pattern textfile".
 *
 * A paragraph containing legal-VERBS, legal-DOCUMENTS, legal-NOUNS, and
 * legal-PERMISSIONS are quite likely to be a license.  This doesn't
 * have to be 100% accurate but it IS nice to know whether a file that
 * fails the known-license-footprints really contains a license or not.
 * Knowing so makes the legal department's job easier.
 *
 * Some text-files are determined by this function to contain some sort
 * of license, but really only deal with the notion of a public-domain
 * claim.  If we find one here, report it; this way we don't bother
 * calling the corner-case license-check function.
 */

int checkUnclassified(char *filetext, int size, int score,
    int isML, int isPS, int nw)
{
  char *buf;
  char *curptr;
  char *cp;
  int m = 0;
#ifdef  UNKNOWN_CHECK_DEBUG
  int pNum = 0;
#endif  /* UNKNOWN_CHECK_DEBUG */
  int i = 0;

#ifdef  PROC_TRACE
  traceFunc("== checkUnclassified(%p, %d, %d, %d, %d, %d)\n", filetext,
      size, score, isML, isPS, nw);
#endif  /* PROC_TRACE */

  /*
   * Based on experience, this is a good place to look for false-positives:
   *****
   * Occasionally IETF documents (RFCs, technical descriptions and the like)
   * have enough text to trip the unclassified-license detector falsely.
   * As a first quick check, see if there's an IETF copyright in the file
   * and if so, avoid this (somewhat expensive) check.
   *****
   * The "Debian social contract" has some very legal-looking verbage, too.
   */
  if (mCR_IETF()) {
    return(0);
  }
  if (INFILE(_LT_DEB_CONTRACT) || INFILE(_LT_DEB_CONTRACTref)){
    INTERESTING("Debian-social-DFSG");
    return(0);
  }
  if (INFILE(_LT_TROLLTECH)) {
    return(1);
  }

  /*
   * A Generic EULA 'qualifies' as an UnclassifiedLicense, or the clause 'License agreement' as an UnclassifiedLicense, check this
   * one before trying the word-matching magic checks (below).
   */
  gl.flags |= FL_SAVEBASE; /* save match buffer (if any) */
  m = INFILE(_LT_GEN_EULA) || INFILE(_LT_LG) || INFILE(_LT_GENERIC_UNCLASSIFIED);
  /* gl.flags & ~FL_SAVEBASE;  CDB -- This makes no sense, given line above */
  if (m) {
    if (cur.licPara == NULL_STR  && cur.matchBase) {
      saveLicenseParagraph(cur.matchBase, isML, isPS, NO,
          cur.regm.rm_so, cur.regm.rm_eo);
    }
    return(1);
  }
  checknw = nw;
  /*
   * Look for paragraphs of text that could be licenses.  We'll check the
   * resulting text for 4 types of different words (all in proximity leads
   * us to believe it's a license of some sort).  If we don't get a paragraph
   * to search based on the first set of words, look no further.
   */
#ifdef  UNKNOWN_CHECK_DEBUG
  printf("... first regex: \"%s\"\n", _REGEX(_LEGAL_first));
#endif  /* UNKNOWN_CHECK_DEBUG */
  if ((buf = getInstances(filetext, size, gl.uPsize, gl.uPsize,
      _REGEX(_LEGAL_first), YES)) == NULL_STR) {
#ifdef  UNKNOWN_CHECK_DEBUG
    printf("... getInstances returns NULL\n");
#endif  /* UNKNOWN_CHECK_DEBUG */
    return(0);
  }
  if (lDiags) {
    printRegexMatch(_LEGAL_first, NO);
  }
  /*
   * Without examining each paragraph, make sure the file contains the
   * components we're looking for... if not, don't check any further.
   */
  if (/*size > 102400 && */
      !match3(_LEGAL_first, buf, score, NO, isML, isPS)) {
#ifdef  UNKNOWN_CHECK_DEBUG
    printf("... first check fails\n");
#endif  /* UNKNOWN_CHECK_DEBUG */
    return(0);
  }
  /*
   * buf now points to a series of paragraphs that have 6 lines above
   * AND below the regex we've matched, PLUS a separator line between
   * each paragraph.  The LAST paragraph doesn't have a separator-line.
   *****
   * For the sake of the search, make the separator line 'disappear'.
   */
  curptr = buf;
  while (idxGrep(_UTIL_XYZZY, curptr, 0)) {
    cp = curptr + cur.regm.rm_so;
    *cp = NULL_CHAR;
#ifdef  UNKNOWN_CHECK_DEBUG
    printf("DEBUG: paragraph #%d:\n[START-PARA]\n%s\n[END-PARA]\n",
        ++pNum, curptr);
#endif  /* UNKNOWN_CHECK_DEBUG */
    i++;
    /*
     * Now that we have our 'paragraph span', check the contents of the
     * paragraph for the other 3 groups of words.  A match in EACH group
     * (plus other criteria checked, of course) means we've likely found
     * as-of-yet unclassified license.
     *****
     * A generic "no warranty" paragraph also looks like a license, so in
     * that case don't return a false positive.
     */
    if (match3(_LEGAL_first, curptr, score, YES, isML, isPS)) {
      saveUnclBufLocation(i);
      return(1);
    }
#ifdef UNKNOWN_CHECK_DEBUG
    else {
      printf("DEBUG: match() returns 0, look again\n");
    }
#endif /* UNKNOWN_CHECK_DEBUG */
    /*
     * NO-match means this paragraph doesn't contain the magic words we
     * seek.  However, this file still _may_ contain the magic paragraph --
     * it'll be searched in this while-loop until either the magic OR
     * end-of-file is found)...
     */
    *cp++ = '=';    /* reset line */
    if ((cp = findEol(cp)) == NULL_STR) {
      LOG_FATAL("Cannot find delimeter!")
                  Bail(-__LINE__);
    }
    curptr = cp+1;
  }
  /*
   * One last buffer to try...
   */
#ifdef  UNKNOWN_CHECK_DEBUG
  printf("DEBUG: %s paragraph (#%d):\n[START-PARA]\n%s\n[END-PARA]\n",
      pNum == 0 ? "ONLY" : "LAST", ++pNum, curptr);
#endif  /* UNKNOWN_CHECK_DEBUG */
  if (match3(_LEGAL_first, curptr, score, YES, isML, isPS)) {
    saveUnclBufLocation(++i);
    return(1);
  }
  return(0);
}


/**
 * \brief Generic license-phrases referring to other files or running commands
 */
void checkFileReferences(char *filetext, int size, int score, int kwbm,
    int isML, int isPS)
{
  int i;

#ifdef  PROC_TRACE
  traceFunc("== checkFileReferences(%p, %d, %d, 0x%x, %d, %d)\n", filetext,
      size, score, kwbm, isML, isPS);
#endif  /* PROC_TRACE */
  for (i = 0; i < NSEECOPYING; i++) {
    if (INFILE(_SEECOPYING_first+i)) {
      if (lDebug) {
        (void) sprintf(name, "Gen-CPY-%d", ++i);
        INTERESTING(name);
      } else {
        INTERESTING("See-file.COPYING");
      }
      return;
    }
  }
  /* */
  for (i = 0; i < NSEELICENSE; i++) {
    if (INFILE(_SEELICENSE_first+i)) {
      if (lDebug) {
        (void) sprintf(name, "Gen-CPY-%d", ++i);
        INTERESTING(name);
      } else {
        INTERESTING("See-file.LICENSE");
      }
      return;
    }
  }
  /* */
  for (i = 0; i < NSEEREADME; i++) {
    if (INFILE(_SEEREADME_first+i)) {
      if (lDebug) {
        (void) sprintf(name, "Gen-CPY-%d", ++i);
        INTERESTING(name);
      } else {
        INTERESTING("See-file.README");
      }
      return;
    }
  }
  /* */
  for (i = 0; i < NSEEOTHER; i++) {
    if (INFILE(_SEEOTHER_first+i)) {
      if (lDebug) {
        (void) sprintf(name, "Gen-CPY-%d", ++i);
        INTERESTING(name);
      } else {
        INTERESTING("See-doc.OTHER");
      }
      return;
    }
  }
  /* */
  if (INFILE(_LT_SEE_OUTPUT_1)) {
    INTERESTING(lDebug ? "Gen-EXC-1" : "GNU-style.EXECUTE");
  }
#if 0
  else if (INFILE(_LT_SEE_OUTPUT_2)) {
    INTERESTING(lDebug ? "Gen-EXC-2" : "Free-SW.run-COMMAND");
  } else if (INFILE(_LT_SEE_OUTPUT_3)) {
    INTERESTING(lDebug ? "Gen-EXC-3" : "Free-SW.run-COMMAND");
  }
#endif
  if(HASTEXT(_LT_SEE_COPYING_LICENSE_1, REG_EXTENDED) || HASTEXT(_LT_SEE_COPYING_LICENSE_2, REG_EXTENDED)) {
    INTERESTING("See-file");
  }
  else if (HASTEXT(_LT_SEE_URL, REG_EXTENDED) || HASTEXT(_LT_SEE_URL_ref1, REG_EXTENDED) || HASTEXT(_LT_SEE_URL_ref2, REG_EXTENDED) || HASTEXT(_LT_SEE_URL_ref3, REG_EXTENDED)) {
    INTERESTING("See-URL");
  }
  return;

#ifdef OLD_VERSION
  if (INFILE(_LT_SEE_COPYING_1)) {
    INTERESTING(lDebug ? "Gen-CPY-1" : "See-file.COPYING");
  }
  else if (INFILE(_LT_SEE_COPYING_2)) {
    INTERESTING(lDebug ? "Gen-CPY-2" : "See-file.COPYING");
  }
  else if (INFILE(_LT_SEE_COPYING_3)) {
    INTERESTING(lDebug ? "Gen-CPY-3" : "See-file.COPYING");
  }
  else if (INFILE(_LT_SEE_COPYING_4)) {
    INTERESTING(lDebug ? "Gen-CPY-4" : "See-file.COPYING");
  }
  else if (INFILE(_LT_SEE_COPYING_5)) {
    INTERESTING(lDebug ? "Gen-CPY-5" : "See-file.COPYING");
  }
  else if (INFILE(_LT_SEE_COPYING_6)) {
    INTERESTING(lDebug ? "Gen-CPY-6" : "See-file.COPYING");
  }
  else if (INFILE(_LT_SEE_COPYING_7)) {
    INTERESTING(lDebug ? "Gen-CPY-7" : "See-file.COPYING");
  }
  else if (INFILE(_LT_SEE_COPYING_8)) {
    INTERESTING(lDebug ? "Gen-CPY-8" : "See-file.COPYING");
  }
  else if (INFILE(_LT_SEE_COPYING_9)) {
    INTERESTING(lDebug ? "Gen-CPY-9" : "See-file.COPYING");
  }
  else if (INFILE(_LT_SEE_COPYING_10)) {
    INTERESTING(lDebug ? "Gen-CPY-10" : "See-file.COPYING");
  }
  else if (INFILE(_LT_SEE_COPYING_LAST1)) {
    INTERESTING(lDebug ? "Gen-CPY-L1" : "See-file.COPYING");
  }
  else if (INFILE(_LT_SEE_COPYING_LAST2)) {
    INTERESTING(lDebug ? "Gen-CPY-L2" : "See-file.COPYING");
  }
  else if (INFILE(_LT_SEE_LICENSE_1)) {
    INTERESTING(lDebug ? "Gen-LIC-1" : "See-file.LICENSE");
  }
  else if (INFILE(_LT_SEE_LICENSE_2)) {
    INTERESTING(lDebug ? "Gen-LIC-2" : "See-file.LICENSE");
  }
  else if (INFILE(_LT_SEE_LICENSE_3)) {
    INTERESTING(lDebug ? "Gen-LIC-3" : "See-file.LICENSE");
  }
  else if (INFILE(_LT_SEE_LICENSE_4)) {
    INTERESTING(lDebug ? "Gen-LIC-4" : "See-file.LICENSE");
  }
  else if (INFILE(_LT_SEE_LICENSE_5)) {
    INTERESTING(lDebug ? "Gen-LIC-5" : "See-file.LICENSE");
  }
  else if (INFILE(_LT_SEE_LICENSE_6)) {
    INTERESTING(lDebug ? "Gen-LIC-6" : "See-file.LICENSE");
  }
  else if (INFILE(_LT_SEE_LICENSE_7)) {
    INTERESTING(lDebug ? "Gen-LIC-7" : "See-file.LICENSE");
  }
  else if (INFILE(_LT_SEE_LICENSE_8)) {
    INTERESTING(lDebug ? "Gen-LIC-8" : "See-file.LICENSE");
  }
  else if (INFILE(_LT_SEE_LICENSE_9)) {
    INTERESTING(lDebug ? "Gen-LIC-9" : "See-file.LICENSE");
  }
  else if (INFILE(_LT_SEE_LICENSE_10)) {
    INTERESTING(lDebug ? "Gen-LIC-10" : "See-file.LICENSE");
  }
  else if (INFILE(_LT_SEE_LICENSE_LAST1)) {
    INTERESTING(lDebug ? "Gen-LIC-L1" : "See-file.LICENSE");
  }
  else if (INFILE(_LT_SEE_LICENSE_LAST2)) {
    INTERESTING(lDebug ? "Gen-LIC-L2" : "See-file.LICENSE");
  }
  else if (INFILE(_LT_SEE_README_1)) {
    INTERESTING(lDebug ? "Gen-RDM-1" : "See-file.README");
  }
  else if (INFILE(_LT_SEE_README_2)) {
    INTERESTING(lDebug ? "Gen-RDM-2" : "See-file.README");
  }
  else if (INFILE(_LT_SEE_README_3)) {
    INTERESTING(lDebug ? "Gen-RDM-3" : "See-file.README");
  }
  else if (INFILE(_LT_SEE_README_4)) {
    INTERESTING(lDebug ? "Gen-RDM-4" : "See-file.README");
  }
  else if (INFILE(_LT_SEE_README_5)) {
    INTERESTING(lDebug ? "Gen-RDM-5" : "See-file.README");
  }
  else if (INFILE(_LT_SEE_README_6)) {
    INTERESTING(lDebug ? "Gen-RDM-6" : "See-file.README");
  }
  else if (INFILE(_LT_SEE_README_7)) {
    INTERESTING(lDebug ? "Gen-RDM-7" : "See-file.README");
  }
  else if (INFILE(_LT_SEE_README_LAST1)) {
    INTERESTING(lDebug ? "Gen-RDM-L1" : "See-file.README");
  }
  else if (INFILE(_LT_SEE_README_LAST2)) {
    INTERESTING(lDebug ? "Gen-RDM-L2" : "See-file.README");
  }
  else if (INFILE(_LT_SEE_OTHER_1)) {
    INTERESTING(lDebug ? "Gen-OTH-1" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_2)) {
    INTERESTING(lDebug ? "Gen-OTH-2" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_3)) {
    INTERESTING(lDebug ? "Gen-OTH-3" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_4)) {
    INTERESTING(lDebug ? "Gen-OTH-4" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_5)) {
    INTERESTING(lDebug ? "Gen-OTH-5" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_6)) {
    INTERESTING(lDebug ? "Gen-OTH-6" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_7)) {
    INTERESTING(lDebug ? "Gen-OTH-7" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_8)) {
    INTERESTING(lDebug ? "Gen-OTH-8" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_9)) {
    INTERESTING(lDebug ? "Gen-OTH-9" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_10)) {
    INTERESTING(lDebug ? "Gen-OTH-10" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_11)) {
    INTERESTING(lDebug ? "Gen-OTH-11" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_12)) {
    INTERESTING(lDebug ? "Gen-OTH-12" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_13)) {
    INTERESTING(lDebug ? "Gen-OTH-13" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_14)) {
    INTERESTING(lDebug ? "Gen-OTH-14" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_15)) {
    INTERESTING(lDebug ? "Gen-OTH-15" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_LAST1)) {
    INTERESTING(lDebug ? "Gen-OTH-L1" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_LAST2)) {
    INTERESTING(lDebug ? "Gen-OTH-L2" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OTHER_LAST3)) {
    INTERESTING(lDebug ? "Gen-OTH-L3" : "See-doc.OTHER");
  }
  else if (INFILE(_LT_SEE_OUTPUT_1)) {
    INTERESTING(lDebug ? "Gen-EXC-1" : "GNU-style.interactive");
  }
  return;
#endif  /* OLD_VERSION */
}


int checkPublicDomain(char *filetext, int size, int score, int kwbm,
    int isML, int isPS)
{
  int ret;

#ifdef  PROC_TRACE
  traceFunc("== checkPublicDomain(%p, %d, %d, 0x%x, %d, %d)\n", filetext,
      size, score, kwbm, isML, isPS);
#endif  /* PROC_TRACE */

  if (pd >= 0) {  /* already tried? */
    return(pd);
  }
  ret = 0;        /* default answer is "no" */
  if (INFILE(_LT_PUBDOM_CC)) {
    INTERESTING(lDebug ? "Pubdom(CC)" : "CC-PDDC");
    ret = 1;
  } else if (INFILE(_LT_PUBDOM_ODC)) {
    INTERESTING(lDebug ? "Pubdom(ODC)" : LS_PD_CLM);
    ret = 1;
  } else if (INFILE(_LT_PUBDOM_PDD)) {
    INTERESTING(lDebug ? "Pubdom(PDD)" : LS_PD_CLM);
    ret = 1;
  } else if (INFILE(_LT_PUBDOM_USE)) {
    INTERESTING(lDebug ? "Pubdom(use)" : LS_PD_CLM);
    ret = 1;
  } else if (HASTEXT(_LT_PUBDOM_NOTclaim, REG_EXTENDED)) {
    INTERESTING(LS_NOT_PD);
    ret = 1;
  } else if (INFILE(_CR_PUBDOM)) {
    if (INFILE(_LT_PUBDOMNOTcpyrt)) {
      INTERESTING(LS_PD_CLM);
    } else {
      INTERESTING(LS_PD_CPRT);
    }
    ret = 1;
  } else if (INFILE(_CR_NONE)) {
    INTERESTING(lDebug ? "Pubdom(no-CR)" : LS_PD_CLM);
    ret = 1;
  } else if (INFILE(_LT_UNLIN) || URL_INFILE(_URL_UNLINref) || URL_INFILE(_URL_UNLIN)
      || INFILE(_TITLE_UNLICENSE) || URL_INFILE(_URL_UNLICENSE)) {
    INTERESTING(INFILE(_PHR_UNLICENSE_LIBWHIRLPOOL) ? "Unlicense-libwhirlpool" : "Unlicense");
    ret = 1;
  } else if (INFILE(_PHR_NIST_PD_TNT)) {
    INTERESTING("NIST-PD-TNT");
    ret = 1;
  } else if (INFILE(_PHR_SAX_PD_20)) {
    INTERESTING("SAX-PD-2.0");
    ret = 1;
  } else if (INFILE(_PHR_UNLICENSE_LIBTELNET)) {
    INTERESTING("Unlicense-libtelnet");
    ret = 1;
  } else if (INFILE(_LT_PUBDOM_1)) {
    INTERESTING(lDebug ? "Pubdom(1)" : LS_PD_CLM);
    ret = 1;
  } else if (INFILE(_LT_PUBDOM_2) && NOT_INFILE(_PHR_PUBLIC_FUNCT) && NOT_INFILE(_LT_NOTPUBDOM_1)) {
    INTERESTING(lDebug ? "Pubdom(2)" : LS_PD_CLM);
    ret = 1;
  /* "publicly available" is not a public domain dedication */
#ifdef REMOVED_AS_TOO_BROAD
  } else if (INFILE(_LT_PUBDOM_4)) {
    INTERESTING(lDebug ? "Pubdom(4)" : LS_PD_CLM);
    ret = 1;
  } else if (INFILE(_LT_PUBDOM_5)) {
    INTERESTING(lDebug ? "Pubdom(5)" : LS_PD_CLM);
    ret = 1;
  } else if (INFILE(_LT_PUBDOM_6)) {
    INTERESTING(lDebug ? "No-more-copyright" : LS_PD_CLM);
    ret = 1;
#endif // done removing too broad signatures
  } else if (INFILE(_LT_PUBDOM_7)) {
    INTERESTING(lDebug ? "Pubdom(7)" : LS_PD_CLM);
    ret = 1;
  } else if (INFILE(_LT_PUBDOM_8)) {
    INTERESTING(lDebug ? "Pubdom(8)" : LS_PD_CLM);
    ret = 1;
  } else if (INFILE(_LT_PUBDOM_9)) {
    INTERESTING(lDebug ? "Pubdom(9)" : LS_PD_CLM);
    ret = 1;
  } else if (INFILE(_LT_PUBDOM_10)) {
      if (INFILE(_LT_blessing)) {
        INTERESTING(lDebug ? "Pubdom(10)" : "blessing");
      }
      else {
        INTERESTING(lDebug ? "Pubdom(10)" : LS_PD_CLM);
      }
    ret = 1;
  } else if (INFILE(_URL_PUBDOM)) {
    INTERESTING(lDebug ? "Pubdom(URL)" : LS_PD_CLM);
    ret = 1;
  } else if (HASKW(kwbm, _KW_public_domain) && score <= 3) {
    INTERESTING(LS_PD_ONLY);
    ret = 1;
  }
  return(ret);
}


/**
 * \brief If we call this function, we still don't know anything about a license.
 *
 * In fact, there may be NO license.  Look for copyrights, references to
 * the word "trademark", "patent", etc. (and possibly other trivial (or
 * borderline-insignificant) legal stuff in this file.
 */
void checkCornerCases(char *filetext, int size, int score,
    int kwbm, int isML, int isPS, int nw, int force)
{

#ifdef  PROC_TRACE
  traceFunc("== checkCornerCases(%p, %d, %d, %d, %d, %d, %d, %d)\n",
      filetext, size, score, kwbm, isML, isPS, nw, force);
#endif  /* PROC_TRACE */

  if (crCheck++) {        /* only need to check this once */
    return;
  }
  if (INFILE(_LT_NOTATT_NOTBSD)) {
    LOWINTEREST("non-ATT-BSD");
  }

  /*
   * FINAL cases: (close to giving up) -- lowest-importance items
   */
  /**
   * @todo Remove this code block and respective phrase from STRINGS.in later
   *
   * Trademark detection removed. It gave too many false positives.Code left
   * because more experiences are needed about the consequences.
   */
  /*
  if (!(*licStr)) {
    if (HASTEXT(_TEXT_TRADEMARK, 0)) {
      LOWINTEREST(LS_TDMKONLY);
    }
  }
  */
  if (!(*licStr)) {
    /*
     * We may have matched something but ultimately determined there's nothing
     * significant or of any interest, so empty the list of any matches we may
     * have observed to this point.
     */
    listClear(&whereList, NO);      /* force 'nothing to report' */
  }
  return;
}

int match3(int base, char *buf, int score, int save, int isML, int isPS)
{
  int i;
  int j;
  char *cp;
  /* */
#ifdef PROC_TRACE
#ifdef PROC_TRACE_SWITCH
  if (gl.ptswitch)
#endif /* PROC_TRACE_SWITCH */
    printf("== match3(%d, %p, %d, %d, %d, %d)\n", base, buf, score, save,
        isML, isPS);
#else /* not PROC_TRACE */
#ifdef UNKNOWN_CHECK_DEBUG
  printf("== match3(%d, %p, %d, %d, %d, %d)\n", base, buf, score, save,
      isML, isPS);
#endif /* UNKNOWN_CHECK_DEBUG */
#endif /* not PROC_TRACE */
  /* */
  for (i = 1; i <= 3; i++) {
    if (dbgIdxGrep(base+i, buf, (save && lDiags)) == 0) {
#ifdef UNKNOWN_CHECK_DEBUG
      printf("match3: FAILED regex (%d)!\n", base+i);
#endif /* UNKNOWN_CHECK_DEBUG */
      return(0);
    }
  }
#ifdef UNKNOWN_CHECK_DEBUG
  printf("match3: Success (%s)!\n",
      (save ? "buffer-for-real" : "file-initial-check"));
#endif /* UNKNOWN_CHECK_DEBUG */
  /*
   * Some "possible licenses" are technical descriptions that share some words
   * that typically appear in licenses (distribution, terms, permission(s)).
   *****
   * If we're checking a paragraph (e.g., "save" is non-zero), see if there are
   * other engineering-development-technical terms in the paragraph that tend
   * to NOT be present in licenses...
   */
  if (save) {
    for (j = i = 0, cp = buf; *cp; i++, cp++) {
      if (*cp & 0200) {
        j++;
      }
    }
#ifdef UNKNOWN_CHECK_DEBUG
    printf("DEEBUG: %d bytes, %d 8-bit\n", i, j);
#endif /* UNKNOWN_CHECK_DEBUG */
    if (j >= (i/2)) {
      if (lDiags) {
        printf("... no, >= 50 percent 8-bit characters\n");
      }
      return(0);
    }
    /*
    We need to allocate space for a doctored-up version of the candidate
    unknown-license paragraph, but it's ONLY used in this function.  E.g.,
    make darn sure we free it up before exiting this function...
     */
    cp = copyString(buf, MTAG_TEXTPARA);
    doctorBuffer(cp, isML, isPS, NO);
    /*
    If we detected a no-warraty statement earlier, "checknw" is != 0.
    Look for a no-warrany statement in this candidate paragraph.
    If we find it, report failure for the paragraph and remember
    finding the no--warranty.
     */
    if (checknw && !idxGrep(checknw, cp, REG_ICASE|REG_EXTENDED)) {
      if (lDiags) {
        printf("... no, warranty regex %d\n", checknw);
      }
      checknw = 0;
      memFree(cp, MTAG_TEXTPARA);
      return(0);
    }
    /*
    False-positive-check: GNU/FSF template (often see in ".po"
    and ".c" files

    "This file is distributed under the same license as the
    package PACKAGE"
     */
    if (dbgIdxGrep(_LT_BOGUSTMPL, cp, lDiags)) {
      if (lDiags) {
        printf("... no, FSF-GNU template\n");
      }
      memFree(cp, MTAG_TEXTPARA);
      return(0);
    }
    /*
     * False-positive-check: GNU GPL preamble statements; these have been
     * "sprinkled" throughout files seen before, so check ALL of them.
     */
    if (dbgIdxGrep(_PHR_GNU_FREEDOM, cp, lDiags) ||
        dbgIdxGrep(_PHR_GNU_COPYING, cp, lDiags) ||
        dbgIdxGrep(_PHR_GNU_PROTECT, cp, lDiags)) {
      if (lDiags) {
        printf("... no, GNU-GPL preamble\n");
      }
      memFree(cp, MTAG_TEXTPARA);
      return(0);
    }
    if (lDiags) {
      printf("... candidate paragraph analysis:\n");
    }
    for (i = j = 0; i < NKEYWORDS; i++) {
      if (idxGrep_recordPositionDoctored(i + _KW_first, cp, REG_EXTENDED | REG_ICASE)) {
        if (lDiags) {
          printf("%s", j ? ", " : "KEYWORDS: ");
          printf("%s", _REGEX(i+_KW_first));
        }
        j++;
      }
    }
    if (lDiags) {
      if (j) {
        printf("\n");
      }
      printf("SCORES: para %d, file %d == %05.2f%% ", j,
          score, 100.0 * (float) j / (float) score);
    }
    /*
    Here, we guess that an UnclassifiedLicense exists in a paragraph
    when:
    + a paragraph has a keyword-score of at least 3 -OR-
    + ... a keyword-score of 2 *AND* is >= 50% of the file's
    total score

    It's likely we'll see a few false-positives with a
    keyword-score of 2 but there are cases where this works.
    We can filter out the 2-scores we see
    with the FILTER checks below...
     */
    if (j == 0) { /* no license-like keywords */
      if (lDiags) {
        printf("(ZERO legal keywords)\n");
      }
      memFree(cp, MTAG_TEXTPARA);
      return(0);
    }
    if (j >= 3 || (j == 2 && j*2 >= score)) {
      if (j >= 3 && lDiags) {
        printf("(LIKELY: para-score >= 2)\n");
      }
      else if (lDiags) {
        printf("(MAYBE: local percentage)\n");
      }
    }
    else {
      if (lDiags) {
        printf("(NOT LIKELY a license)\n");
#if 0
#endif
        printf("[FAILED]\n%s\n[/FAILED]\n", buf);
      }
      memFree(cp, MTAG_TEXTPARA);
      return(0);
    }
    /*
    Sure, there ARE paragraphs with these words that do NOT constitute a
    real license.  Look for key words and phrases of them HERE.  This list
    of filters will likely grow over time.
     */
    for (i = 0; i < NFILTER; i++) {
      if (dbgIdxGrep(_FILTER_first+i, buf, lDiags)) {
        if (lDiags) {
          printf("!! NO-LIC: filter %d\n", ++i);
        }
        memFree(cp, MTAG_TEXTPARA);
        return(0);
      }
    }
    if (cur.licPara == NULL_STR) {
      saveLicenseParagraph(buf, isML, isPS, YES, -1, -1);
    }
    memFree(cp, MTAG_TEXTPARA);
  }
#ifdef UNKNOWN_CHECK_DEBUG
  else {
    printf("match3: Initial-check only (save == %d)\n", save);
  }
#endif /* UNKNOWN_CHECK_DEBUG */
  return(1);
}

void saveLicenseParagraph(char *mtext, int isML, int isPS, int entireBuf,
    int mstart, int mend)
{
  char *cp;
  char *start;
  int index=0;
  int len;
  int avail;
  if(!mtext)
  {
    LOG_FATAL("called saveLicenseParagraph without text")
    Bail(-__LINE__);
  }
  start =  copyString(mtext, MTAG_TEXTPARA);
#ifdef PROC_TRACE
#ifdef PROC_TRACE_SWITCH
  if (gl.ptswitch)
#endif /* PROC_TRACE_SWITCH */
    printf("== saveLicenseParagraph(%p, %d, %d, %d, %d, %d)\n", mtext, isML,
        isPS, entireBuf, mstart, mend);
#endif /* PROC_TRACE */
  /* */
  if (entireBuf) {
    cur.licPara = start;
  } else {
    avail = strlen(start);
    /* cur.regm may hold offsets into a buffer other than mtext */
    if (avail <= 0 || mstart < 0 || mend < mstart || mend > avail) {
      memFree(start, MTAG_TEXTPARA);
      return;
    }
    if (mstart < 50) {
      len = mend + 80;
    } else {
      len = mend + 130 - mstart;
      index = mstart - 50;
    }
    if (len > avail - index) {
      len = avail - index;
    }
    cur.licPara = memAlloc(len + 9, MTAG_TEXTPARA);
    (void) strcpy(cur.licPara, "... ");
    (void) strncpy(cur.licPara + 4, start + index, len);
    (void) strcpy(cur.licPara + len + 4, " ...");
    memFree(start, MTAG_TEXTPARA);
  }

  /*
   * Convert double-line-feed chars ("\r" and "\n" combos) to a single "\n"
   */
  for (cp = cur.licPara; *cp; cp++) {
    if ((*cp == '\n' || *cp == '\r') &&
        (*(cp+1) == '\r' || *(cp+1) == '\n')) {
      *cp = ' ';
      *(cp+1) = '\n';
    }
  }
  if (lDiags) {
    printf("[PERHAPS] (%p)\n%s\n[/PERHAPS]\n", cur.licPara, cur.licPara);
  }
  return;
}

/**
 * SPDX license references
 *
 * Note that many license references have been detected earlier:
 * - BSD, CNRI-Python, Intel and MIT variants,
 * - CC_BY_SA, CECILL, MPL, ZPL, AGPL, GPL and LGPL versions
 * - ICU, TCL
 */
void spdxReference(char *filetext, int size, int isML, int isPS)
{
  /* no _SPDX_ footprint matches unless this prefix does; INFILE caches it */
  int hasSpdxDecl = INFILE(_PHR_SPDX_DECLARATION);

  if ((hasSpdxDecl && INFILE(_SPDX_Glide))) {
    INTERESTING("Glide");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Abstyles))) {
    INTERESTING("Abstyles");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_AFL_11))) {
    INTERESTING("AFL-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_AFL_12))) {
    INTERESTING("AFL-1.2");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_AFL_20))) {
    INTERESTING("AFL-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_AFL_21))) {
    INTERESTING("AFL-2.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_AFL_30))) {
    INTERESTING("AFL-3.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_AMPAS))) {
    INTERESTING("AMPAS");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_APL_10))) {
    INTERESTING("APL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Adobe_Glyph))) {
    INTERESTING("Adobe-Glyph");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_APAFML))) {
    INTERESTING("APAFML");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Adobe_2006))) {
    INTERESTING("Adobe-2006");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Afmparse))) {
    INTERESTING("Afmparse");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Aladdin))) {
    INTERESTING("Aladdin");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ADSL))) {
    INTERESTING("ADSL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_AMDPLPA))) {
    INTERESTING("AMDPLPA");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ANTLR_PD))) {
    INTERESTING("ANTLR-PD");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_AML))) {
    INTERESTING("AML");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_APSL_10))) {
    INTERESTING("APSL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_APSL_11))) {
    INTERESTING("APSL-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_APSL_12))) {
    INTERESTING("APSL-1.2");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_APSL_20))) {
    INTERESTING("APSL-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Artistic_10_Perl))) {
    INTERESTING("Artistic-1.0-Perl");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_Artistic_10_cl8))) {
    INTERESTING("Artistic-1.0-cl8");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_Artistic_10))) {
    INTERESTING("Artistic-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Artistic_20))) {
    INTERESTING("Artistic-2.0");
  }
  /* RPSL lists this license as compatible with it */
  if ((hasSpdxDecl && INFILE(_SPDX_AAL))
      || (INFILE(_TITLE_AAL_NAMED) && NOT_INFILE(_PHR_RPSL_COMPATIBLE_ONLY))) {
    INTERESTING("AAL");
  }
  /* "CMU License" names MIT-CMU, but also points at a license reproduced
     below */
  if (!lmem[_mCMU] && INFILE(_TITLE_MIT_CMU_NAMED)
      && NOT_INFILE(_PHR_CMU_LICENSE_POINTER)) {
    INTERESTING("MIT-CMU");
    lmem[_mCMU] = 1;
  }
  /* the name alone; the sell variant adds a suffix */
  if (INFILE(_PHR_HISTORICAL_SELL)) {
    INTERESTING("HPND-sell-variant");
  }
  else if (INFILE(_PHR_HISTORICAL)) {
    INTERESTING("HPND");
  }
  if (INFILE(_TITLE_FDK_AAC_NAMED) || (hasSpdxDecl && INFILE(_SPDX_FDK_AAC))) {
    INTERESTING("AndroidFraunhofer.Commercial");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SHL_20))) {
    INTERESTING("SHL-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SHL_21))) {
    INTERESTING("SHL-2.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_3D_Slicer_1_0))) {
    INTERESTING("3D-Slicer-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Adobe_Utopia))) {
    INTERESTING("Adobe-Utopia");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ALGLIB_Documentation))) {
    INTERESTING("ALGLIB-Documentation");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_App_s2p))) {
    INTERESTING("App-s2p");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Arphic_1999))) {
    INTERESTING("Arphic-1999");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Aspell_RU))) {
    INTERESTING("Aspell-RU");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ASWF_Digital_Assets_1_0))) {
    INTERESTING("ASWF-Digital-Assets-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ASWF_Digital_Assets_1_1))) {
    INTERESTING("ASWF-Digital-Assets-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Brian_Gladman_3_Clause))) {
    INTERESTING("Brian-Gladman-3-Clause");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Brian_Gladman_2_Clause))) {
    INTERESTING("Brian-Gladman-2-Clause");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BUSL_1_1))) {
    INTERESTING("BUSL-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_C_UDA_1_0))) {
    INTERESTING("C-UDA-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CAPEC_tou))) {
    INTERESTING("CAPEC-tou");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CDLA_Permissive_2_0))) {
    INTERESTING("CDLA-Permissive-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CFITSIO))) {
    INTERESTING("CFITSIO");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_check_cvs))) {
    INTERESTING("check-cvs");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_COIL_1_0))) {
    INTERESTING("COIL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Cronyx))) {
    INTERESTING("Cronyx");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Community_Spec_1_0))) {
    INTERESTING("Community-Spec-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_cve_tou))) {
    INTERESTING("cve-tou");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Game_Programming_Gems))) {
    INTERESTING("Game-Programming-Gems");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_DL_DE_BY_2_0))) {
    INTERESTING("DL-DE-BY-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_DL_DE_ZERO_2_0))) {
    INTERESTING("DL-DE-ZERO-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_DRL_1_0))) {
    INTERESTING("DRL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Elastic_2_0))) {
    INTERESTING("Elastic-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ESA_PL_permissive_2_4))) {
    INTERESTING("ESA-PL-permissive-2.4");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ESA_PL_strong_copyleft_2_4))) {
    INTERESTING("ESA-PL-strong-copyleft-2.4");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_FreeBSD_DOC))) {
    INTERESTING("FreeBSD-DOC");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Graphics_Gems))) {
    INTERESTING("Graphics-Gems");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HDF5))) {
    INTERESTING("HDF5");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_hdparm))) {
    INTERESTING("hdparm");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_hyphen_bulgarian))) {
    INTERESTING("hyphen-bulgarian");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_IEC_Code_Components_EULA))) {
    INTERESTING("IEC-Code-Components-EULA");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_InnoSetup))) {
    INTERESTING("InnoSetup");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_jove))) {
    INTERESTING("jove");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Knuth_CTAN))) {
    INTERESTING("Knuth-CTAN");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_xlock))) {
    INTERESTING("xlock");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LZMA_SDK_9_22))) {
    INTERESTING("LZMA-SDK-9.22");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_mplus))) {
    INTERESTING("mplus");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_magaz))) {
    INTERESTING("magaz");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_mailprio))) {
    INTERESTING("mailprio");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MMPL_1_0_1))) {
    INTERESTING("MMPL-1.0.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Minpack))) {
    INTERESTING("Minpack");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Advanced_Cryptics_Dictionary))) {
    INTERESTING("Advanced-Cryptics-Dictionary");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_pkgconf))) {
    INTERESTING("pkgconf");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Xfig))) {
    INTERESTING("Xfig");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MMIXware))) {
    INTERESTING("MMIXware");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_mpi_permissive))) {
    INTERESTING("mpi-permissive");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MS_LPL))) {
    INTERESTING("MS-LPL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NAIST_2003))) {
    INTERESTING("NAIST-2003");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NCBI_PD))) {
    INTERESTING("NCBI-PD");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NICTA_1_0))) {
    INTERESTING("NICTA-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NLOD_2_0))) {
    INTERESTING("NLOD-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CMU_Mach_nodoc))) {
    INTERESTING("CMU-Mach-nodoc");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NTIA_PD))) {
    INTERESTING("NTIA-PD");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OFFIS))) {
    INTERESTING("OFFIS");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OpenMDW_1_0))) {
    INTERESTING("OpenMDW-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OpenPBS_2_3))) {
    INTERESTING("OpenPBS-2.3");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OpenVision))) {
    INTERESTING("OpenVision");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OPL_UK_3_0))) {
    INTERESTING("OPL-UK-3.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OSC_1_0))) {
    INTERESTING("OSC-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ParaType_Free_Font_1_3))) {
    INTERESTING("ParaType-Free-Font-1.3");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Mackerras_3_Clause_acknowledgment))) {
    INTERESTING("Mackerras-3-Clause-acknowledgment");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_pnmstitch))) {
    INTERESTING("pnmstitch");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_radvd))) {
    INTERESTING("radvd");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SGP4))) {
    INTERESTING("SGP4");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SMAIL_GPL))) {
    INTERESTING("SMAIL-GPL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ssh_keyscan))) {
    INTERESTING("ssh-keyscan");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SUL_1_0))) {
    INTERESTING("SUL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_TGPPL_1_0))) {
    INTERESTING("TGPPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ThirdEye))) {
    INTERESTING("ThirdEye");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_TPL_1_0))) {
    INTERESTING("TPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_TPDL))) {
    INTERESTING("TPDL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_TTYP0))) {
    INTERESTING("TTYP0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Ubuntu_font_1_0))) {
    INTERESTING("Ubuntu-font-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_WTFNMFPL))) {
    INTERESTING("WTFNMFPL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Adobe_Display_PostScript))) {
    INTERESTING("Adobe-Display-PostScript");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Bitstream_Charter))) {
    INTERESTING("Bitstream-Charter");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_dtoa))) {
    INTERESTING("dtoa");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SGI_OpenGL))) {
    INTERESTING("SGI-OpenGL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_xzoom))) {
    INTERESTING("xzoom");
  }
  /* full license name; RPSL lists its compatible licenses the same way */
  if (NOT_INFILE(_PHR_RPSL_COMPATIBLE_ONLY)) {
    if (INFILE(_TITLE_FN_FSFUL)) {
      INTERESTING("FSFUL");
    }
    if (INFILE(_TITLE_FN_LAL_1_2)) {
      INTERESTING("LAL-1.2");
    }
    if (INFILE(_TITLE_FN_AMPAS)) {
      INTERESTING("AMPAS");
    }
    if (INFILE(_TITLE_FN_BLESSING)) {
      INTERESTING("blessing");
    }
    if (INFILE(_TITLE_FN_CDLA_PERMISSIVE_1_0)) {
      INTERESTING("CDLA-Permissive-1.0");
    }
    if (INFILE(_TITLE_FN_CDLA_PERMISSIVE_2_0)) {
      INTERESTING("CDLA-Permissive-2.0");
    }
    if (INFILE(_TITLE_FN_CDLA_SHARING_1_0)) {
      INTERESTING("CDLA-Sharing-1.0");
    }
    if (INFILE(_TITLE_FN_MIT_ADVERTISING)) {
      INTERESTING("MIT-advertising");
    }
    if (INFILE(_TITLE_FN_FSFULLR)) {
      INTERESTING("FSFULLR");
    }
    if (INFILE(_TITLE_FN_SPENCER_99)) {
      INTERESTING("Spencer-99");
    }
    if (INFILE(_TITLE_FN_IBM_PIBS)) {
      INTERESTING("IBM-pibs");
    }
    if (INFILE(_TITLE_FN_LGPLLR)) {
      INTERESTING("LGPLLR");
    }
    if (INFILE(_TITLE_FN_LIBPNG_2_0)) {
      INTERESTING("libpng-2.0");
    }
    if (INFILE(_TITLE_FN_MULANPSL_2_0)) {
      INTERESTING("MulanPSL-2.0");
    }
    if (INFILE(_TITLE_FN_NGPL)) {
      INTERESTING("NGPL");
    }
    if (INFILE(_TITLE_FN_OGTSL)) {
      INTERESTING("OGTSL");
    }
    if (INFILE(_TITLE_FN_OLDAP_2_2_2)) {
      INTERESTING("OLDAP-2.2.2");
    }
    if (INFILE(_TITLE_FN_RSCPL)) {
      INTERESTING("RSCPL");
    }
    if (INFILE(_TITLE_FN_SWL)) {
      INTERESTING("SWL");
    }
    if (INFILE(_TITLE_FN_SSH_SHORT)) {
      INTERESTING("SSH-short");
    }
    if (INFILE(_TITLE_FN_UNICODE_DFS_2015)) {
      INTERESTING("Unicode-DFS-2015");
    }
    if (INFILE(_TITLE_FN_UNICODE_DFS_2016)) {
      INTERESTING("Unicode-DFS-2016");
    }
    if (INFILE(_TITLE_FN_UNICODE_TOU)) {
      INTERESTING("Unicode-TOU");
    }
    if (INFILE(_TITLE_FN_AMDPLPA)) {
      INTERESTING("AMDPLPA");
    }
    if (INFILE(_TITLE_FN_APACHE_1_0)) {
      INTERESTING("Apache-1.0");
    }
    if (INFILE(_TITLE_FN_BSD_2_CLAUSE_VIEWS)) {
      INTERESTING("BSD-2-Clause-Views");
    }
    if (INFILE(_TITLE_FN_BSD_3_CLAUSE_OPEN_MPI)) {
      INTERESTING("BSD-3-Clause-Open-MPI");
    }
    if (INFILE(_TITLE_FN_BSD_3_CLAUSE_ATTRIBUTION)) {
      INTERESTING("BSD-3-Clause-Attribution");
    }
    if (INFILE(_TITLE_FN_BSD_PROTECTION)) {
      INTERESTING("BSD-Protection");
    }
    if (INFILE(_TITLE_FN_BSD_SOURCE_CODE)) {
      INTERESTING("BSD-Source-Code");
    }
    if (INFILE(_TITLE_FN_CNRI_PYTHON_GPL_COMPATIBLE)) {
      INTERESTING("CNRI-Python-GPL-Compatible");
    }
    if (INFILE(_TITLE_FN_EGENIX)) {
      INTERESTING("eGenix");
    }
    if (INFILE(_TITLE_FN_MIT_ENNA)) {
      INTERESTING("MIT-enna");
    }
    if (INFILE(_TITLE_FN_EUDATAGRID)) {
      INTERESTING("EUDatagrid");
    }
    if (INFILE(_TITLE_FN_OPENMARKET)) {
      INTERESTING("OpenMarket");
    }
    if (INFILE(_TITLE_FN_FREEIMAGE)) {
      INTERESTING("FreeImage");
    }
    if (INFILE(_TITLE_FN_FSFAP)) {
      INTERESTING("FSFAP");
    }
    if (INFILE(_TITLE_FN_GLIDE)) {
      INTERESTING("Glide");
    }
    if (INFILE(_TITLE_FN_HASKELLREPORT)) {
      INTERESTING("HaskellReport");
    }
    if (INFILE(_TITLE_FN_INTEL_ACPI)) {
      INTERESTING("Intel-ACPI");
    }
    if (INFILE(_TITLE_FN_JPNIC)) {
      INTERESTING("JPNIC");
    }
    if (INFILE(_TITLE_FN_BSD_3_CLAUSE_LBNL)) {
      INTERESTING("BSD-3-Clause-LBNL");
    }
    if (INFILE(_TITLE_FN_LINUX_OPENIB)) {
      INTERESTING("Linux-OpenIB");
    }
    if (INFILE(_TITLE_FN_MIT_0)) {
      INTERESTING("MIT-0");
    }
    if (INFILE(_TITLE_FN_MOTOSOTO)) {
      INTERESTING("Motosoto");
    }
    if (INFILE(_TITLE_FN_MTLL)) {
      INTERESTING("MTLL");
    }
    if (INFILE(_TITLE_FN_NLPL)) {
      INTERESTING("NLPL");
    }
    if (INFILE(_TITLE_FN_SSH_OPENSSH)) {
      INTERESTING("SSH-OpenSSH");
    }
    if (INFILE(_TITLE_FN_XNET)) {
      INTERESTING("Xnet");
    }
    if (INFILE(_TITLE_FN_SENDMAIL_8_23)) {
      INTERESTING("Sendmail-8.23");
    }
    if (INFILE(_TITLE_FN_SMPPL)) {
      INTERESTING("SMPPL");
    }
    if (INFILE(_TITLE_FN_TCP_WRAPPERS)) {
      INTERESTING("TCP-wrappers");
    }
    if (INFILE(_TITLE_FN_TOSL)) {
      INTERESTING("TOSL");
    }
    if (INFILE(_TITLE_FN_VOSTROM)) {
      INTERESTING("VOSTROM");
    }
    if (INFILE(_TITLE_FN_ABSTYLES)) {
      INTERESTING("Abstyles");
    }
    if (INFILE(_TITLE_FN_AFMPARSE)) {
      INTERESTING("Afmparse");
    }
    if (INFILE(_TITLE_FN_GIFTWARE)) {
      INTERESTING("Giftware");
    }
    if (INFILE(_TITLE_FN_BAHYPH)) {
      INTERESTING("Bahyph");
    }
    if (INFILE(_TITLE_FN_BARR)) {
      INTERESTING("Barr");
    }
    if (INFILE(_TITLE_FN_BORCEUX)) {
      INTERESTING("Borceux");
    }
    if (INFILE(_TITLE_FN_BSD_1_CLAUSE)) {
      INTERESTING("BSD-1-Clause");
    }
    if (INFILE(_TITLE_FN_BSD_4_CLAUSE_SHORTENED)) {
      INTERESTING("BSD-4-Clause-Shortened");
    }
    if (INFILE(_TITLE_FN_BSD_2_CLAUSE_PATENT)) {
      INTERESTING("BSD-2-Clause-Patent");
    }
    if (INFILE(_TITLE_FN_BSD_2_CLAUSE_NETBSD)) {
      INTERESTING("BSD-2-Clause");
    }
    if (INFILE(_TITLE_FN_0BSD)) {
      INTERESTING("0BSD");
    }
    if (INFILE(_TITLE_FN_CALDERA)) {
      INTERESTING("Caldera");
    }
    if (INFILE(_TITLE_FN_BSD_3_CLAUSE_CLEAR)) {
      INTERESTING("BSD-3-Clause-Clear");
    }
    if (INFILE(_TITLE_FN_COPYLEFT_NEXT_0_3_0)) {
      INTERESTING("copyleft-next-0.3.0");
    }
    if (INFILE(_TITLE_FN_COPYLEFT_NEXT_0_3_1)) {
      INTERESTING("copyleft-next-0.3.1");
    }
    if (INFILE(_TITLE_FN_CROSSWORD)) {
      INTERESTING("Crossword");
    }
    if (INFILE(_TITLE_FN_CRYSTALSTACKER)) {
      INTERESTING("CrystalStacker");
    }
    if (INFILE(_TITLE_FN_CUBE)) {
      INTERESTING("Cube");
    }
    if (INFILE(_TITLE_FN_DIFFMARK)) {
      INTERESTING("diffmark");
    }
    if (INFILE(_TITLE_FN_PLEXUS)) {
      INTERESTING("Plexus");
    }
    if (INFILE(_TITLE_FN_DOTSEQN)) {
      INTERESTING("Dotseqn");
    }
    if (INFILE(_TITLE_FN_DSDP)) {
      INTERESTING("DSDP");
    }
    if (INFILE(_TITLE_FN_DVIPDFM)) {
      INTERESTING("dvipdfm");
    }
    if (INFILE(_TITLE_FN_EPICS)) {
      INTERESTING("EPICS");
    }
    if (INFILE(_TITLE_FN_EUROSYM)) {
      INTERESTING("Eurosym");
    }
    if (INFILE(_TITLE_FN_GL2PS)) {
      INTERESTING("GL2PS");
    }
    if (INFILE(_TITLE_FN_GLULXE)) {
      INTERESTING("Glulxe");
    }
    if (INFILE(_TITLE_FN_GLWTPL)) {
      INTERESTING("GLWTPL");
    }
    if (INFILE(_TITLE_FN_GNUPLOT)) {
      INTERESTING("gnuplot");
    }
    if (INFILE(_TITLE_FN_IMLIB2)) {
      INTERESTING("Imlib2");
    }
    if (INFILE(_TITLE_FN_LATEX2E)) {
      INTERESTING("Latex2e");
    }
    if (INFILE(_TITLE_FN_LEPTONICA)) {
      INTERESTING("Leptonica");
    }
    if (INFILE(_TITLE_FN_MAKEINDEX)) {
      INTERESTING("MakeIndex");
    }
    if (INFILE(_TITLE_FN_MITNFA)) {
      INTERESTING("MITNFA");
    }
    if (INFILE(_TITLE_FN_MPICH2)) {
      INTERESTING("mpich2");
    }
    if (INFILE(_TITLE_FN_MULTICS)) {
      INTERESTING("Multics");
    }
    if (INFILE(_TITLE_FN_NAUMEN)) {
      INTERESTING("Naumen");
    }
    if (INFILE(_TITLE_FN_NET_SNMP)) {
      INTERESTING("Net-SNMP");
    }
    if (INFILE(_TITLE_FN_NETCDF)) {
      INTERESTING("NetCDF");
    }
    if (INFILE(_TITLE_FN_NEWSLETR)) {
      INTERESTING("Newsletr");
    }
    if (INFILE(_TITLE_FN_NOWEB)) {
      INTERESTING("Noweb");
    }
    if (INFILE(_TITLE_FN_DSL)) {
      INTERESTING("DSL");
    }
    if (INFILE(_TITLE_FN_PSFRAG)) {
      INTERESTING("psfrag");
    }
    if (INFILE(_TITLE_FN_PSUTILS)) {
      INTERESTING("psutils");
    }
    if (INFILE(_TITLE_FN_QHULL)) {
      INTERESTING("Qhull");
    }
    if (INFILE(_TITLE_FN_RDISC)) {
      INTERESTING("Rdisc");
    }
    if (INFILE(_TITLE_FN_SAXPATH)) {
      INTERESTING("Saxpath");
    }
    if (INFILE(_TITLE_FN_WSUIPA)) {
      INTERESTING("Wsuipa");
    }
    if (INFILE(_TITLE_FN_XINETD)) {
      INTERESTING("xinetd");
    }
    if (INFILE(_TITLE_FN_XSKAT)) {
      INTERESTING("XSkat");
    }
    if (INFILE(_TITLE_FN_AUTOCONF_EXCEPTION_2_0)) {
      INTERESTING("Autoconf-exception-2.0");
    }
    if (INFILE(_TITLE_FN_AUTOCONF_EXCEPTION_3_0)) {
      INTERESTING("Autoconf-exception-3.0");
    }
    if (INFILE(_TITLE_FN_BISON_EXCEPTION_2_2)) {
      INTERESTING("Bison-exception-2.2");
    }
    if (INFILE(_TITLE_FN_BSD_2_CLAUSE_FREEBSD)) {
      INTERESTING("BSD-2-Clause-FreeBSD");
    }
    if (INFILE(_TITLE_FN_BSD_3_CLAUSE_NO_MILITARY_LICENSE)) {
      INTERESTING("BSD-3-Clause-No-Military-License");
    }
    if (INFILE(_TITLE_FN_BSD_3_CLAUSE_NO_NUCLEAR_WARRANTY)) {
      INTERESTING("BSD-3-Clause-No-Nuclear-Warranty");
    }
    if (INFILE(_TITLE_FN_CLISP_EXCEPTION_2_0)) {
      INTERESTING("CLISP-exception-2.0");
    }
    if (INFILE(_TITLE_FN_ECOS_EXCEPTION_2_0)) {
      INTERESTING("eCos-exception-2.0");
    }
    if (INFILE(_TITLE_FN_FAWKES_RUNTIME_EXCEPTION)) {
      INTERESTING("Fawkes-Runtime-exception");
    }
    if (INFILE(_TITLE_FN_FLTK_EXCEPTION)) {
      INTERESTING("FLTK-exception");
    }
    if (INFILE(_TITLE_FN_FONT_EXCEPTION_2_0)) {
      INTERESTING("Font-exception-2.0");
    }
    if (INFILE(_TITLE_FN_FREERTOS_EXCEPTION_2_0)) {
      INTERESTING("freertos-exception-2.0");
    }
    if (INFILE(_TITLE_FN_GNU_JAVAMAIL_EXCEPTION)) {
      INTERESTING("gnu-javamail-exception");
    }
    if (INFILE(_TITLE_FN_OPENVPN_OPENSSL_EXCEPTION)) {
      INTERESTING("openvpn-openssl-exception");
    }
    if (INFILE(_TITLE_FN_SMAIL_GPL)) {
      INTERESTING("SMAIL-GPL");
    }
    if (INFILE(_TITLE_FN_DUAL_LICENSE)) {
      INTERESTING("Dual-license");
    }
    if (INFILE(_TITLE_FN_GPL_3_0_LINKING_SOURCE_EXCEPTION)) {
      INTERESTING("GPL-3.0-linking-source-exception");
    }
    if (INFILE(_TITLE_FN_INNOSETUP)) {
      INTERESTING("InnoSetup");
    }
    if (INFILE(_TITLE_FN_LPPL_1_3)) {
      INTERESTING("LPPL-1.3");
    }
    if (INFILE(_TITLE_FN_MINPACK)) {
      INTERESTING("Minpack");
    }
    if (INFILE(_TITLE_FN_MPL_1_1_STYLE)) {
      INTERESTING("MPL-1.1-style");
    }
    if (INFILE(_TITLE_FN_MS_LPL)) {
      INTERESTING("MS-LPL");
    }
    if (INFILE(_TITLE_FN_MX4J_1_0)) {
      INTERESTING("MX4J-1.0");
    }
    if (INFILE(_TITLE_FN_BSD_3_CLAUSE_NO_NUCLEAR_LICENSE_2014)) {
      INTERESTING("BSD-3-Clause-No-Nuclear-License-2014");
    }
    if (INFILE(_TITLE_FN_UNLICENSE)) {
      INTERESTING("Unlicense");
    }
    if (INFILE(_TITLE_FN_TTYP0)) {
      INTERESTING("TTYP0");
    }
  }
  /* canonical URLs: the path names the license */
  if (URL_INFILE(_URL_LGPL_20_LIBRARY)) {
    INTERESTING("LGPL-2.0-only");
  }
  if (URL_INFILE(_URL_AUTOCONF_EXC_30)) {
    INTERESTING("Autoconf-exception-3.0");
  }
  if (URL_INFILE(_URL_GCC_EXC_31)) {
    INTERESTING("GCC-exception-3.1");
  }
  if (URL_INFILE(_URL_APACHE_20_TXT)) {
    INTERESTING("Apache-2.0");
  }
  if (URL_INFILE(_URL_PYTHON_DOCS)) {
    INTERESTING("Python-2.0");
  }
  if (URL_INFILE(_URL_CECILL_B)) {
    INTERESTING("CECILL-B");
  }
  if (URL_INFILE(_URL_CECILL_C)) {
    INTERESTING("CECILL-C");
  }
  if (URL_INFILE(_URL_CECILL_20)) {
    INTERESTING("CECILL-2.0");
  }
  if (URL_INFILE(_URL_CECILL_10)) {
    INTERESTING("CECILL-1.0");
  }
  if (URL_INFILE(_URL_ODBL_10)) {
    INTERESTING("ODbL-1.0");
  }
  if (URL_INFILE(_URL_PDDL_10)) {
    INTERESTING("PDDL-1.0");
  }
  if (URL_INFILE(_URL_ODC_BY_10)) {
    INTERESTING("ODC-By-1.0");
  }
  if (URL_INFILE(_URL_PHP_301)) {
    INTERESTING("PHP-3.01");
  }
  else if (URL_INFILE(_URL_PHP_30)) {
    INTERESTING("PHP-3.0");
  }
  if (URL_INFILE(_URL_ARTISTIC_10)) {
    INTERESTING("Artistic-1.0");
  }
  if (URL_INFILE(_URL_ARTISTIC_20)) {
    INTERESTING("Artistic-2.0");
  }
  if (URL_INFILE(_URL_EDL_10)) {
    INTERESTING("EDL-1.0");
  }
  if (URL_INFILE(_URL_OPENSSL_SRC)) {
    INTERESTING("OpenSSL");
  }
  if (URL_INFILE(_URL_GOLANG)) {
    INTERESTING("BSD-3-Clause");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Bahyph))) {
    INTERESTING("Bahyph");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Baekmuk))) {
    INTERESTING("Baekmuk");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Barr))) {
    INTERESTING("Barr");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Beerware))) {
    INTERESTING("Beerware");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BitTorrent_10))) {
    INTERESTING("BitTorrent-1.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_BitTorrent_11))) {
    INTERESTING("BitTorrent-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_blessing))) {
    INTERESTING("blessing");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BlueOak_100))) {
    INTERESTING("BlueOak-1.0.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BSL_10))) {
    INTERESTING("BSL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Borceux))) {
    INTERESTING("Borceux");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_0BSD))) {
    INTERESTING("0BSD");
  }
  if (hasSpdxDecl && (INFILE(_SPDX_bzip2_105) || INFILE(_SPDX_bzip2_106))) {
    INTERESTING("bzip2-1.0.6");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Caldera))) {
    INTERESTING("Caldera");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_PDDC))) {
    INTERESTING("CC-PDDC");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CERN_OHL_P_20))) {
    INTERESTING("CERN-OHL-P-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CERN_OHL_S_20))) {
    INTERESTING("CERN-OHL-S-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CERN_OHL_W_20))) {
    INTERESTING("CERN-OHL-W-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CERN_OHL_12))) {
    INTERESTING("CERN-OHL-1.2");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CERN_OHL_11))) {
    INTERESTING("CERN-OHL-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ClArtistic))) {
    INTERESTING("ClArtistic");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CNRI_Jython))) {
    INTERESTING("CNRI-Jython");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CPOL_102))) {
    INTERESTING("CPOL-1.02");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CPAL_10))) {
    INTERESTING("CPAL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CPL_10))) {
    INTERESTING("CPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CAL_10_Combined_Work_Exception) && NOT_INFILE(_LT_CAL_10_NOTICES))) {
    INTERESTING("CAL-1.0-Combined-Work-Exception");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CAL_10))) {
    INTERESTING("CAL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CATOSL_11))) {
    INTERESTING("CATOSL-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Condor_11))) {
    INTERESTING("Condor-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_10))) {
    INTERESTING("CC-BY-1.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_20))) {
    INTERESTING("CC-BY-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_25))) {
    INTERESTING("CC-BY-2.5");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_30_AT))) {
    INTERESTING("CC-BY-3.0-AT");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_30))) {
    INTERESTING("CC-BY-3.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_40))) {
    INTERESTING("CC-BY-4.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_ND_10))) {
    INTERESTING("CC-BY-ND-1.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_ND_20))) {
    INTERESTING("CC-BY-ND-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_ND_25))) {
    INTERESTING("CC-BY-ND-2.5");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_ND_30))) {
    INTERESTING("CC-BY-ND-3.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_ND_40))) {
    INTERESTING("CC-BY-ND-4.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_10))) {
    INTERESTING("CC-BY-NC-1.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_20))) {
    INTERESTING("CC-BY-NC-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_25))) {
    INTERESTING("CC-BY-NC-2.5");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_30))) {
    INTERESTING("CC-BY-NC-3.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_40))) {
    INTERESTING("CC-BY-NC-4.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_ND_10))) {
    INTERESTING("CC-BY-NC-ND-1.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_ND_20))) {
    INTERESTING("CC-BY-NC-ND-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_ND_25))) {
    INTERESTING("CC-BY-NC-ND-2.5");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_ND_30_IGO))) {
    INTERESTING("CC-BY-NC-ND-3.0-IGO");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_ND_30))) {
    INTERESTING("CC-BY-NC-ND-3.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_ND_40))) {
    INTERESTING("CC-BY-NC-ND-4.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_SA_10))) {
    INTERESTING("CC-BY-NC-SA-1.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_SA_20))) {
    INTERESTING("CC-BY-NC-SA-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_SA_25))) {
    INTERESTING("CC-BY-NC-SA-2.5");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_SA_30))) {
    INTERESTING("CC-BY-NC-SA-3.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_SA_40))) {
    INTERESTING("CC-BY-NC-SA-4.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_SA_10))) {
    INTERESTING("CC-BY-SA-1.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_SA_20))) {
    INTERESTING("CC-BY-SA-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_SA_25))) {
    INTERESTING("CC-BY-SA-2.5");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_SA_30_AT))) {
    INTERESTING("CC-BY-SA-3.0-AT");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_SA_30))) {
    INTERESTING("CC-BY-SA-3.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_SA_40))) {
    INTERESTING("CC-BY-SA-4.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CDLA_Permissive_10))) {
    INTERESTING("CDLA-Permissive-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CDLA_Sharing_10))) {
    INTERESTING("CDLA-Sharing-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Crossword))) {
    INTERESTING("Crossword");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CrystalStacker))) {
    INTERESTING("CrystalStacker");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CUA_OPL_10))) {
    INTERESTING("CUA-OPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Cube))) {
    INTERESTING("Cube");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_curl))) {
    INTERESTING("curl");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_D_FSL_10))) {
    INTERESTING("D-FSL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_diffmark))) {
    INTERESTING("diffmark");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_WTFPL))) {
    INTERESTING("WTFPL");
  }
  if (HASTEXT(_SPDX_DOC, REG_EXTENDED) || HASTEXT(_PHR_DOC, REG_EXTENDED)) {
    INTERESTING("DOC");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Dotseqn))) {
    INTERESTING("Dotseqn");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_DSDP))) {
    INTERESTING("DSDP");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_dvipdfm))) {
    INTERESTING("dvipdfm");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_EPL_10))) {
    INTERESTING("EPL-1.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_EPL_20))) {
    INTERESTING("EPL-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ECL_10))) {
    INTERESTING("ECL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ECL_20))) {
    INTERESTING("ECL-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_eGenix))) {
    INTERESTING("eGenix");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_EFL_10))) {
    INTERESTING("EFL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_EFL_20))) {
    INTERESTING("EFL-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Entessa))) {
    INTERESTING("Entessa");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_EPICS))) {
    INTERESTING("EPICS");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ErlPL_11))) {
    INTERESTING("ErlPL-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_etalab_20))) {
    INTERESTING("etalab-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_EUDatagrid))) {
    INTERESTING("EUDatagrid");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_EUPL_10))) {
    INTERESTING("EUPL-1.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_EUPL_11))) {
    INTERESTING("EUPL-1.1");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_EUPL_12))) {
    INTERESTING("EUPL-1.2");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Eurosym))) {
    INTERESTING("Eurosym");
  }
  if (HASTEXT(_SPDX_Fair, REG_EXTENDED) || HASTEXT(_PHR_Fair, REG_EXTENDED)) {
    INTERESTING("Fair");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Frameworx_10))) {
    INTERESTING("Frameworx-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_FreeImage))) {
    INTERESTING("FreeImage");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_FSFAP))) {
    INTERESTING("FSFAP");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_FSFULLRWD))) {
    INTERESTING("FSFULLRWD");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_FSFULLRSD))) {
    INTERESTING("FSFULLRSD");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_FSFULLR))) {
    INTERESTING("FSFULLR");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_FSFUL))) {
    INTERESTING("FSFUL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Giftware))) {
    INTERESTING("Giftware");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GL2PS))) {
    INTERESTING("GL2PS");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Glulxe))) {
    INTERESTING("Glulxe");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GFDL_11_invariants_or_later))) {
    INTERESTING("GFDL-1.1-invariants-or-later");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_11_no_invariants_or_later))) {
    INTERESTING("GFDL-1.1-no-invariants-or-later");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_11_invariants_only))) {
    INTERESTING("GFDL-1.1-invariants-only");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_11_no_invariants_only))) {
    INTERESTING("GFDL-1.1-no-invariants-only");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_11_or_later))
      || HASTEXT(_SPDX_GFDL_11plus, REG_EXTENDED)
      || HASTEXT(_PHR_GFDL_11plus, REG_EXTENDED))
  {
    INTERESTING("GFDL-1.1-or-later");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_11))) {
    INTERESTING("GFDL-1.1-only");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_12_invariants_or_later))) {
    INTERESTING("GFDL-1.2-invariants-or-later");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_12_no_invariants_or_later))) {
    INTERESTING("GFDL-1.2-no-invariants-or-later");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_12_invariants_only))) {
    INTERESTING("GFDL-1.2-invariants-only");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_12_no_invariants_only))) {
    INTERESTING("GFDL-1.2-no-invariants-only");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_12_or_later))
      || HASTEXT(_SPDX_GFDL_12plus, REG_EXTENDED)
      || HASTEXT(_PHR_GFDL_12plus, REG_EXTENDED))
  {
    INTERESTING("GFDL-1.2-or-later");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_12))) {
    INTERESTING("GFDL-1.2-only");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_13_invariants_or_later))) {
    INTERESTING("GFDL-1.3-invariants-or-later");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_13_no_invariants_or_later))) {
    INTERESTING("GFDL-1.3-no-invariants-or-later");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_13_invariants_only))) {
    INTERESTING("GFDL-1.3-invariants-only");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_13_no_invariants_only))) {
    INTERESTING("GFDL-1.3-no-invariants-only");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_13_or_later))
      || HASTEXT(_SPDX_GFDL_13plus, REG_EXTENDED)
      || HASTEXT(_PHR_GFDL_13plus, REG_EXTENDED))
  {
    INTERESTING("GFDL-1.3-or-later");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_GFDL_13))) {
    INTERESTING("GFDL-1.3-only");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GLWTPL)) || (hasSpdxDecl && INFILE(_SPDX_GLWTPL_text))) {
    INTERESTING("GLWTPL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_gnuplot))) {
    INTERESTING("gnuplot");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_gSOAP_13b))) {
    INTERESTING("gSOAP-1.3b");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Gutmann))) {
    INTERESTING("Gutmann");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HaskellReport))) {
    INTERESTING("HaskellReport");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Hippocratic_21))) {
    INTERESTING("Hippocratic-2.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_sell_variant))) {
    INTERESTING("HPND-sell-variant");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_HPND))) {
    INTERESTING("HPND");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_IBM_pibs))) {
    INTERESTING("IBM-pibs");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_IPL_10))) {
    INTERESTING("IPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ImageMagick))) {
    INTERESTING("ImageMagick");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_iMatix))) {
    INTERESTING("iMatix");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Imlib2))) {
    INTERESTING("Imlib2");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_IJG))) {
    INTERESTING("IJG");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Info_ZIP))) {
    INTERESTING("Info-ZIP");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Interbase_10))) {
    INTERESTING("Interbase-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_IPA))) {
    INTERESTING("IPA");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ISC))) {
    INTERESTING("ISC");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_JasPer_20))) {
    INTERESTING("JasPer-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_JPNIC))) {
    INTERESTING("JPNIC");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_JSON))) {
    INTERESTING("JSON");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Latex2e))) {
    INTERESTING("Latex2e");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Leptonica))) {
    INTERESTING("Leptonica");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LGPLLR))) {
    INTERESTING("LGPLLR");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_libpng_20))) {
    INTERESTING("libpng-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_Libpng))) {
    INTERESTING("Libpng");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_libselinux_10))) {
    INTERESTING("libselinux-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_libtiff))) {
    INTERESTING("libtiff");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LAL_12))) {
    INTERESTING("LAL-1.2");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LAL_13)) || (hasSpdxDecl && INFILE(_SPDX_LAL_13_text))) {
    INTERESTING("LAL-1.3");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LiLiQ_P_11))) {
    INTERESTING("LiLiQ-P-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LiLiQ_Rplus_11))) {
    INTERESTING("LiLiQ-Rplus-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LiLiQ_R_11))) {
    INTERESTING("LiLiQ-R-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Linux_OpenIB))) {
    INTERESTING("Linux-OpenIB");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LPL_102))) {
    INTERESTING("LPL-1.02");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_LPL_10))) {
    INTERESTING("LPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LPPL_10))) {
    INTERESTING("LPPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LPPL_11))) {
    INTERESTING("LPPL-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LPPL_12))) {
    INTERESTING("LPPL-1.2");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LPPL_13a))) {
    INTERESTING("LPPL-1.3a");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LPPL_13c))) {
    INTERESTING("LPPL-1.3c");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MakeIndex))) {
    INTERESTING("MakeIndex");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MTLL))) {
    INTERESTING("MTLL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MS_PL))) {
    INTERESTING("MS-PL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MS_RL))) {
    INTERESTING("MS-RL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MirOS))) {
    INTERESTING("MirOS");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MITNFA))) {
    INTERESTING("MITNFA");
  }
  if (!lmem[_fREAL] && (hasSpdxDecl && INFILE(_SPDX_Motosoto))) {
    INTERESTING("Motosoto");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_mpich2))) {
    INTERESTING("mpich2");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MulanPSL_20))) {
    INTERESTING("MulanPSL-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_MulanPSL_10))) {
    INTERESTING("MulanPSL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Multics))) {
    INTERESTING("Multics");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Mup))) {
    INTERESTING("Mup");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NASA_13))) {
    INTERESTING("NASA-1.3");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Naumen))) {
    INTERESTING("Naumen");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NBPL_10))) {
    INTERESTING("NBPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NCGL_UK_20))) {
    INTERESTING("NCGL-UK-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Net_SNMP))) {
    INTERESTING("Net-SNMP");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NetCDF))) {
    INTERESTING("NetCDF");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NGPL))) {
    INTERESTING("NGPL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NIST_PD_fallback))) {
    INTERESTING("NIST-PD-fallback");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_NIST_PD))) {
    INTERESTING("NIST-PD");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NOSL))) {
    INTERESTING("NOSL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NPL_10))) {
    INTERESTING("NPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NPL_11))) {
    INTERESTING("NPL-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Newsletr))) {
    INTERESTING("Newsletr");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NLPL))) {
    INTERESTING("NLPL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Nokia)) && NOT_INFILE(_LT_OPENSSL_NOKIA)) {
    INTERESTING("Nokia");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NPOSL_30))) {
    INTERESTING("NPOSL-3.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NLOD_10)) || (hasSpdxDecl && INFILE(_SPDX_NLOD_10_text))) {
    INTERESTING("NLOD-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Noweb))) {
    INTERESTING("Noweb");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NRL))) {
    INTERESTING("NRL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NTP_0))) {
    INTERESTING("NTP-0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_NTP))) {
    INTERESTING("NTP");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Nunit))) {
    INTERESTING("Nunit");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_O_UDA_10))) {
    INTERESTING("O-UDA-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OCLC_20))) {
    INTERESTING("OCLC-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ODbL_10))) {
    INTERESTING("ODbL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OGC_10))) {
    INTERESTING("OGC-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_PDDL_10))) {
    INTERESTING("PDDL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OCCT_PL))) {
    INTERESTING("OCCT-PL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ODC_By_10))) {
    INTERESTING("ODC-By-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OGL_Canada_20)) || (hasSpdxDecl && INFILE(_SPDX_OGL_Canada_20_text))) {
    INTERESTING("OGL-Canada-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OGL_UK_10))) {
    INTERESTING("OGL-UK-1.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OGL_UK_20))) {
    INTERESTING("OGL-UK-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OGL_UK_30))) {
    INTERESTING("OGL-UK-3.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OGTSL))) {
    INTERESTING("OGTSL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_11))) {
    INTERESTING("OLDAP-1.1");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_12))) {
    INTERESTING("OLDAP-1.2");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_13))) {
    INTERESTING("OLDAP-1.3");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_14))) {
    INTERESTING("OLDAP-1.4");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_201))) {
    INTERESTING("OLDAP-2.0.1");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_20))) {
    INTERESTING("OLDAP-2.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_21))) {
    INTERESTING("OLDAP-2.1");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_221))) {
    INTERESTING("OLDAP-2.2.1");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_222))) {
    INTERESTING("OLDAP-2.2.2");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_22))) {
    INTERESTING("OLDAP-2.2");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_23))) {
    INTERESTING("OLDAP-2.3");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_24))) {
    INTERESTING("OLDAP-2.4");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_25))) {
    INTERESTING("OLDAP-2.5");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_26))) {
    INTERESTING("OLDAP-2.6");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_27))) {
    INTERESTING("OLDAP-2.7");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_OLDAP_28))) {
    INTERESTING("OLDAP-2.8");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OML))) {
    INTERESTING("OML");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OPL_10))) {
    INTERESTING("OPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OSL_10))) {
    INTERESTING("OSL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OSL_11))) {
    INTERESTING("OSL-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OSL_20))) {
    INTERESTING("OSL-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OSL_21))) {
    INTERESTING("OSL-2.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OSL_30))) {
    INTERESTING("OSL-3.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OSET_PL_21))) {
    INTERESTING("OSET-PL-2.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Parity_700))) {
    INTERESTING("Parity-7.0.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_Parity_600)) || (hasSpdxDecl && INFILE(_SPDX_Parity_600_text))) {
    INTERESTING("Parity-6.0.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_PHP_301))) {
    INTERESTING("PHP-3.01");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_PHP_30))) {
    INTERESTING("PHP-3.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Plexus))) {
    INTERESTING("Plexus");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_PolyForm_Noncommercial_100))) {
    INTERESTING("PolyForm-Noncommercial-1.0.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_PolyForm_Small_Business_100))) {
    INTERESTING("PolyForm-Small-Business-1.0.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_PostgreSQL))) {
    INTERESTING("PostgreSQL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_PSF_20))) {
    INTERESTING("PSF-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_psfrag))) {
    INTERESTING("psfrag");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_psutils))) {
    INTERESTING("psutils");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Python_20))) {
    INTERESTING("Python-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_QPL_10))) {
    INTERESTING("QPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Qhull))) {
    INTERESTING("Qhull");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Rdisc))) {
    INTERESTING("Rdisc");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_RPSL_10))) {
    INTERESTING("RPSL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_RPL_11))) {
    INTERESTING("RPL-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_RPL_15))) {
    INTERESTING("RPL-1.5");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_RHeCos_11))) {
    INTERESTING("RHeCos-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_RSCPL))) {
    INTERESTING("RSCPL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_RSA_MD))) {
    INTERESTING("RSA-MD");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Ruby))) {
    INTERESTING("Ruby");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SAX_PD))) {
    INTERESTING("SAX-PD");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Saxpath))) {
    INTERESTING("Saxpath");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SHL_051))) {
    INTERESTING("SHL-0.51");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_SHL_05))) {
    INTERESTING("SHL-0.5");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SCEA))) {
    INTERESTING("SCEA");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SWL))) {
    INTERESTING("SWL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SMPPL))) {
    INTERESTING("SMPPL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Sendmail_823))) {
    INTERESTING("Sendmail-8.23");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_Sendmail))) {
    INTERESTING("Sendmail");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SGI_B_10))) {
    INTERESTING("SGI-B-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SGI_B_11))) {
    INTERESTING("SGI-B-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SGI_B_20))) {
    INTERESTING("SGI-B-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SimPL_20))) {
    INTERESTING("SimPL-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Sleepycat))) {
    INTERESTING("Sleepycat");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SNIA))) {
    INTERESTING("SNIA");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Spencer_86))) {
    INTERESTING("Spencer-86");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Spencer_94))) {
    INTERESTING("Spencer-94");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Spencer_99))) {
    INTERESTING("Spencer-99");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SMLNJ))) {
    INTERESTING("SMLNJ");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SSH_OpenSSH))) {
    INTERESTING("SSH-OpenSSH");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SSH_short))) {
    INTERESTING("SSH-short");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SSPL_10))) {
    INTERESTING("SSPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SugarCRM_113))) {
    INTERESTING("SugarCRM-1.1.3");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SISSL_12))) {
    INTERESTING("SISSL-1.2");
  }
  else if (!lmem[_fREAL] && (hasSpdxDecl && INFILE(_SPDX_SISSL))) {
    INTERESTING("SISSL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SPL_10))) {
    INTERESTING("SPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Watcom_10))) {
    INTERESTING("Watcom-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_TAPR_OHL_10))) {
    INTERESTING("TAPR-OHL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_TCP_wrappers))) {
    INTERESTING("TCP-wrappers");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Unlicense))) {
    INTERESTING("Unlicense");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_TMate))) {
    INTERESTING("TMate");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_TORQUE_11))) {
    INTERESTING("TORQUE-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_TOSL))) {
    INTERESTING("TOSL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_TU_Berlin_10))) {
    INTERESTING("TU-Berlin-1.0");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_TU_Berlin_20))) {
    INTERESTING("TU-Berlin-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_UCL_10))) {
    INTERESTING("UCL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Unicode_DFS_2015))) {
    INTERESTING("Unicode-DFS-2015");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Unicode_DFS_2016))) {
    INTERESTING("Unicode-DFS-2016");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Unicode_TOU))) {
    INTERESTING("Unicode-TOU");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_UPL_10))) {
    INTERESTING("UPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NCSA))) {
    INTERESTING("NCSA");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Vim))) {
    INTERESTING("Vim");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_VOSTROM))) {
    INTERESTING("VOSTROM");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_VSL_10))) {
    INTERESTING("VSL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_W3C_20150513))) {
    INTERESTING("W3C-20150513");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_W3C_19980720))) {
    INTERESTING("W3C-19980720");
  }
  else if ((hasSpdxDecl && INFILE(_SPDX_W3C))) {
    INTERESTING("W3C");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Wsuipa))) {
    INTERESTING("Wsuipa");
  }
  if (!lmem[_fREAL] && (hasSpdxDecl && INFILE(_SPDX_Xnet))) {
    INTERESTING("Xnet");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_X11))) {
    INTERESTING("X11");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Xerox))) {
    INTERESTING("Xerox");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_XFree86_11))) {
    INTERESTING("XFree86-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_xinetd))) {
    INTERESTING("xinetd");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_xpp))) {
    INTERESTING("xpp");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_XSkat))) {
    INTERESTING("XSkat");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_YPL_10))) {
    INTERESTING("YPL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_YPL_11))) {
    INTERESTING("YPL-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Zed))) {
    INTERESTING("Zed");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Zend_20))) {
    INTERESTING("Zend-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Zimbra_13))) {
    INTERESTING("Zimbra-1.3");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Zimbra_14))) {
    INTERESTING("Zimbra-1.4");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_TTWL))) {
    INTERESTING("TTWL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_COIL_10))) {
    INTERESTING("COIL-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HIDAPI))) {
    INTERESTING("HIDAPI");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ulem))) {
    INTERESTING("ulem");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_UnixCrypt))) {
    INTERESTING("UnixCrypt");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_fwlw))) {
    INTERESTING("fwlw");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_McPhee_slideshow))) {
    INTERESTING("McPhee-slideshow");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MIPS))) {
    INTERESTING("MIPS");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MPEG_SSG))) {
    INTERESTING("MPEG-SSG");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NLOD_20))) {
    INTERESTING("NLOD-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LPD_document))) {
    INTERESTING("LPD-document");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SchemeReport))) {
    INTERESTING("SchemeReport");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_softSurfer))) {
    INTERESTING("softSurfer");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_swrule))) {
    INTERESTING("swrule");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_threeparttable))) {
    INTERESTING("threeparttable");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Widget_Workshop))) {
    INTERESTING("Widget-Workshop");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Zeeff))) {
    INTERESTING("Zeeff");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_DEC_3_Clause))) {
    INTERESTING("DEC-3-Clause");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Kastrup))) {
    INTERESTING("Kastrup");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_DL_DE_BY_20))) {
    INTERESTING("DL-DE-BY-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_DL_DE_ZERO_20))) {
    INTERESTING("DL-DE-ZERO-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Lucida_Bitmap_Fonts))) {
    INTERESTING("Lucida-Bitmap-Fonts");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ISO_permission))) {
    INTERESTING("ISO-permission");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NYSL_0_9982))) {
    INTERESTING("NYSL-0.9982");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LicenseRef_musl_exception))) {
    INTERESTING("musl-exception");
  }
  /* Variants whose id begins with another id */
  if ((hasSpdxDecl && INFILE(_SPDX_AML_glslang))) {
    INTERESTING("AML-glslang");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ANTLR_PD_fallback))) {
    INTERESTING("ANTLR-PD-fallback");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BSD_2_Clause_Darwin))) {
    INTERESTING("BSD-2-Clause-Darwin");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BSD_2_Clause_first_lines))) {
    INTERESTING("BSD-2-Clause-first-lines");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BSD_2_Clause_pkgconf_disclaimer))) {
    INTERESTING("BSD-2-Clause-pkgconf-disclaimer");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BSD_3_Clause_acpica))) {
    INTERESTING("BSD-3-Clause-acpica");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BSD_3_Clause_flex))) {
    INTERESTING("BSD-3-Clause-flex");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BSD_3_Clause_HP))) {
    INTERESTING("BSD-3-Clause-HP");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BSD_3_Clause_Modification))) {
    INTERESTING("BSD-3-Clause-Modification");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BSD_3_Clause_No_Military_License))) {
    INTERESTING("BSD-3-Clause-No-Military-License");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BSD_3_Clause_Sun))) {
    INTERESTING("BSD-3-Clause-Sun");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BSD_3_Clause_Tso))) {
    INTERESTING("BSD-3-Clause-Tso");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_BSD_4_Clause_Shortened))) {
    INTERESTING("BSD-4-Clause-Shortened");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Caldera_no_preamble))) {
    INTERESTING("Caldera-no-preamble");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_25_AU))) {
    INTERESTING("CC-BY-2.5-AU");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_30_AU))) {
    INTERESTING("CC-BY-3.0-AU");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_30_DE))) {
    INTERESTING("CC-BY-3.0-DE");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_30_IGO))) {
    INTERESTING("CC-BY-3.0-IGO");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_30_NL))) {
    INTERESTING("CC-BY-3.0-NL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_30_US))) {
    INTERESTING("CC-BY-3.0-US");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_30_DE))) {
    INTERESTING("CC-BY-NC-3.0-DE");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_ND_30_DE))) {
    INTERESTING("CC-BY-NC-ND-3.0-DE");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_SA_20_DE))) {
    INTERESTING("CC-BY-NC-SA-2.0-DE");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_SA_20_FR))) {
    INTERESTING("CC-BY-NC-SA-2.0-FR");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_SA_20_UK))) {
    INTERESTING("CC-BY-NC-SA-2.0-UK");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_SA_30_DE))) {
    INTERESTING("CC-BY-NC-SA-3.0-DE");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_NC_SA_30_IGO))) {
    INTERESTING("CC-BY-NC-SA-3.0-IGO");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_ND_30_DE))) {
    INTERESTING("CC-BY-ND-3.0-DE");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_SA_20_UK))) {
    INTERESTING("CC-BY-SA-2.0-UK");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_SA_30_DE))) {
    INTERESTING("CC-BY-SA-3.0-DE");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CC_BY_SA_30_IGO))) {
    INTERESTING("CC-BY-SA-3.0-IGO");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_FSFAP_no_warranty_disclaimer))) {
    INTERESTING("FSFAP-no-warranty-disclaimer");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_DEC))) {
    INTERESTING("HPND-DEC");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_doc))) {
    INTERESTING("HPND-doc");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_doc_sell))) {
    INTERESTING("HPND-doc-sell");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_export2_US))) {
    INTERESTING("HPND-export2-US");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_export_US_acknowledgement))) {
    INTERESTING("HPND-export-US-acknowledgement");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_export_US))) {
    INTERESTING("HPND-export-US");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_export_US_modify))) {
    INTERESTING("HPND-export-US-modify");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_Fenneberg_Livingston))) {
    INTERESTING("HPND-Fenneberg-Livingston");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_INRIA_IMAG))) {
    INTERESTING("HPND-INRIA-IMAG");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_Intel))) {
    INTERESTING("HPND-Intel");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_Kevlin_Henney))) {
    INTERESTING("HPND-Kevlin-Henney");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_Markus_Kuhn))) {
    INTERESTING("HPND-Markus-Kuhn");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_merchantability_variant))) {
    INTERESTING("HPND-merchantability-variant");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_MIT_disclaimer))) {
    INTERESTING("HPND-MIT-disclaimer");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_Netrek))) {
    INTERESTING("HPND-Netrek");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_Pbmplus))) {
    INTERESTING("HPND-Pbmplus");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_sell_MIT_disclaimer_xserver))) {
    INTERESTING("HPND-sell-MIT-disclaimer-xserver");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_sell_regexpr))) {
    INTERESTING("HPND-sell-regexpr");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_sell_variant_critical_systems))) {
    INTERESTING("HPND-sell-variant-critical-systems");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_sell_variant_MIT_disclaimer))) {
    INTERESTING("HPND-sell-variant-MIT-disclaimer");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_sell_variant_MIT_disclaimer_rev))) {
    INTERESTING("HPND-sell-variant-MIT-disclaimer-rev");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_SMC))) {
    INTERESTING("HPND-SMC");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_UC))) {
    INTERESTING("HPND-UC");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_HPND_UC_export_US))) {
    INTERESTING("HPND-UC-export-US");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_IJG_short))) {
    INTERESTING("IJG-short");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_ISC_Veillard))) {
    INTERESTING("ISC-Veillard");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Latex2e_translated_notice))) {
    INTERESTING("Latex2e-translated-notice");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_libpng_1635))) {
    INTERESTING("libpng-1.6.35");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MIT_Click))) {
    INTERESTING("MIT-Click");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MIT_Festival))) {
    INTERESTING("MIT-Festival");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MIT_Khronos_old))) {
    INTERESTING("MIT-Khronos-old");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MIT_Modern_Variant))) {
    INTERESTING("MIT-Modern-Variant");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MIT_open_group))) {
    INTERESTING("MIT-open-group");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MIT_STK))) {
    INTERESTING("MIT-STK");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MIT_testregex))) {
    INTERESTING("MIT-testregex");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_MIT_Wu))) {
    INTERESTING("MIT-Wu");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_NIST_PD_TNT))) {
    INTERESTING("NIST-PD-TNT");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OpenSSL_standalone))) {
    INTERESTING("OpenSSL-standalone");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Python_201))) {
    INTERESTING("Python-2.0.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_QPL_10_INRIA_2004))) {
    INTERESTING("QPL-1.0-INRIA-2004");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Ruby_pty))) {
    INTERESTING("Ruby-pty");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_SAX_PD_20))) {
    INTERESTING("SAX-PD-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Sendmail_Open_Source_11))) {
    INTERESTING("Sendmail-Open-Source-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Unlicense_libtelnet))) {
    INTERESTING("Unlicense-libtelnet");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Unlicense_libwhirlpool))) {
    INTERESTING("Unlicense-libwhirlpool");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_X11_distribute_modifications_variant))) {
    INTERESTING("X11-distribute-modifications-variant");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_X11_no_permit_persons))) {
    INTERESTING("X11-no-permit-persons");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_X11_swapped))) {
    INTERESTING("X11-swapped");
  }
  return;
}

/**
 * Find copyleft exceptions
 *
 */
void copyleftExceptions(char *filetext, int size, int isML, int isPS)
{
  /* no _SPDX_ footprint matches unless this prefix does; INFILE caches it */
  int hasSpdxDecl = INFILE(_PHR_SPDX_DECLARATION);

  if ((hasSpdxDecl && INFILE(_SPDX_389_exception))) {
    INTERESTING("389-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GNAT_exception))) {
    INTERESTING("GNAT-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_mxml_exception))) {
    INTERESTING("mxml-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Asterisk_exception))) {
    INTERESTING("Asterisk-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Autoconf_exception_generic_3_0))) {
    INTERESTING("Autoconf-exception-generic-3.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_polyparse_exception))) {
    INTERESTING("polyparse-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GNOME_examples_exception))) {
    INTERESTING("GNOME-examples-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GStreamer_exception_2005))) {
    INTERESTING("GStreamer-exception-2005");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GStreamer_exception_2008))) {
    INTERESTING("GStreamer-exception-2008");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_harbour_exception))) {
    INTERESTING("harbour-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Independent_modules_exception))) {
    INTERESTING("Independent-modules-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_KiCad_libraries_exception))) {
    INTERESTING("KiCad-libraries-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LLGPL))) {
    INTERESTING("LLGPL");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_fmt_exception))) {
    INTERESTING("fmt-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_UBDL_exception))) {
    INTERESTING("UBDL-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Swift_exception))) {
    INTERESTING("Swift-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OCaml_LGPL_linking_exception))) {
    INTERESTING("OCaml-LGPL-linking-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Qt_GPL_exception_10))) {
    INTERESTING("Qt-GPL-exception-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Qt_LGPL_exception_11))) {
    INTERESTING("Qt-LGPL-exception-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Digia_Qt_LGPL_exception_11))) {
    INTERESTING("Digia-Qt-LGPL-exception-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Universal_FOSS_exception_10))) {
    INTERESTING("Universal-FOSS-exception-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Autoconf_exception_20))) {
    INTERESTING("Autoconf-exception-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Autoconf_exception_30))) {
    INTERESTING("Autoconf-exception-3.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Bison_exception_22))) {
    INTERESTING("Bison-exception-2.2");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Bootloader_exception))) {
    INTERESTING("Bootloader-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Classpath_exception_20))) {
    INTERESTING("Classpath-exception-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_CLISP_exception_20))) {
    INTERESTING("CLISP-exception-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_DigiRule_FOSS_exception))) {
    INTERESTING("DigiRule-FOSS-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_eCos_exception_20))) {
    INTERESTING("eCos-exception-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Fawkes_Runtime_exception))) {
    INTERESTING("Fawkes-Runtime-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_FLTK_exception))) {
    INTERESTING("FLTK-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Font_exception_20))) {
    INTERESTING("Font-exception-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_freertos_exception_20))) {
    INTERESTING("freertos-exception-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GCC_exception_20))) {
    INTERESTING("GCC-exception-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GCC_exception_31))) {
    INTERESTING("GCC-exception-3.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_gnu_javamail_exception))) {
    INTERESTING("gnu-javamail-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_i2p_gpl_java_exception))) {
    INTERESTING("i2p-gpl-java-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Libtool_exception))) {
    INTERESTING("Libtool-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Linux_syscall_note))) {
    INTERESTING("Linux-syscall-note");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LLVM_exception))) {
    INTERESTING("LLVM-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LZMA_exception))) {
    INTERESTING("LZMA-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_mif_exception))) {
    INTERESTING("mif-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Nokia_Qt_exception_11))) {
    INTERESTING("Nokia-Qt-exception-1.1");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OCCT_exception_10))) {
    INTERESTING("OCCT-exception-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_OpenJDK_assembly_exception_10))) {
    INTERESTING("OpenJDK-assembly-exception-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_openvpn_openssl_exception))) {
    INTERESTING("openvpn-openssl-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_Qwt_exception_10))) {
    INTERESTING("Qwt-exception-1.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_u_boot_exception_20))) {
    INTERESTING("u-boot-exception-2.0");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_WxWindows_exception_31))) {
    INTERESTING("WxWindows-exception-3.1");
  }
  /* Variants whose id begins with another id */
  if ((hasSpdxDecl && INFILE(_SPDX_Classpath_exception_20_short))) {
    INTERESTING("Classpath-exception-2.0-short");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GCC_exception_20_note))) {
    INTERESTING("GCC-exception-2.0-note");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GPL_30_389_ds_base_exception))) {
    INTERESTING("GPL-3.0-389-ds-base-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GPL_30_interface_exception))) {
    INTERESTING("GPL-3.0-interface-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GPL_30_linking_exception))) {
    INTERESTING("GPL-3.0-linking-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_GPL_30_linking_source_exception))) {
    INTERESTING("GPL-3.0-linking-source-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_LGPL_30_linking_exception))) {
    INTERESTING("LGPL-3.0-linking-exception");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_PS_or_PDF_font_exception_20170817))) {
    INTERESTING("PS-or-PDF-font-exception-20170817");
  }
  if ((hasSpdxDecl && INFILE(_SPDX_x11vnc_openssl_exception))) {
    INTERESTING("x11vnc-openssl-exception");
  }
  /*
   * Find exception phrases. There are similar phrases
   * in exception clauses. Therefore 'else if' structure
   * has to be used to get correct detections.
   */
  if (INFILE(_LT_389_exception)) {
    INTERESTING("389-exception");
  }
  else if (INFILE(_LT_ASN1SCC_exception) || INFILE(_LT_ASN1SCC_exception_2)) {
    INTERESTING("ASN1SCC-exception");
  }
  else if (INFILE(_LT_Autoconf_exception_20)) {
    INTERESTING("Autoconf-exception-2.0");
  }
  else if (INFILE(_LT_GPL_EXCEPT_5) && INFILE(_LT_Autoconf_exception_30)) {
    INTERESTING("Autoconf-exception-3.0");
  }
  else if (INFILE(_PHR_Autoconf_exception_30)) {
    INTERESTING("Autoconf-exception-3.0");
  }
  else if (INFILE(_LT_Autoconf_exception_3)) {
    /* the 2.0 sentence with another licensor: the macro's owner, or one
       the standard head does not name */
    if (INFILE(_LT_Autoconf_exception_macro)) {
      INTERESTING("Autoconf-exception-macro");
    }
    else {
      INTERESTING("Autoconf-exception-2.0");
    }
  }
  else if (INFILE(_LT_Bison_exception_22)) {
    INTERESTING("Bison-exception-2.2");
  }
  else if (INFILE(_LT_Bison_exception_1)) {
    INTERESTING("Bison-exception-1.24");
  }
  else if (INFILE(_LT_Bison_exception_2)) {
    INTERESTING("Bison-exception-2.2");
  }
  else if (INFILE(_LT_Bootloader_exception)) {
    INTERESTING("Bootloader-exception");
  }
  /* Contains similar text to classpath-exception */
  else if (INFILE(_LT_OpenJDK_assembly_exception_10_1) || HASTEXT(_LT_OpenJDK_assembly_exception_10_2, 0)) {
    INTERESTING("OpenJDK-assembly-exception-1.0");
  }
  else if (INFILE(_LT_GPL_EXCEPT_6)) {
    if (INFILE(_LT_mif_exception)) {
      INTERESTING("Fawkes-Runtime-exception");
    }
    /* The ZeroMQ exception has the same linking sentence */
    else if (NOT_INFILE(_LT_LGPL_3_0_ZEROMQ)) {
      INTERESTING("Classpath-exception-2.0");
    }
  }
  else if (INFILE(_LT_classpath_exception_1)) {
    INTERESTING("Classpath-exception-2.0");
  }
  else if (HASTEXT(_LT_CLISP_exception_20_1, 0) && INFILE(_LT_CLISP_exception_20_2)) {
    INTERESTING("CLISP-exception-2.0");
  }
  else if (HASTEXT(_TITLE_DigiRule_FOSS_exception, 0) || INFILE(_LT_DigiRule_FOSS_exception)) {
    INTERESTING("DigiRule-FOSS-exception");
  }
  else if (INFILE(_LT_DBMX_FOSS_exception)) {
    INTERESTING("DBMX-FOSS-exception-1.0.9");
  }
  else if (INFILE(_LT_DBMX_linking_exception)) {
    INTERESTING("DBMX-linking-exception-1.0");
  }
  else if (INFILE(_LT_eCos_exception) && INFILE(_LT_GPL_EXCEPT_7)) {
    INTERESTING("eCos-exception-2.0");
  }
  else if (HASTEXT(_LT_FLTK_exception, 0)) {
    INTERESTING("FLTK-exception");
  }
  else if (HASTEXT(_TEXT_FONT, REG_EXTENDED) || INFILE(_LT_FONT_EXCEPTION_20)) {
    INTERESTING("Font-exception-2.0");
  }
  /* The header refers to the exception that ships as version 2.0 */
  else if (HASTEXT(_LT_freertos_exception_20, 0) || INFILE(_LT_freertos_exception_1)) {
    INTERESTING("freertos-exception-2.0");
  }
  else if (INFILE(_LT_freertos_exception_2)) {
    INTERESTING("freertos-exception");
  }
  else if (INFILE(_LT_GCC_exception_31_2) || INFILE(_LT_GCC_exception_31_1)) {
    /* Version 3.0 differs only in its language clause and is reported earlier */
    if (INFILE(_LT_GCC_exception_31_2) || NOT_INFILE(_LT_GCC_EXCEPTION_3_0)) {
      INTERESTING("GCC-exception-3.1");
    }
  }
  else if (INFILE(_LT_GCC_exception_20)) {
    INTERESTING("GCC-exception-2.0");
  }
  /* This wording is very similar to GCC_exception_20 */
  else if (INFILE(_LT_linking_exception_1)) {
    /* The LGPL wording with the closing note has its own id */
    if (INFILE(_PHR_LGPL_UNLIMITED_LINK) && INFILE(_PHR_EXCEPTION_NOT_OBLIGATED)) {
      INTERESTING("GCC-exception-2.0-note");
    }
    else {
      INTERESTING("linking-exception");
    }
  }
  else if (HASTEXT(_TEXT_GCC, REG_EXTENDED)) {
    INTERESTING("GCC-exception");
  }
  else if (INFILE(_LT_gnu_javamail_exception_1) || INFILE(_LT_gnu_javamail_exception_2)) {
    INTERESTING("gnu-javamail-exception");
  }
  else if (INFILE(_LT_i2p_gpl_java_exception)) {
    INTERESTING("i2p-gpl-java-exception");
  }
  else if (INFILE(_LT_GPL_EXCEPT_1) || INFILE(_LT_GPL_EXCEPT_2)) {
    if (HASTEXT(_LT_Libtool_exception, 0)) {
      INTERESTING("Libtool-exception");
    }
    /* the section-7 form was named Autoconf-exception-generic-3.0 above */
    if ((HASTEXT(_LT_Autoconf_exception_2, REG_EXTENDED) || INFILE(_LT_Autoconf_exception_1))
        && NOT_INFILE(_LT_AUTOCONF_SIMPLE_EXCEPTION)) {
      INTERESTING("Autoconf-exception-generic");
    }
  }
  else if (INFILE(_LT_Linux_syscall_note)) {
    INTERESTING("Linux-syscall-note");
  }
  else if (HASTEXT(_LT_LLVM_exception_1, 0) || HASTEXT(_LT_LLVM_exception_2, 0)) {
    INTERESTING("LLVM-exception");
  }
  else if (INFILE(_LT_LZMA_exception) || INFILE(_TITLE_LZMA_EXC)) {
    INTERESTING("LZMA-exception");
  }
  else if (INFILE(_LT_mif_exception)) {
    INTERESTING("mif-exception");
  }
  else if (HASTEXT(_LT_OCCT_exception_10_1, REG_EXTENDED) || INFILE(_LT_OCCT_exception_10_2)) {
    INTERESTING("OCCT-exception-1.0");
  }
  else if (INFILE(_LT_openvpn_openssl_exception)) {
    INTERESTING("openvpn-openssl-exception");
  }
  else if (HASTEXT(_TITLE_QT_GPL_EXCEPTION_10, 0)) {
    INTERESTING("Qt-GPL-exception-1.0");
  }
  else if (HASTEXT(_LT_QT_GPL_EXCEPTION_10_1, 0) && INFILE(_LT_QT_GPL_EXCEPTION_10_2)) {
    INTERESTING("Qt-GPL-exception-1.0");
  }
  else if (HASTEXT(_LT_QT_GPL_EXCEPTION, 0) && HASTEXT(_LT_QT_GPL_EXCEPTION_10_3, 0)) {
    INTERESTING("Qt-GPL-exception-1.0");
  }
  else if (INFILE(_TITLE_Nokia_Qt_LGPL_exception_11)) {
    INTERESTING("Nokia-Qt-exception-1.1");
  }
  else if (INFILE(_TITLE_QT_LGPL_EXCEPTION_11)) {
    INTERESTING(INFILE(_PHR_DIGIA_QT_LGPL_SIZE_LIMIT) ? "Digia-Qt-LGPL-exception-1.1" : "Qt-LGPL-exception-1.1");
  }
  else if (INFILE(_LT_Qwt_exception_10_1)) {
    INTERESTING("Qwt-exception-1.0");
  }
  else if (HASTEXT(_LT_Qwt_exception_10_2, 0)) {
    INTERESTING("Qwt-exception-1.0");
  }
  else if (INFILE(_LT_WxWindows_exception_31)) {
    INTERESTING("WxWindows-exception-3.1");
  }
  /*
   * Full license text includes reference to LGPL-2.0-only
   * exception clause.
   */
  else if (INFILE(_PHR_WXWINDOWS_31)) {
    INTERESTING("WxWindows-exception-3.1");
    INTERESTING("LGPL-2.0-or-later");
  }
  /*
   * This is a vague reference to WxWindows license without
   * an exception reference.
   */
  else if (INFILE(_PHR_WXWINDOWS)) {
    INTERESTING("wxWindows");
  }
  else if (HASTEXT(_LT_u_boot_exception_20, REG_EXTENDED)) {
    INTERESTING("u-boot-exception-2.0");
  }
  else if (HASTEXT(_LT_GPL_EXCEPT_Trolltech, REG_EXTENDED)) {
    INTERESTING("trolltech-exception");
  }
  else if (INFILE(_LT_X11VNC_OPENSSL)) {
    INTERESTING("x11vnc-openssl-exception");
  }
  else if (INFILE(_LT_OpenSSL_exception_1) || INFILE(_LT_OpenSSL_exception_2)) {
    INTERESTING("OpenSSL-exception");
  }
  else if (INFILE(_LT_GPL_UPX_EXCEPT) && !HASTEXT(_LT_IGNORE_CLAUSE, REG_EXTENDED)) {
    INTERESTING("UPX-exception");
  }
  /* The same URL now serves the Oracle FOSS exception */
  else if ((INFILE(_URL_mysql_floss_exception) || HASTEXT(_TITLE_mysql_floss_exception, 0))
      && NOT_INFILE(_LT_GPL_2_0_ORACLE_MYSQL_FOSS) && NOT_INFILE(_LT_ORACLE_MYSQL_FOSS_EXCEPTION_2_0)) {
    INTERESTING(lDebug ? "mysql-floss-exception(URL)" : "mysql-floss-exception");
  }
  else if (INFILE(_TITLE_Oracle_foss_exception) || INFILE(_LT_Oracle_foss_exception)) {
    INTERESTING("Oracle-foss-exception");
  }
  else if (INFILE(_LT_linking_exception_2) || (INFILE(_LT_linking_exception_3) && INFILE(_LT_GPL_EXCEPT_7))) {
    INTERESTING("linking-exception");
  }
  else if (HASTEXT(_TITLE_universal_foss_exception_10, 0)
      || URL_INFILE(_URL_universal_foss_exception_10)
      || INFILE(_LT_universal_foss_exception_10)) {
    INTERESTING("Universal-FOSS-exception-1.0");
  }
  else if (INFILE(_LT_GPL_EXCEPT_1)) {
    INTERESTING(lDebug ? "GPL-except-1" : "GPL-exception");
  }
  else if (INFILE(_LT_GPL_EXCEPT_2)) {
    INTERESTING(lDebug ? "GPL-except-2" : "GPL-exception");
  }
  else if (INFILE(_LT_GPL_EXCEPT_3)) {
    INTERESTING(lDebug ? "GPL-except-3" : "GPL-exception");
  }
  else if (INFILE(_LT_GPL_EXCEPT_4)) {
    INTERESTING(lDebug ? "GPL-except-4" : "GPL-exception");
  }
  else if (INFILE(_LT_GPL_EXCEPT_7)) {
    INTERESTING("linking-exception");
  }
  else if (INFILE(_LT_GPL_SWI_PROLOG_EXCEPT)) {
    INTERESTING(lDebug ? "GPL-swi-prolog" : "GPL-exception");
  }

  return;
}

#ifdef  LTSR_DEBUG
#define LT_TARGET       1299    /* set to -1 OR the string# to track */
void showLTCache(char *msg)
{
  int i = 0;
  int nCached = 0;
  int nMatch = 0;

  printf("%s\n", msg);
  if (LT_TARGET >= 0) {
    printf("... tracking string #%d\n", LT_TARGET);
  }
  while (i < NFOOTPRINTS) {
    if (ltsr[i] < LTSR_SMASK) {
      printf(i == LT_TARGET ? "x" : ".");
    } else if (ltsr[i] == LTSR_YES) {
      printf("%%");
      nMatch++;
      nCached++;
    } else {
      printf(i == LT_TARGET ? "0" : ":");
      nCached++;
    }
    if ((++i % 75) == 0) {
      printf("|%04d\n", i);
    }
  }
  printf("\nLTSR-matches: %d, Cached: %d\n", nMatch, nCached);
  return;
}
#endif  /* LTSR_DEBUG */

#ifdef DOCTOR_DEBUG
/*
 Debugging
 */
void dumpMatch(char *text, char *label)
{
  char *x = text + cur.regm.rm_so;
  char *cp = text + cur.regm.rm_eo;

  if (label) {
    printf("%s ", label);
  }
  printf("@ %d [", cur.regm.rm_so);
  for (; x < cp; x++) {
    if (!isEOL(*x)) {
      printf("%c", *x);
    }
  }
  printf("]\n");

  return;
}

#endif  /* DOCTOR_DEBUG  */
