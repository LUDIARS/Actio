# Actio 開発ルール

Actio は C++23 のサービス。Node.js、TypeScript、React は使わない (2026-12-23 K.M. 決定)。足さない。
構成とコマンドは [README](README.md)、画面の作り方は [`spec/feature/node-removal.md`](spec/feature/node-removal.md) の 3.4 と [`cpp/areas/screens/NOTES.md`](cpp/areas/screens/NOTES.md)、機能の足し方は [`cpp/areas/README.md`](cpp/areas/README.md)。

## 扱う範囲 (2026-11-26 決定)

予定・カレンダーは Actio に残す。施設予約は Aedilis、チャットの議論は Discutere の担当。

- **予定 (Event):** 時間に縛られる未来の事象。要件は持たない。表は `events`。
- **タスク (Task):** 解決すべき現在の事象。要件と期限を持つ。時刻には縛られない。表は `tasks`。

## 変更を出す前に

1. `cmake -P scripts/check.cmake` を流し、全部通ることを確かめる。通らないまま出さない。
2. 応答を変えたときは `scripts/cpp-cloud.sh golden` で記録との違いを見る。わざと変えたものだけを `--update` で記録に入れ、差分を PR で説明する。
3. 新しい `.cpp` は `praesidium.json` の `native` に、ファイル名の順で足す。
4. worktree のブランチで commit し、Concordia (Cc) 経由で Revisor の local PR として出す: `POST {CONCORDIA_URL}/v1/prs/local/direct` に `{repo_path, branch, session_id?, pr_content?}`。Cc のセッションなら `session_id` を付ける。Revisor の CLI で直接出すのは、Cc が止まっていて利用者が許したときだけ。審査に通れば自動でマージされ、GitHub への公開は Revisor の GitHub App が行う。`gh pr create` などは使わない。
5. **例外 (C++ 移行、2026-12-22 K.M. 決定):** `spec/feature/portus-migration-design.md` と `spec/feature/node-removal.md` の作業は、クラウドのセッションから GitHub の PR で出す。`main` へのマージは K.M. の返事をもらってから。

## 個人データを保管しない

**Actio の DB に、名前、メール、ロール、認証のトークンなどの個人データを置かない。** Cernere だけが持つ。

- 利用者の名前は `UserDirectory` (`cpp/areas/access`) から取る。Cernere が無いときは仮の名前が返る。
- 新しい表には `user_id` だけを置く。
- 昔の列 (`users.name`、`email`、`role`、`password_hash`、`google_*`、`last_login_at`) は読み書きしない。列は消さない (`DROP COLUMN` は禁止)。
- 学科など、Actio だけの項目は置いてよい。

## DB

- PostgreSQL だけを使う。
- 表の変更は `cpp/sql/migrations/NNNN_名前.sql` に足す。`schema.sql` と `check_schema.sql` も同じ形に直す。既存の列は消さない。
- `actio_backend` は起動時に DB を変えない。`actio_admin db-apply` が変える。

## 画面

- 画面は `cpp/areas/screens`。DB を直接読まず、同じプロセスの中で API を呼ぶ。
- HTML は `html(...)` で組み立てる。文字列をつないで作らない。
- API を変えたら、それを使う画面と `cpp/web/tests` も合わせて直す。
- 画面ごとの JavaScript は作らない。足りない動きは `ui.js` に `data-` の印を 1 つ足し、`cpp/web/tests/ui_test.js` に確かめる場面を足す。

## 設定と secret

- 値をソース、ログ、エラー、コマンドの引数に出さない。
- secret は Excubitor の Vault に登録し、secret でないものは `excubitor.catalog.yaml` の `env:`、ポートと URL は topology に置く。`.env` は読まない。
- 暗号化した config の仕様は [`spec/feature/runtime-modernization.md`](spec/feature/runtime-modernization.md)。

## 非公開の部品

`lib/terpsichore` は非公開の submodule。このリポジトリは公開なので、中身、内部の応答、設計を、コード・コメント・記録・PR に書かない。
