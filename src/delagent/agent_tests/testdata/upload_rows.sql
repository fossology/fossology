-- SPDX-FileCopyrightText: © Fossology contributors
-- SPDX-License-Identifier: GPL-2.0-only

-- Which upload each row belongs to, recorded before a test deletes anything,
-- and upload_row_counts(upload) to count them per table afterwards.
-- Loaded as the last seed file.

CREATE TABLE test_owner (kind text, id bigint, upload_fk int, shared boolean);

INSERT INTO test_owner
  SELECT 'uploadtree', uploadtree_pk, upload_fk, false FROM uploadtree;
INSERT INTO test_owner
  SELECT 'pfile', pfile_fk, upload_fk, count(*) OVER (PARTITION BY pfile_fk) > 1
  FROM (SELECT DISTINCT pfile_fk, upload_fk FROM uploadtree WHERE pfile_fk > 0) p;
INSERT INTO test_owner
  SELECT 'clearing_event', ce.clearing_event_pk, o.upload_fk, false
  FROM clearing_event ce JOIN test_owner o ON o.kind = 'uploadtree' AND o.id = ce.uploadtree_fk;
INSERT INTO test_owner
  SELECT 'clearing_decision', cd.clearing_decision_pk, o.upload_fk, false
  FROM clearing_decision cd JOIN test_owner o ON o.kind = 'uploadtree' AND o.id = cd.uploadtree_fk;
INSERT INTO test_owner
  SELECT 'license_ref_bulk', b.lrb_pk, o.upload_fk, false
  FROM license_ref_bulk b JOIN test_owner o ON o.kind = 'uploadtree' AND o.id = b.uploadtree_fk;
INSERT INTO test_owner
  SELECT 'license_file', lf.fl_pk, o.upload_fk, o.shared
  FROM license_file lf JOIN test_owner o ON o.kind = 'pfile' AND o.id = lf.pfile_fk;

/* Rows of an upload per table, with a digest of their contents. A row with an
   upload_fk belongs to that upload; otherwise it counts if any of its links
   points to the upload. Rows of files other uploads also contain are counted
   only when with_shared is true. */
CREATE FUNCTION upload_row_counts(upload int, with_shared boolean)
RETURNS TABLE (tbl text, nrows bigint, digest text) LANGUAGE plpgsql AS $$
DECLARE
  t record;
  cond text;
BEGIN
  -- uploadtree is skipped: its rows are in the inherited uploadtree_a
  FOR t IN SELECT table_name FROM information_schema.tables
           WHERE table_schema = 'public' AND table_type = 'BASE TABLE'
             AND table_name NOT IN ('test_owner', 'uploadtree') ORDER BY table_name LOOP
    IF t.table_name = 'upload' THEN
      cond := 'x.upload_pk = $1';
    ELSIF t.table_name = 'pfile' THEN
      cond := 'EXISTS (SELECT 1 FROM test_owner o WHERE o.kind = ''pfile'' AND o.id = x.pfile_pk
               AND o.upload_fk = $1 AND ($2 OR NOT o.shared))';
    ELSIF t.table_name = 'foldercontents' THEN
      cond := '(x.foldercontents_mode & 2) != 0 AND x.child_id = $1';
    ELSE
      SELECT string_agg(format('EXISTS (SELECT 1 FROM test_owner o WHERE o.kind = %L AND o.id = x.%I
                            AND o.upload_fk = $1 AND ($2 OR NOT o.shared))', kind, col), ' OR ')
        INTO cond
      FROM (VALUES ('uploadtree_fk', 'uploadtree'), ('clearing_event_fk', 'clearing_event'),
          ('clearing_decision_fk', 'clearing_decision'), ('lrb_fk', 'license_ref_bulk'),
          ('fl_fk', 'license_file'), ('pfile_fk', 'pfile')) AS l(col, kind)
      WHERE EXISTS (SELECT 1 FROM information_schema.columns
                    WHERE table_schema = 'public' AND table_name = t.table_name AND column_name = l.col);
      IF EXISTS (SELECT 1 FROM information_schema.columns
                 WHERE table_schema = 'public' AND table_name = t.table_name AND column_name = 'upload_fk') THEN
        cond := 'x.upload_fk = $1' || COALESCE(' OR (x.upload_fk IS NULL AND (' || cond || '))', '');
      END IF;
    END IF;
    CONTINUE WHEN cond IS NULL;
    tbl := t.table_name;
    EXECUTE format('SELECT count(*), md5(COALESCE(string_agg(x::text, E''\n'' ORDER BY x::text), ''''))
                    FROM %I x WHERE %s', t.table_name, cond)
      INTO nrows, digest USING upload, with_shared;
    RETURN NEXT;
  END LOOP;
END $$;
