-- SPDX-FileCopyrightText: © Fossology contributors
-- SPDX-License-Identifier: GPL-2.0-only

-- Move every key sequence past the rows loaded by seed files. A sequence can
-- serve several tables (the *_ars tables), so it is never moved backwards.
DO $$
DECLARE r record; mx bigint; lv bigint; called boolean;
BEGIN
  FOR r IN SELECT c.table_name, c.column_name,
                  substring(c.column_default from 'nextval\(''([^'']+)''') AS seq
           FROM information_schema.columns c
           WHERE c.table_schema = 'public' AND c.column_default LIKE 'nextval(%' LOOP
    EXECUTE format('SELECT max(%I) FROM %I', r.column_name, r.table_name) INTO mx;
    EXECUTE format('SELECT last_value, is_called FROM %s', r.seq) INTO lv, called;
    -- the next value is lv + 1 once called, lv before the first call
    IF mx IS NOT NULL AND mx >= 1 AND (mx > lv OR (NOT called AND mx = lv)) THEN
      PERFORM setval(r.seq, mx);
    END IF;
  END LOOP;
END $$;
