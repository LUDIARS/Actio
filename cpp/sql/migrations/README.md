# 表の変更

`schema.sql` のあとに足す変更を、`0001_名前.sql` から順に置く。`actio_admin db-apply` が、まだ流していないものを番号の順に、1 つのトランザクションで流す。

- 流した番号は表 `actio_schema_migrations` に残る。流したファイルは直さず、次の番号で変える。
- 新しい DB は `schema.sql` と全部の変更を流して作る。
- `BEGIN`、`COMMIT`、`CREATE INDEX CONCURRENTLY` は書かない。
