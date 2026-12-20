/*
 SPDX-FileCopyrightText: © 2010-2014 Hewlett-Packard Development Company, L.P.

 SPDX-License-Identifier: GPL-2.0-only
*/

/**
 \file buckets.c
 \brief Bucket agent

 The bucket agent uses user rules (see bucket table) to classify
 files into user categories (buckets).
 \page buckets Buckets agent
 \tableofcontents

 The bucket agent uses user rules (see bucket table) to classify
 files into user categories (buckets).

 Containers are in all the buckets of their contents.

 Packages, like all other container, are in the buckets of their children.
 In addition, packages can have their own rules that will place them in
 additional buckets.

 \section bucketsactions Supported actions
 Command line flag|Description|
 ---:|:---|
 -i|Initialize the database, then exit|
 -n|Bucketpool name of bucketpool to use|
 -p|Bucketpool_pk of bucketpool to use|
 -r|Rerun buckets|
 -t|Uploadtree_pk, root of tree to scan|
 -u|Upload_pk to scan|
 -v|Verbose (turns on copious debugging output)|
 -V|Print the version info, then exit|
 -c SYSCONFDIR|Specify the directory for the system configuration|
 \note
 -n and -p are mutually exclusive.  If both are specified
 -p is used. One of these is required.

 \note
 -t and -u are mutually exclusive.  If both are specified
 -u is used. One of these is required.
 \note
 If none of -nptu are specified, the bucketpool_pk and upload_pk
 are read from stdin, one comma delimited pair per line.
 For example, 'bppk=123, upk=987' where 123 is the bucketpool_pk and 987 is the upload_pk.
 This is the normal execution from the scheduler.
 \section bucketssource Agent source
   - \link src/buckets/agent \endlink
   - \link src/buckets/ui \endlink
 */

#include "buckets.h"

/** Print debug messages */
int debug = 0;

/** global mimetype_pk's for Debian source packages */
int DEB_SOURCE;
/** global mimetype_pk's for Debian binary packages */
int DEB_BINARY;

/** Bucket agent build version */
#ifdef COMMIT_HASH_S
char BuildVersion[]="buckets build version: " VERSION_S " r(" COMMIT_HASH_S ").\n";
#else
char BuildVersion[]="buckets build version: NULL.\n";
#endif

/****************************************************/

/**
 * \brief Free a bucket definition array and all nested allocations.
 *
 * \param bucketDefArray Null-terminated array of bucket definitions
 */
static void freeBuckets(pbucketdef_t bucketDefArray)
{
  pbucketdef_t tmp;
  int **pp;
  regex_file_t *row;

  if (!bucketDefArray)
  {
    return;
  }

  for (tmp = bucketDefArray; tmp->bucket_pk; tmp++)
  {
    free(tmp->bucket_name);
    free(tmp->dataFilename);
    if (tmp->bucket_type == 3 && tmp->regex)
    {
      regfree(&tmp->compRegex);
    }
    free(tmp->regex);
    free(tmp->match_only);

    if (tmp->match_every)
    {
      for (pp = tmp->match_every; *pp; pp++)
      {
        free(*pp);
      }
      free(tmp->match_every);
    }

    if (tmp->regex_row)
    {
      for (row = tmp->regex_row; row->ftype1; row++)
      {
        if (row->regex1)
        {
          regfree(&row->compRegex1);
          free(row->regex1);
        }
        if (row->regex2)
        {
          regfree(&row->compRegex2);
          free(row->regex2);
        }
      }
      free(tmp->regex_row);
    }
  }

  free(bucketDefArray);
}

/**
 * \brief Free per-iteration uploadtree allocations and reset pointers.
 *
 * \param puploadtree          Uploadtree record for current iteration
 * \param puploadtreeTablename Pointer to allocated uploadtree table name
 * \param bucketDefArray       Current bucket definitions (pointers cleared)
 */
static void freeIteration(puploadtree_t puploadtree, char **puploadtreeTablename,
                          pbucketdef_t bucketDefArray)
{
  pbucketdef_t tmp;

  if (bucketDefArray)
  {
    for (tmp = bucketDefArray; tmp->bucket_pk; tmp++)
    {
      tmp->uploadtree_tablename = NULL;
    }
  }
  if (puploadtree)
  {
    free(puploadtree->ufile_name);
    puploadtree->ufile_name = NULL;
  }
  if (puploadtreeTablename)
  {
    g_free(*puploadtreeTablename);
    *puploadtreeTablename = NULL;
  }
}

/**
 * \brief Release resources and disconnect from DB and scheduler before exiting.
 *
 * \param pgConn              PostgreSQL connection
 * \param pcroot              License reference cache root
 * \param bucketDefArray      Allocated bucket definitions
 * \param ufileName           Allocated uploadtree file name
 * \param uploadtreeTablename Allocated uploadtree table name
 * \param exitCode            Process exit code
 */
static void cleanupAndExit(PGconn *pgConn, cacheroot_t *pcroot,
                           pbucketdef_t bucketDefArray, char *ufileName,
                           char *uploadtreeTablename, int exitCode)
{
  free(ufileName);
  g_free(uploadtreeTablename);
  freeBuckets(bucketDefArray);
  if (pcroot && pcroot->nodes)
  {
    lrcache_free(pcroot);
  }
  if (pgConn)
  {
    PQfinish(pgConn);
  }
  fo_scheduler_disconnect(exitCode);
  exit(exitCode);
}

/**
 * \brief Load mimetype_pk values for Debian binary and source packages.
 *
 * \param pgConn PostgreSQL connection
 * \param pcroot License reference cache root (freed on fatal error)
 */
static void initDebianMimetypes(PGconn *pgConn, cacheroot_t *pcroot)
{
  char sqlbuf[256];
  PGresult *result;
  int i;
  int numRows;
  const char *mname;
  int mpk;

  DEB_BINARY = 0;
  DEB_SOURCE = 0;
  snprintf(sqlbuf, sizeof(sqlbuf),
           "SELECT mimetype_name, mimetype_pk FROM mimetype "
           "WHERE mimetype_name IN ('application/x-debian-package', "
           "'application/x-debian-source')");
  result = PQexec(pgConn, sqlbuf);
  if (fo_checkPQresult(pgConn, result, sqlbuf, __FILE__, __LINE__))
  {
    cleanupAndExit(pgConn, pcroot, NULL, NULL, NULL, -1);
  }

  numRows = PQntuples(result);
  for (i = 0; i < numRows; i++)
  {
    mname = PQgetvalue(result, i, 0);
    mpk = atoi(PQgetvalue(result, i, 1));
    if (strcmp(mname, "application/x-debian-package") == 0)
    {
      DEB_BINARY = mpk;
    }
    else if (strcmp(mname, "application/x-debian-source") == 0)
    {
      DEB_SOURCE = mpk;
    }
  }
  PQclear(result);

  if (!DEB_BINARY)
  {
    printf("FATAL: (%s.%d) Missing application/x-debian-package mimetype.\n",
           __FILE__, __LINE__);
    cleanupAndExit(pgConn, pcroot, NULL, NULL, NULL, -1);
  }
  if (!DEB_SOURCE)
  {
    printf("FATAL: (%s.%d) Missing application/x-debian-source mimetype.\n",
           __FILE__, __LINE__);
    cleanupAndExit(pgConn, pcroot, NULL, NULL, NULL, -1);
  }
}

int main(int argc, char **argv)
{
  char *agentDesc = "Bucket agent";
  int cmdopt;
  int verbose = 0;
  int ReadFromStdin = 1;
  int head_uploadtree_pk = 0;
  PGconn *pgConn;
  PGresult *topresult;
  PGresult *result;
  char sqlbuf[512];
  char *Delims = ",= \t\n\r";
  char *token, *saveptr;
  int agent_pk = 0;
  int nomos_agent_pk = 0;
  int bucketpool_pk = 0;
  int cached_bucketpool_pk = 0;
  int ars_pk = 0;
  int readnum = 0;
  int rv;
  int hasPrules;
  int user_pk = 0;
  char *bucketpool_name = NULL;
  char *COMMIT_HASH = NULL;
  char *VERSION = NULL;
  char *uploadtree_tablename = NULL;
  char agent_rev[myBUFSIZ];
  int rerun = 0;


//  int *bucketList;
  pbucketdef_t bucketDefArray = 0;
  pbucketdef_t tmpbucketDefArray = 0;
  cacheroot_t  cacheroot;
  uploadtree_t  uploadtree;
  memset(&cacheroot, 0, sizeof(cacheroot));
  memset(&uploadtree, 0, sizeof(uploadtree));

  /* connect to the scheduler */
  fo_scheduler_connect(&argc, argv, &pgConn);
  user_pk = fo_scheduler_userID(); /* get user_pk for user who queued the agent */

  /* command line options */
  while ((cmdopt = getopt(argc, argv, "rin:p:t:u:vc:hV")) != -1)
  {
    switch (cmdopt)
    {
      case 'i': /* "Initialize" */
            cleanupAndExit(pgConn, NULL, NULL, NULL, NULL, 0);
            break;
      case 'n': /* bucketpool_name  */
            ReadFromStdin = 0;
            bucketpool_name = optarg;
            /* find the highest rev active bucketpool_pk */
            if (!bucketpool_pk)
            {
              bucketpool_pk = getBucketpool_pk(pgConn, bucketpool_name);
              if (!bucketpool_pk)
                printf("%s is not an active bucketpool name.\n", bucketpool_name);
            }
            break;
      case 'p': /* bucketpool_pk */
            ReadFromStdin = 0;
            bucketpool_pk = atoi(optarg);
            /* validate bucketpool_pk */
            snprintf(sqlbuf, sizeof(sqlbuf), "select bucketpool_pk from bucketpool where bucketpool_pk=%d and active='Y'", bucketpool_pk);
            bucketpool_pk = validate_pk(pgConn, sqlbuf);
            if (!bucketpool_pk)
              printf("%d is not an active bucketpool_pk.\n", atoi(optarg));
            break;
      case 't': /* uploadtree_pk */
            ReadFromStdin = 0;
            if (uploadtree.upload_fk) break;
            head_uploadtree_pk = atoi(optarg);
            /* validate bucketpool_pk */
            snprintf(sqlbuf, sizeof(sqlbuf), "select uploadtree_pk from uploadtree where uploadtree_pk=%d", head_uploadtree_pk);
            head_uploadtree_pk = validate_pk(pgConn, sqlbuf);
            if (!head_uploadtree_pk)
              printf("%d is not an active uploadtree_pk.\n", atoi(optarg));
            break;
      case 'u': /* upload_pk */
            ReadFromStdin = 0;
            if (!head_uploadtree_pk)
            {
              uploadtree.upload_fk = atoi(optarg);
              /* validate upload_pk  and get uploadtree_pk  */
              snprintf(sqlbuf, sizeof(sqlbuf), "select upload_pk from upload where upload_pk=%d", uploadtree.upload_fk);
              uploadtree.upload_fk = validate_pk(pgConn, sqlbuf);
              if (!uploadtree.upload_fk)
                printf("%d is not an valid upload_pk.\n", atoi(optarg));
              else
              {
                char *tbl = GetUploadtreeTableName(pgConn, uploadtree.upload_fk);
                snprintf(sqlbuf, sizeof(sqlbuf),
                         "select uploadtree_pk from %s where upload_fk=%d and parent is null",
                         (tbl && tbl[0]) ? tbl : "uploadtree",
                         uploadtree.upload_fk);
                head_uploadtree_pk = validate_pk(pgConn, sqlbuf);
                g_free(tbl);
              }
            }
            break;
      case 'v': /* verbose output for debugging  */
            verbose++;
            break;
      case 'c': break; /* handled by fo_scheduler_connect() */
      case 'r':
            rerun = 1; /** rerun bucket */
            break;
      case 'V': /* print version info */
            printf("%s", BuildVersion);
            cleanupAndExit(pgConn, NULL, NULL, NULL, NULL, 0);
            break;
      default:
            Usage(argv[0]);
            cleanupAndExit(pgConn, NULL, NULL, NULL, NULL, -1);
            break;
    }
  }
  debug = verbose;

  /*** validate command line ***/
  if (!bucketpool_pk && !ReadFromStdin)
  {
    printf("FATAL: You must specify an active bucketpool.\n");
    Usage(argv[0]);
    cleanupAndExit(pgConn, NULL, NULL, NULL, NULL, -1);
  }
  if (!head_uploadtree_pk && !ReadFromStdin)
  {
    printf("FATAL: You must specify a valid uploadtree_pk or upload_pk.\n");
    Usage(argv[0]);
    cleanupAndExit(pgConn, NULL, NULL, NULL, NULL, -1);
  }

  /* get agent pk
   * Note, if GetAgentKey fails, this process will exit.
   */
  COMMIT_HASH = fo_sysconfig("buckets", "COMMIT_HASH");
  VERSION = fo_sysconfig("buckets", "VERSION");
  snprintf(agent_rev, sizeof(agent_rev), "%s.%s",
           VERSION ? VERSION : "",
           COMMIT_HASH ? COMMIT_HASH : "");
  agent_pk = fo_GetAgentKey(pgConn, basename(argv[0]), uploadtree.upload_fk, agent_rev, agentDesc);

  /*** Initialize the license_ref table cache ***/
  /* Build the license ref cache to hold 2**11 (2048) licenses.
     This MUST be a power of 2.
   */
  cacheroot.maxnodes = 2<<11;
  cacheroot.nodes = calloc(cacheroot.maxnodes, sizeof(cachenode_t));
  if (!cacheroot.nodes || !lrcache_init(pgConn, &cacheroot))
  {
    printf("FATAL: Bucket agent could not allocate license_ref table cache.\n");
    cleanupAndExit(pgConn, &cacheroot, NULL, NULL, NULL, 1);
  }

  /*** Initialize DEB_SOURCE and DEB_BINARY once before main loop ***/
  initDebianMimetypes(pgConn, &cacheroot);

  /* main processing loop */
  while(++readnum)
  {
    memset(&uploadtree, 0, sizeof(uploadtree));
    uploadtree_tablename = NULL;
    ars_pk = 0;
    if (ReadFromStdin)
    {
      bucketpool_pk = 0;

      /* Read the bucketpool_pk and upload_pk from stdin.
       * Format looks like 'bppk=123, upk=987'
       */
      if (!fo_scheduler_next()) break;

      token = strtok_r(fo_scheduler_current(), Delims, &saveptr);
      while (token && (!uploadtree.upload_fk || !bucketpool_pk))
      {
        if (strcmp(token, "bppk") == 0)
        {
          bucketpool_pk = atoi(strtok_r(NULL, Delims, &saveptr));
        }
        else
        if (strcmp(token, "upk") == 0)
        {
          uploadtree.upload_fk = atoi(strtok_r(NULL, Delims, &saveptr));
        }
        token = strtok_r(NULL, Delims, &saveptr);
      }

      /* Check Permissions */
      if (GetUploadPerm(pgConn, uploadtree.upload_fk, user_pk) < PERM_WRITE)
      {
        LOG_ERROR("You have no update permissions on upload %d", uploadtree.upload_fk);
        continue;
      }

      /* Find the correct uploadtree table name before querying root record */
      uploadtree_tablename = GetUploadtreeTableName(pgConn, uploadtree.upload_fk);
      if (!(uploadtree_tablename))
      {
        LOG_FATAL("buckets passed invalid upload, upload_pk = %d", uploadtree.upload_fk);
        cleanupAndExit(pgConn, &cacheroot, bucketDefArray,
                       uploadtree.ufile_name, uploadtree_tablename, -110);
      }

      /* From the upload_pk, get the head of the uploadtree, pfile_pk and ufile_name  */
      snprintf(sqlbuf, sizeof(sqlbuf),
               "select uploadtree_pk, pfile_fk, ufile_name, ufile_mode,lft,rgt from %s "
               "where upload_fk='%d' and parent is null limit 1",
               uploadtree_tablename[0] ? uploadtree_tablename : "uploadtree",
               uploadtree.upload_fk);
      topresult = PQexec(pgConn, sqlbuf);
      if (fo_checkPQresult(pgConn, topresult, sqlbuf, agentDesc, __LINE__))
      {
        cleanupAndExit(pgConn, &cacheroot, bucketDefArray,
                       uploadtree.ufile_name, uploadtree_tablename, -1);
      }
      if (PQntuples(topresult) == 0)
      {
        printf("ERROR: %s.%s missing upload_pk %d.\nsql: %s",
               __FILE__, agentDesc, uploadtree.upload_fk, sqlbuf);
        PQclear(topresult);
        freeIteration(&uploadtree, &uploadtree_tablename, bucketDefArray);
        continue;
      }
      head_uploadtree_pk = atol(PQgetvalue(topresult, 0, 0));
      uploadtree.uploadtree_pk = head_uploadtree_pk;
      uploadtree.pfile_fk = atol(PQgetvalue(topresult, 0, 1));
      uploadtree.ufile_name = strdup(PQgetvalue(topresult, 0, 2));
      uploadtree.ufile_mode = atoi(PQgetvalue(topresult, 0, 3));
      uploadtree.lft = atoi(PQgetvalue(topresult, 0, 4));
      uploadtree.rgt = atoi(PQgetvalue(topresult, 0, 5));
      PQclear(topresult);
    } /* end ReadFromStdin */
    else
    {
      /* Only one input to process if from command line, so terminate if it's been done */
      if (readnum > 1) break;

      /* not reading from stdin
       * Get the pfile, and ufile_name for head_uploadtree_pk
       */
      snprintf(sqlbuf, sizeof(sqlbuf), "select pfile_fk, ufile_name, ufile_mode,lft,rgt, upload_fk from uploadtree where uploadtree_pk=%d", head_uploadtree_pk);
      topresult = PQexec(pgConn, sqlbuf);
      if (fo_checkPQresult(pgConn, topresult, sqlbuf, agentDesc, __LINE__))
      {
        cleanupAndExit(pgConn, &cacheroot, bucketDefArray,
                       uploadtree.ufile_name, uploadtree_tablename, -1);
      }
      if (PQntuples(topresult) == 0)
      {
        printf("FATAL: %s.%s missing root uploadtree_pk %d\n",
               __FILE__, agentDesc, head_uploadtree_pk);
        PQclear(topresult);
        continue;
      }
      uploadtree.uploadtree_pk = head_uploadtree_pk;
      uploadtree.pfile_fk = atol(PQgetvalue(topresult, 0, 0));
      uploadtree.ufile_name = strdup(PQgetvalue(topresult, 0, 1));
      uploadtree.ufile_mode = atoi(PQgetvalue(topresult, 0, 2));
      uploadtree.lft = atoi(PQgetvalue(topresult, 0, 3));
      uploadtree.rgt = atoi(PQgetvalue(topresult, 0, 4));
      uploadtree.upload_fk = atoi(PQgetvalue(topresult, 0, 5));
      PQclear(topresult);
    }

    /* Find the most recent nomos data for this upload.  That's what we want to use
         to process the buckets.
     */
    nomos_agent_pk = LatestNomosAgent(pgConn, uploadtree.upload_fk);
    if (nomos_agent_pk == 0)
    {
      printf("WARNING: Bucket agent called on treeitem (%d), but the latest nomos agent hasn't created any license data for this tree.\n",
            head_uploadtree_pk);
      freeIteration(&uploadtree, &uploadtree_tablename, bucketDefArray);
      continue;
    }

    /* at this point we know:
     * bucketpool_pk, bucket agent_pk, nomos agent_pk, upload_pk,
     * pfile_pk, and head_uploadtree_pk (the uploadtree_pk of the head tree to scan)
     */

    /* Has the upload already been processed?  If so, we are done.
       Don't even bother to create a bucket_ars entry.
     */
    switch (UploadProcessed(pgConn, agent_pk, nomos_agent_pk, uploadtree.pfile_fk, head_uploadtree_pk, uploadtree.upload_fk, bucketpool_pk))
    {
      case 1:  /* upload has already been processed */
        if (1 == rerun) break;
        printf("LOG: Duplicate request for bucket agent to process upload_pk: %d, uploadtree_pk: %d, bucketpool_pk: %d, bucket agent_pk: %d, nomos agent_pk: %d, pfile_pk: %d ignored.\n",
             uploadtree.upload_fk, head_uploadtree_pk, bucketpool_pk, agent_pk, nomos_agent_pk, uploadtree.pfile_fk);
        freeIteration(&uploadtree, &uploadtree_tablename, bucketDefArray);
        continue;
      case -1: /* SQL error, UploadProcessed() wrote error message */
        freeIteration(&uploadtree, &uploadtree_tablename, bucketDefArray);
        continue;
      case 0:  /* upload has not been processed */
        break;
    }

    /*** Initialize or reuse the Bucket Definition List bucketDefArray  ***/
    if (!bucketDefArray || cached_bucketpool_pk != bucketpool_pk)
    {
      freeBuckets(bucketDefArray);
      bucketDefArray = NULL;
      cached_bucketpool_pk = 0;

      bucketDefArray = initBuckets(pgConn, bucketpool_pk, &cacheroot);
      if (bucketDefArray == 0)
      {
        printf("FATAL: %s.%d Bucket definition for pool %d could not be initialized.\n",
               __FILE__, __LINE__, bucketpool_pk);
        cleanupAndExit(pgConn, &cacheroot, bucketDefArray,
                       uploadtree.ufile_name, uploadtree_tablename, -2);
      }
      cached_bucketpool_pk = bucketpool_pk;
    }
    bucketDefArray->nomos_agent_pk = nomos_agent_pk;
    bucketDefArray->bucket_agent_pk = agent_pk;

    /* Find the correct uploadtree table name if not already resolved */
    if (!(uploadtree_tablename))
    {
      uploadtree_tablename = GetUploadtreeTableName(pgConn, uploadtree.upload_fk);
      if (!(uploadtree_tablename))
      {
        LOG_FATAL("buckets passed invalid upload, upload_pk = %d", uploadtree.upload_fk);
        cleanupAndExit(pgConn, &cacheroot, bucketDefArray,
                       uploadtree.ufile_name, uploadtree_tablename, -110);
      }
    }

    /* set uploadtree_tablename in all the bucket definition structs */
    for (tmpbucketDefArray = bucketDefArray; tmpbucketDefArray->bucket_pk; tmpbucketDefArray++)
    {
      tmpbucketDefArray->uploadtree_tablename = uploadtree_tablename;
    }

    /* loop through rules (bucket defs) to see if there are any package only rules */
    hasPrules = 0;
    for (tmpbucketDefArray = bucketDefArray; tmpbucketDefArray->bucket_pk; tmpbucketDefArray++)
      if (tmpbucketDefArray->applies_to == 'p')
      {
        hasPrules = 1;
        break;
      }

    /*** END initializing bucketDefArray  ***/

    /*** Record analysis start in bucket_ars, the bucket audit trail. ***/
    if (0 == rerun) { // do not have any bucket scan on this upload
      snprintf(sqlbuf, sizeof(sqlbuf),
          "insert into bucket_ars (agent_fk, upload_fk, ars_success, nomosagent_fk, bucketpool_fk) values(%d,%d,'%s',%d,%d) returning ars_pk",
          agent_pk, uploadtree.upload_fk, "false", nomos_agent_pk, bucketpool_pk);
      if (debug)
        printf("%s(%d): %s\n", __FILE__, __LINE__, sqlbuf);

      result = PQexec(pgConn, sqlbuf);
      if (fo_checkPQresult(pgConn, result, sqlbuf, __FILE__, __LINE__))
      {
        cleanupAndExit(pgConn, &cacheroot, bucketDefArray,
                       uploadtree.ufile_name, uploadtree_tablename, -1);
      }
      if (PQntuples(result) == 0)
      {
        printf("FATAL: (%s.%d) Missing bucket_ars record.\n%s\n",__FILE__,__LINE__,sqlbuf);
        PQclear(result);
        cleanupAndExit(pgConn, &cacheroot, bucketDefArray,
                       uploadtree.ufile_name, uploadtree_tablename, -1);
      }
      ars_pk = atol(PQgetvalue(result, 0, 0));
      PQclear(result);
    }
    /*** END bucket_ars insert  ***/

    if (debug) printf("%s sql: %s\n",__FILE__, sqlbuf);

    /* process the tree for buckets
       Do this as a single transaction, therefore this agent must be
       run as a single thread.  This will prevent the scheduler from
       consuming excess time (this is a fast agent), and allow this
       process to update bucket_ars.
     */
    rv = walkTree(pgConn, bucketDefArray, agent_pk, head_uploadtree_pk, 0,
             hasPrules);
    /* if no errors and top level is a container, process the container */
    if ((!rv) && (IsContainer(uploadtree.ufile_mode)))
    {
      rv = processFile(pgConn, bucketDefArray, &uploadtree, agent_pk, hasPrules);
    }

    /* Record analysis end in bucket_ars, the bucket audit trail. */
    if (0 == rerun && ars_pk)
    {
      if (rv)
        snprintf(sqlbuf, sizeof(sqlbuf),
                "update bucket_ars set ars_endtime=now(), ars_success=false where ars_pk='%d'",
                ars_pk);
      else
        snprintf(sqlbuf, sizeof(sqlbuf),
                "update bucket_ars set ars_endtime=now(), ars_success=true where ars_pk='%d'",
                ars_pk);

      if (debug)
        printf("%s(%d): %s\n", __FILE__, __LINE__, sqlbuf);

      result = PQexec(pgConn, sqlbuf);
      if (fo_checkPQcommand(pgConn, result, sqlbuf, __FILE__ ,__LINE__))
      {
        cleanupAndExit(pgConn, &cacheroot, bucketDefArray,
                       uploadtree.ufile_name, uploadtree_tablename, -1);
      }
      PQclear(result);
    }

    freeIteration(&uploadtree, &uploadtree_tablename, bucketDefArray);
  }  /* end of main processing loop */

  lrcache_free(&cacheroot);
  freeBuckets(bucketDefArray);

  PQfinish(pgConn);
  fo_scheduler_disconnect(0);
  return (0);
}
