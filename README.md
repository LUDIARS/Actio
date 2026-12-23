# Actio の DB を 1 回だけ読む道具

C++ 版への切り替えの確認に使う。`main` には入れない。このブランチは、道具のファイルだけを持つ。

- `db-once.mjs`: 使い方はファイルの先頭にある。
- `sql/check_schema.sql`: `main` の `cpp/sql/check_schema.sql` と同じもの。
- `excubitor.catalog.yaml`: 検査用のサービス `actio-db-read` だけを定義する。
