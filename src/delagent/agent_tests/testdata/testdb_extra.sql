-- SPDX-FileCopyrightText: © Fossology contributors
-- SPDX-License-Identifier: GPL-2.0-only

-- Rows for the tables the base data leaves empty, for uploads 2, 3 and 4,
-- so a test can see which of them a deletion removes and which it keeps.
-- Loaded after testdb_data.sql.gz and before the constraints.

INSERT INTO tag (tag_pk, tag, tag_desc) VALUES (9001, 'delagent-test', 'test tag');
INSERT INTO package (package_pk, package_name) VALUES (9001, 'delagent-test');
INSERT INTO custom_phrase (cp_pk, user_fk, group_fk, text, text_md5)
  VALUES (9001, 3, 3, 'delagent test phrase', md5('delagent test phrase'));

-- A file that all three uploads contain, attached under each upload's root.
INSERT INTO pfile (pfile_pk, pfile_sha1, pfile_md5, pfile_sha256, pfile_size)
  VALUES (9001, repeat('A', 40), repeat('B', 32), repeat('C', 64), 9001);
UPDATE uploadtree_a SET rgt = rgt + 2 WHERE uploadtree_pk IN (2, 1166, 1244);
INSERT INTO uploadtree_a (uploadtree_pk, parent, realparent, upload_fk, pfile_fk, ufile_mode, lft, rgt, ufile_name)
  VALUES (9002, 2, 2, 2, 9001, 33188, 2328, 2329, 'shared.txt'),
         (9003, 1166, 1166, 3, 9001, 33188, 156, 157, 'shared.txt'),
         (9004, 1244, 1244, 4, 9001, 33188, 44, 45, 'shared.txt');
INSERT INTO copyright (copyright_pk, agent_fk, pfile_fk, content, hash, type)
  VALUES (9001, 6, 9001, 'Copyright shared', md5('Copyright shared'), 'statement');
INSERT INTO author (author_pk, agent_fk, pfile_fk, content, hash, type)
  VALUES (9001, 6, 9001, 'Author shared', md5('Author shared'), 'author');
INSERT INTO ecc (ecc_pk, agent_fk, pfile_fk, content, hash, type)
  VALUES (9001, 15, 9001, 'ECC shared', md5('ECC shared'), 'ecc');
INSERT INTO ipra (ipra_pk, agent_fk, pfile_fk, content, hash, type)
  VALUES (9001, 6, 9001, 'Patent shared', md5('Patent shared'), 'ipra');
INSERT INTO keyword (keyword_pk, agent_fk, pfile_fk, content, hash, type)
  VALUES (9001, 6, 9001, 'Keyword shared', md5('Keyword shared'), 'keyword');
-- Edits of the shared file's findings in each upload: deleting the upload does
-- not delete the finding, so nothing cascades to these rows.
INSERT INTO copyright_event (upload_fk, uploadtree_fk, copyright_fk, content, hash)
  VALUES (2, 9002, 9001, 'c', md5('c2')), (3, 9003, 9001, 'c', md5('c3')), (4, 9004, 9001, 'c', md5('c4'));
INSERT INTO author_event (upload_fk, uploadtree_fk, author_fk, content, hash)
  VALUES (2, 9002, 9001, 'a', md5('a2')), (3, 9003, 9001, 'a', md5('a3')), (4, 9004, 9001, 'a', md5('a4'));
INSERT INTO ecc_event (upload_fk, uploadtree_fk, ecc_fk, content, hash)
  VALUES (2, 9002, 9001, 'e', md5('e2')), (3, 9003, 9001, 'e', md5('e3')), (4, 9004, 9001, 'e', md5('e4'));
INSERT INTO ipra_event (upload_fk, uploadtree_fk, ipra_fk, content, hash)
  VALUES (2, 9002, 9001, 'i', md5('i2')), (3, 9003, 9001, 'i', md5('i3')), (4, 9004, 9001, 'i', md5('i4'));
INSERT INTO keyword_event (upload_fk, uploadtree_fk, keyword_fk, content, hash)
  VALUES (2, 9002, 9001, 'k', md5('k2')), (3, 9003, 9001, 'k', md5('k3')), (4, 9004, 9001, 'k', md5('k4'));

DO $$
DECLARE
  -- upload, uploadtree item and pfile only this upload has, its copyright,
  -- author, ecc finding and a clearing event of the item
  u record;
  n int;
BEGIN
  FOR u IN SELECT * FROM (VALUES
      (2, 1156, 1054, 1056, 1064, 1734, 169, 3),
      (3, 1171, 1066, 1100, 1118, 1882, 33, 4),
      (4, 1249, 1138, 1647, 1667, 2086, 173, 3))
    AS t(upload, item, pfile, cp, au, ec, ce, reused) LOOP
    n := 9000 + u.upload * 10;

    INSERT INTO agent_wc (pfile_fk, wc_words, wc_lines) VALUES (u.pfile, 10, 2);
    INSERT INTO comp_result (agent_fk, pfile_fk, first_rf_fk, second_rf_fk, result)
      VALUES (2, u.pfile, (SELECT min(rf_pk) FROM license_ref), (SELECT max(rf_pk) FROM license_ref), true);
    INSERT INTO software_heritage (pfile_fk, swh_shortnames, swh_status) VALUES (u.pfile, 'MIT', 200);
    INSERT INTO tag_file (tag_fk, pfile_fk, tag_file_date, tag_file_text) VALUES (9001, u.pfile, now(), 'file');
    INSERT INTO bucket_file (bucket_fk, pfile_fk, agent_fk, nomosagent_fk) VALUES (2, u.pfile, 5, 2);
    INSERT INTO pkg_deb (pkg_name, pkg_arch, version, maintainer, description, pfile_fk)
      VALUES ('deb' || u.upload, 'all', '1', 'test', 'test', u.pfile);
    INSERT INTO pkg_rpm (pkg_name, pkg_arch, version, rpm_filename, license, packager, release, build_date, vendor, pfile_fk)
      VALUES ('rpm' || u.upload, 'noarch', '1', 'x.rpm', 'MIT', 'test', '1', 'today', 'test', u.pfile);

    INSERT INTO ipra (ipra_pk, agent_fk, pfile_fk, content, hash, type) VALUES (n + 1, 6, u.pfile, 'patent', md5('patent' || n), 'ipra');
    INSERT INTO keyword (keyword_pk, agent_fk, pfile_fk, content, hash, type) VALUES (n + 1, 6, u.pfile, 'keyword', md5('keyword' || n), 'keyword');
    INSERT INTO copyright_decision (user_fk, pfile_fk, clearing_decision_type_fk, textfinding) VALUES (3, u.pfile, 1, 'copyright');
    INSERT INTO ecc_decision (user_fk, pfile_fk, clearing_decision_type_fk, textfinding) VALUES (3, u.pfile, 1, 'ecc');
    INSERT INTO ipra_decision (user_fk, pfile_fk, clearing_decision_type_fk, textfinding) VALUES (3, u.pfile, 1, 'ipra');
    INSERT INTO keyword_decision (user_fk, pfile_fk, clearing_decision_type_fk, textfinding) VALUES (3, u.pfile, 1, 'keyword');
    INSERT INTO copyright_spasht (agent_fk, pfile_fk, clearing_decision_type_fk, textfinding) VALUES (6, u.pfile, 1, 'spasht');

    INSERT INTO author_event (upload_fk, uploadtree_fk, author_fk, content, hash) VALUES (u.upload, u.item, u.au, 'author', md5('author' || n));
    INSERT INTO copyright_event (upload_fk, uploadtree_fk, copyright_fk, content, hash) VALUES (u.upload, u.item, u.cp, 'copyright', md5('copyright' || n));
    INSERT INTO ecc_event (upload_fk, uploadtree_fk, ecc_fk, content, hash) VALUES (u.upload, u.item, u.ec, 'ecc', md5('ecc' || n));
    INSERT INTO ipra_event (upload_fk, uploadtree_fk, ipra_fk, content, hash) VALUES (u.upload, u.item, n + 1, 'ipra', md5('ipra' || n));
    INSERT INTO keyword_event (upload_fk, uploadtree_fk, keyword_fk, content, hash) VALUES (u.upload, u.item, n + 1, 'keyword', md5('keyword' || n));

    INSERT INTO bucket_container (bucket_fk, agent_fk, uploadtree_fk, nomosagent_fk) VALUES (2, 5, u.item, 2);
    INSERT INTO tag_uploadtree (tag_fk, uploadtree_fk, tag_uploadtree_date, tag_uploadtree_text) VALUES (9001, u.item, now(), 'item');
    INSERT INTO highlight_kotoba (clearing_event_fk, cp_fk, start, len) VALUES (u.ce, 9001, 0, 5);

    INSERT INTO report_info (upload_fk) VALUES (u.upload);
    INSERT INTO reportgen (upload_fk, job_fk, filepath) VALUES (u.upload, u.upload, '/tmp/report' || u.upload);
    INSERT INTO spasht (upload_fk, spasht_name) VALUES (u.upload, 'component');
    INSERT INTO tag_manage (upload_fk, is_disabled) VALUES (u.upload, false);
    INSERT INTO upload_events (upload_fk, event_ts, event_type) VALUES (u.upload, now(), 1);
    INSERT INTO upload_packages (package_fk, upload_fk) VALUES (9001, u.upload);
    INSERT INTO upload_reuse (upload_fk, reused_upload_fk, group_fk, reused_group_fk) VALUES (u.upload, u.reused, 3, 3);

    INSERT INTO bucket_ars (agent_fk, upload_fk, ars_success, bucketpool_fk) VALUES (5, u.upload, true, 2);
    INSERT INTO decider_ars (agent_fk, upload_fk, ars_success) VALUES (17, u.upload, true);
    INSERT INTO kotoba_ars (agent_fk, upload_fk, ars_success) VALUES (2, u.upload, true);
    INSERT INTO readmeoss_ars (agent_fk, upload_fk, ars_success) VALUES (19, u.upload, true);
    INSERT INTO reuser_ars (agent_fk, upload_fk, ars_success) VALUES (20, u.upload, true);
    INSERT INTO spasht_ars (agent_fk, upload_fk, ars_success) VALUES (2, u.upload, true);
  END LOOP;
END $$;
