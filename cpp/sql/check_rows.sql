-- C++ 版が読めない大きさのタスクを探す。読むだけで、何も変えない。0 行なら問題ない。
--   psql "$DATABASE_URL" -f cpp/sql/check_rows.sql
-- C++ 版が DB から受け取る 1 項目は 1 MiB まで。これを超えるタスクは表示も変更もできず、バックログかスプリントにあると
-- そのチームの計画の画面が開けない。C++ 版ではこの大きさのタスクを作れないので、Node 版から切り替える前だけ見ればよい。
SELECT id, team_id, left(title, 80) AS title, octet_length(to_jsonb(t)::text) AS bytes FROM tasks t
WHERE octet_length(to_jsonb(t)::text) > 1000000 ORDER BY id;
