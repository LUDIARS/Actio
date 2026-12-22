# Actio バックエンドの C++ 移行 — 残りの設計と分担

要件 ID `AT-PORTUS-BACKEND` の続き。2026-12-22 の K.M. の依頼に基づき、Portus への移植をクラウドの並列セッションで進めるために書いた。

この文書は、[C++ 移行仕様](portus-backend.md) の段階 5 の残りを 8 本の担当に分けるためのもの。担当ごとの指示書は管制チャンネルの `actio-cpp/workers/00-common.md` と `01`〜`08` にある。確認の基準は main `c9634be`、統合ブランチ `feat/cpp-backend`、Portus `57c5a18`、Lorica `6a7af5d`。

書いていないことは決めていない。コードを見て確かめられなかったことは「未確認」と書く。

## 1. 目的と範囲

目的は、Node.js (Hono) のバックエンドが受けている HTTP 経路・WebSocket コマンド・定期処理・起動時処理を、同じ URL と同じ応答のまま Portus (C++23) の実行ファイル `actio_backend` に移すこと。DB のスキーマとデータは Node 版と共用する。

範囲に入れるもの。

- `routes.txt` で「未」の 171 行 (うち `/ws` は移行済みで対象外、1 行は実質移行済み)
- 未移行の WebSocket コマンド 16 個と、トークンでの WebSocket 接続
- 定期処理 6 本と、起動時処理
- 移行済み 77 経路に残っている Node 版との差 (2 章)

範囲に入れないもの。この移行では行わない。

- 本番の切り替え (Excubitor の catalog と runtime の変更)
- 本社 PC での再起動
- Node 版 (`src/`、`modules/`、Hono 依存) の削除
- `frontend/` の変更。URL と応答を変えないので、変更は不要なはず
- `actio-web` (`src/web-server/`。静的ファイルの配信と `/api`・`/ws` の中継をする別プロセス)。10 章の決めてもらう点 N9

## 2. 現状の照合結果

`scripts/cpp-parity/routes.mjs` の結果は、Node 248 行のうち一致 77、無い行 171 (`materials/facts.md` の確認済み事項)。parity の 3 suite・59 要求で残っている違いは 3 つ (members の `kind`・`callName`、`PUT /api/tasks/:id`、壊れた JSON の文言)。

### 2.1 portus-backend.md の記述とコードの食い違い

| portus-backend.md の記述 | コードで見た事実 |
|---|---|
| 段階 5 の表「計画の一覧取得とグループ作成は未移行」 | 移行済み。`cpp/src/db/planning_read.cpp`・`backlog_group_create.cpp` があり、同じ文書の後半 (C-78〜C-80) とも合わない |
| 観測契約は C-80 まで | `cpp/augur.contracts.json` は C-28〜C-87 を使用中。C-81〜C-87 (コメント・カスタム項目・公開イシュー・リンク) は spec に書かれていない。C-55 は同じファイルに 2 回ある (`matchesTaskPageOrder` と外部 API の契約) |
| 契約 ID は 1 つの並び | Node 用の `augur.contracts.json` (リポジトリ直下) も C-5〜C-61 を使う。C-46〜C-61 は 2 つのファイルで別の意味を持つ。番号は「ファイルごと」に見る必要がある |
| 共通入口に POST `/api/setup/local-config`「初回設定専用の入口」 | 本体 (`modules/setup/routes.ts:12`) は `/api/setup/*` の全メソッドに 410 を返す。保存する実装は、DB 接続先が未設定のときだけ `src/bootstrap.ts` が本体の代わりに立てる別の画面 (`src/setup/setup-app.ts:65`) |
| `GET・HEAD /api/public/issues` | C++ は GET・HEAD のほか POST・PUT・PATCH・DELETE・OPTIONS・CONNECT・TRACE に 405 を登録済み (`cpp/src/http/public_issue_routes.cpp:103-112`)。`routes.txt` の「未 ALL /api/public/issues」は照合スクリプトが `ALL` を突き合わせられないだけ |
| 段階 4「割当・完了・優先度・作業者の変更は既存の通知送信箱に積む」 | 送信箱には積む。ただし Node が後から足した 3 つが C++ に無い: (1) 状態変化を Cc の変更列へ送る `recordCcLedgerEvent` (`modules/task/routes.ts:587`)、(2) 責任者が AI メンバーのときの作業者そろえ `alignExecutorWithAssignee` (`routes.ts:327,550`)、(3) AI メンバーだけに宛てた通知を `skipped` で残す処理 (`notifications/enqueue.ts`)。`cpp/src` に該当する文字列は無い |
| チーム管理は移行済み | `PUT`・`DELETE /api/teams/:teamId/members/:userId` は `ai:` で始まる id を 400 で拒否する (`team-member-routes.ts:74,88`)。C++ は拒否しない (spec にも書いてある残件) |
| 段階 2「Cloudflare Access、既存セッション…の成否ごとに照合」 | C++ が認めるのは直接ループバックの持ち主だけ。既存の `LocalRoutes` (`concordia_routes.cpp`) は土台の `Identity` を使っていない。`allowed_hosts` も localhost 系だけ |
| グループ予定「Node が書く活動ログは未移行」 | そのとおり未移行。ほかに PM のプロジェクト作成・削除、`x-actio-acting-for` の記録 (`src/auth/acting-for.ts`) も C++ に無い |
| (記述なし) スクラムマスター境界 | `X-Actio-Scrum-Master` を付けた書き込みを `/api/*` 全体で 403 にする middleware (`scrum-master/boundary.ts`) は、移行済みの書き込み経路にも掛かる。`cpp/src` にこのヘッダーを見る処理は無いので、いまの候補は同ヘッダー付きの書き込みを拒否しない |
| (記述なし) 全体 middleware | request id、access log、CORS、セキュリティヘッダー、500 の JSON、`invalid_json` は C++ に無い (facts.md) |

### 2.2 Node 版の動作で、不具合に見えるもの

直すとは決めない。そのまま写すのを仮の扱いとし、10 章 N1 で K.M. に決めてもらう。権限の確認に関わるものは、この文書に書かず担当 03 の指示書に置く。

| 場所 | 動作 |
|---|---|
| `modules/notification/routes.ts:23,51,123,146,193,227,265` | 未ログインに 401 ではなく 400 `Authentication required` を返す |
| `modules/group/routes.ts:88-150` | グループ詳細のメンバー名は常に `"Unknown"`、email は `""`。`userListRepo.findByIds` が id・major・createdAt しか読まないため |
| `modules/group/routes.ts:411` | `/api/groups/users/search` は `{id}` だけを返す (name・email は undefined で JSON から落ちる) |
| `modules/group/routes.ts:328,397` ほか、`modules/settings/routes.ts`、`modules/notification/routes.ts`、`modules/external-api/key-management.ts` | 活動ログと応答文に `userRepo.findById(id).name` (読み書き禁止の旧列) を使う。招待の応答は `${旧列 name} をグループに招待しました` |
| `modules/settings/routes.ts:54-75` | `PUT /api/settings` は保存した後で利用者 ID を確かめ、無ければ 401 を返す (保存は済んでいる)。admin ガードがあるので通常は起きない |
| `src/db` の PostgreSQL 宣言 | `issue_links`・`comments`・`custom_field_values` を宣言しておらず `/api/links`・`/api/comments` が 500 (facts.md) |
| `src/db/dialects/postgres.ts:139-147`、`src/db/repository.ts:792-809` | PostgreSQL の `groups` に `enabled_modules` 列が無い (`src/db/schema.ts:147` の SQLite 側にだけある)。`GET /api/groups/:id/modules` は常に `{"enabledModules":[]}`。`PUT` は検査を通ると必ず 500 (更新する列が無く drizzle が `No values to set` を投げる) |
| `modules/external-api/routes.ts:533-588` | 外部タスク作成は `ownerId` の存在を確かめない。無い利用者なら FK 違反で 500 になるはず (未確認: 実行していない) |

### 2.3 規模 (実測)

担当ごとに、写す元になる Node のファイルを `wc` で数えた。コメントと空行を含む。行が長いファイルが多いので、バイト数も並べる。

| 担当 | 行 | バイト | ファイル | 注 |
|---|---:|---:|---:|---|
| 01 access | 2,393 | 89,865 | 21 | 既存 C++ (`concordia_routes.cpp` 638 行、`ws/*`) の作り替えを含まない数 |
| 02 platform | 3,092 | 114,000 | 26 | `plugins/loader.ts`・`config/secrets.ts` は一部だけ写す |
| 03 collab | 3,076 | 100,616 | 10 | 63 行のうち 38 行は同じ 19 経路の二重マウント。`group.ts` (WS) と `external-api/routes.ts` は一部移行済み |
| 04 pm | 3,829 | 144,788 | 35 | 27 経路のうち 20 は移行済み。残りは同期・分析・LLM マージ |
| 05 team | 1,816 | 83,441 | 33 | ほかに移行済み経路の残件 (2.1) |
| 06 plansupport | 1,534 | 107,540 | 34 | `lib/terpsichore/src` の支援・委託の部分を含む |
| 07 sprint | 2,145 | 122,240 | 40 | `lib/terpsichore/src/sprint-phase*.ts` を含む |
| 08 chat | 1,491 | 105,115 | 31 | |

バイト数で 83〜145 KB。最大の 04 は移行済みの部分を含むので、新しく書く量は 03・07 と同程度と見ている (未確認: 移行済み分を差し引いた数は測っていない)。

## 3. 残りの一覧

担当番号は 6 章の担当。呼び出し元は `frontend/src` と資料を grep して確かめた。Concordia・dots・Breviarium などの相手側リポジトリはクラウドに無いので、相手側のコードは未確認。

### 3.1 HTTP 経路 (171 行)

対象外と移さないもの。

| method path | Node | 扱い |
|---|---|---|
| GET `/ws` | `src/ws/handler.ts:36` | 対象外。Upgrade と購読は移行済み (`cpp/src/ws/`)。残るトークン認証は 01、未移行コマンドは 3.2 |
| ALL `/api/public/issues` | `modules/public-issues/routes.ts:22` | 移さない。C++ は主要メソッドごとに 405 を登録済み (2.1)。独自メソッド名への応答は未確認 |

担当 01 access (13 行)。

| method path | Node | 呼び出し元 |
|---|---|---|
| GET `/api/auth/login-url` | `src/auth/routes.ts:57` | frontend (api.ts / cernere-composite) |
| POST `/api/auth/exchange` | `src/auth/routes.ts:69` | frontend (api.ts / cernere-composite) |
| POST `/api/auth/logout` | `src/auth/routes.ts:104` | frontend (api.ts / cernere-composite) |
| GET `/api/auth/ws-token` | `src/auth/routes.ts:122` | frontend (api.ts / cernere-composite) |
| GET `/api/auth/users/list` | `src/auth/routes.ts:173` | frontend (api.ts / cernere-composite) |
| GET `/api/auth/users` | `src/auth/routes.ts:235` | frontend (api.ts / cernere-composite) |
| PUT `/api/auth/users/:id/role` | `src/auth/routes.ts:257` | frontend (api.ts / cernere-composite) |
| GET `/api/profile/me` | `modules/profile/routes.ts:27` | frontend (api.ts) |
| PUT `/api/profile/me` | `modules/profile/routes.ts:62` | frontend (api.ts) |
| GET `/api/profile/users/:id` | `modules/profile/routes.ts:100` | frontend (api.ts) |
| GET `/api/profile/me/roles` | `modules/profile/routes.ts:119` | frontend (api.ts) |
| PUT `/api/profile/me/roles/:groupId` | `modules/profile/routes.ts:135` | frontend (api.ts) |
| GET `/api/profile/groups/:groupId/roles` | `modules/profile/routes.ts:177` | frontend (api.ts) |

担当 02 platform (31 行)。

| method path | Node | 呼び出し元 |
|---|---|---|
| GET `/.well-known/corpus-service.json` | `src/app.ts:148` | Corpus と frontend (declarative.ts)。actio-web が中継 |
| GET `/api/admin/activity-logs` | `src/app.ts:259` | frontend (api.ts) |
| GET `/` | `src/app.ts:270` | 未確認 |
| GET `/api/ready` | `src/app.ts:364` | 未確認 (frontend・scripts に無し。Excubitor の死活は /api/health/live) |
| GET `/api/health` | `src/app.ts:366` | 未確認 (frontend・scripts に無し。Excubitor の死活は /api/health/live) |
| GET `/api/setup/status` | `modules/setup/routes.ts:6` | frontend (api.ts) |
| ALL `/api/setup/*` | `modules/setup/routes.ts:12` | frontend (api.ts が POST /api/setup/local-config を持つ。本体では常に 410) |
| GET `/api/admin/modules` | `src/plugins/admin-routes.ts:69` | 未確認 (frontend の一致は画面の URL /admin/modules だけ。API の呼び出し箇所は未確認) |
| POST `/api/admin/modules/:id/enable` | `src/plugins/admin-routes.ts:99` | 未確認 (frontend の一致は画面の URL /admin/modules だけ。API の呼び出し箇所は未確認) |
| POST `/api/admin/modules/:id/disable` | `src/plugins/admin-routes.ts:120` | 未確認 (frontend の一致は画面の URL /admin/modules だけ。API の呼び出し箇所は未確認) |
| POST `/api/admin/modules/:id/uninstall` | `src/plugins/admin-routes.ts:143` | 未確認 (frontend の一致は画面の URL /admin/modules だけ。API の呼び出し箇所は未確認) |
| GET `/api/admin/modules/manifests` | `src/plugins/admin-routes.ts:160` | frontend (moduleFederation.ts) |
| POST `/api/admin/modules/install-package` | `src/plugins/dynamic-loader.ts:60` | 未確認 (frontend に無し) |
| GET `/api/tasks/plugins` | `modules/task/routes.ts:120` | frontend (api.ts) |
| GET `/api/user-prefs` | `modules/user-prefs/routes.ts:33` | frontend (api.ts) |
| GET `/api/user-prefs/:key` | `modules/user-prefs/routes.ts:44` | frontend (api.ts) |
| PUT `/api/user-prefs` | `modules/user-prefs/routes.ts:57` | frontend (api.ts) |
| DELETE `/api/user-prefs/:key` | `modules/user-prefs/routes.ts:87` | frontend (api.ts) |
| GET `/api/example/hello` | `modules-ext/example/server.ts:29` | 未確認 (PoC。frontend に無し) |
| GET `/api/example/hello/me` | `modules-ext/example/server.ts:36` | 未確認 (PoC。frontend に無し) |
| GET `/api/settings` | `modules/settings/routes.ts:38` | frontend (api.ts) |
| PUT `/api/settings` | `modules/settings/routes.ts:54` | frontend (api.ts) |
| GET `/api/settings/export` | `modules/settings/routes.ts:91` | frontend (api.ts) |
| GET `/api/secrets/status` | `modules/secrets/routes.ts:17` | frontend (api.ts) |
| GET `/api/secrets/keys` | `modules/secrets/routes.ts:30` | frontend (api.ts) |
| GET `/api/secrets/value/:key` | `modules/secrets/routes.ts:37` | frontend (api.ts) |
| POST `/api/secrets/refresh` | `modules/secrets/routes.ts:60` | frontend (api.ts) |
| PUT `/api/secrets/:key` | `modules/secrets/routes.ts:76` | frontend (api.ts) |
| DELETE `/api/secrets/:key` | `modules/secrets/routes.ts:77` | frontend (api.ts) |
| GET `/api/admin/db/tables` | `src/admin/db-viewer.ts:29` | frontend (api.ts) |
| GET `/api/admin/db/tables/:tableName` | `src/admin/db-viewer.ts:60` | frontend (api.ts) |

担当 03 collab (63 行)。`/api/webhooks` と `/api/m5` は同じルーター。

| method path | Node | 呼び出し元 |
|---|---|---|
| GET `/api/groups/my` | `modules/group/routes.ts:30` | frontend (api.ts groups) |
| GET `/api/groups/:id` | `modules/group/routes.ts:88` | frontend (api.ts groups) |
| POST `/api/groups` | `modules/group/routes.ts:175` | frontend (api.ts groups) |
| POST `/api/groups/:id/join` | `modules/group/routes.ts:215` | frontend (api.ts groups) |
| POST `/api/groups/:id/leave` | `modules/group/routes.ts:252` | frontend (api.ts groups) |
| POST `/api/groups/:id/invite` | `modules/group/routes.ts:280` | frontend (api.ts groups) |
| PUT `/api/groups/:id/members/:memberId/role` | `modules/group/routes.ts:342` | frontend (api.ts groups) |
| GET `/api/groups/users/search` | `modules/group/routes.ts:411` | frontend (api.ts groups) |
| GET `/api/groups/:id/modules` | `modules/group/routes.ts:635` | frontend (api.ts groups) |
| PUT `/api/groups/:id/modules` | `modules/group/routes.ts:652` | frontend (api.ts groups) |
| GET `/api/webhooks/notifications/preferences` | `modules/notification/routes.ts:20` | 未確認 (frontend は /api/m5 側だけを使う) |
| PUT `/api/webhooks/notifications/preferences` | `modules/notification/routes.ts:48` | 未確認 (frontend は /api/m5 側だけを使う) |
| GET `/api/webhooks/notifications/history` | `modules/notification/routes.ts:120` | 未確認 (frontend は /api/m5 側だけを使う) |
| POST `/api/webhooks/notifications/:id/read` | `modules/notification/routes.ts:131` | 未確認 (frontend は /api/m5 側だけを使う) |
| DELETE `/api/webhooks/notifications/:id` | `modules/notification/routes.ts:143` | 未確認 (frontend は /api/m5 側だけを使う) |
| GET `/api/webhooks/templates` | `modules/notification/routes.ts:172` | 未確認 (frontend は /api/m5 側だけを使う) |
| GET `/api/webhooks/templates/:id` | `modules/notification/routes.ts:178` | 未確認 (frontend は /api/m5 側だけを使う) |
| POST `/api/webhooks/templates` | `modules/notification/routes.ts:190` | 未確認 (frontend は /api/m5 側だけを使う) |
| PUT `/api/webhooks/templates/:id` | `modules/notification/routes.ts:224` | 未確認 (frontend は /api/m5 側だけを使う) |
| DELETE `/api/webhooks/templates/:id` | `modules/notification/routes.ts:262` | 未確認 (frontend は /api/m5 側だけを使う) |
| POST `/api/webhooks/templates/preview` | `modules/notification/routes.ts:288` | 未確認 (frontend は /api/m5 側だけを使う) |
| POST `/api/webhooks/test-send` | `modules/notification/routes.ts:318` | 未確認 (frontend は /api/m5 側だけを使う) |
| GET `/api/m5/notifications/preferences` | `modules/notification/routes.ts:20` | frontend (api.ts m5) |
| PUT `/api/m5/notifications/preferences` | `modules/notification/routes.ts:48` | frontend (api.ts m5) |
| GET `/api/m5/notifications/history` | `modules/notification/routes.ts:120` | frontend (api.ts m5) |
| POST `/api/m5/notifications/:id/read` | `modules/notification/routes.ts:131` | frontend (api.ts m5) |
| DELETE `/api/m5/notifications/:id` | `modules/notification/routes.ts:143` | frontend (api.ts m5) |
| GET `/api/m5/templates` | `modules/notification/routes.ts:172` | frontend (api.ts m5) |
| GET `/api/m5/templates/:id` | `modules/notification/routes.ts:178` | frontend (api.ts m5) |
| POST `/api/m5/templates` | `modules/notification/routes.ts:190` | frontend (api.ts m5) |
| PUT `/api/m5/templates/:id` | `modules/notification/routes.ts:224` | frontend (api.ts m5) |
| DELETE `/api/m5/templates/:id` | `modules/notification/routes.ts:262` | frontend (api.ts m5) |
| POST `/api/m5/templates/preview` | `modules/notification/routes.ts:288` | frontend (api.ts m5) |
| POST `/api/m5/test-send` | `modules/notification/routes.ts:318` | 未確認 (frontend に無し。常に 501) |
| POST `/api/webhooks/webhooks` | `modules/notification/channels/webhook/routes.ts:14` | 未確認 (frontend は /api/m5 側だけを使う) |
| GET `/api/webhooks/webhooks` | `modules/notification/channels/webhook/routes.ts:57` | 未確認 (frontend は /api/m5 側だけを使う) |
| PUT `/api/webhooks/webhooks/:id` | `modules/notification/channels/webhook/routes.ts:82` | 未確認 (frontend は /api/m5 側だけを使う) |
| DELETE `/api/webhooks/webhooks/:id` | `modules/notification/channels/webhook/routes.ts:122` | 未確認 (frontend は /api/m5 側だけを使う) |
| POST `/api/webhooks/webhooks/:id/test` | `modules/notification/channels/webhook/routes.ts:135` | 未確認 (frontend は /api/m5 側だけを使う) |
| POST `/api/webhooks/webhooks/:id/rotate-secret` | `modules/notification/channels/webhook/routes.ts:142` | 未確認 (frontend は /api/m5 側だけを使う) |
| GET `/api/webhooks/webhooks/:id/logs` | `modules/notification/channels/webhook/routes.ts:160` | 未確認 (frontend は /api/m5 側だけを使う) |
| POST `/api/m5/webhooks` | `modules/notification/channels/webhook/routes.ts:14` | frontend (api.ts m5) |
| GET `/api/m5/webhooks` | `modules/notification/channels/webhook/routes.ts:57` | frontend (api.ts m5) |
| PUT `/api/m5/webhooks/:id` | `modules/notification/channels/webhook/routes.ts:82` | frontend (api.ts m5) |
| DELETE `/api/m5/webhooks/:id` | `modules/notification/channels/webhook/routes.ts:122` | frontend (api.ts m5) |
| POST `/api/m5/webhooks/:id/test` | `modules/notification/channels/webhook/routes.ts:135` | frontend (webhook の test のみ api.ts にあり。応答は常に 501) |
| POST `/api/m5/webhooks/:id/rotate-secret` | `modules/notification/channels/webhook/routes.ts:142` | frontend (api.ts m5) |
| GET `/api/m5/webhooks/:id/logs` | `modules/notification/channels/webhook/routes.ts:160` | frontend (api.ts m5) |
| GET `/api/external/docs` | `modules/external-api/routes.ts:36` | frontend (api.ts) |
| GET `/api/external/clients` | `modules/external-api/key-management.ts:32` | frontend (api.ts) |
| POST `/api/external/clients` | `modules/external-api/key-management.ts:53` | frontend (api.ts) |
| POST `/api/external/clients/:id/regenerate` | `modules/external-api/key-management.ts:114` | frontend (api.ts) |
| PUT `/api/external/clients/:id` | `modules/external-api/key-management.ts:151` | frontend (api.ts) |
| DELETE `/api/external/clients/:id` | `modules/external-api/key-management.ts:198` | frontend (api.ts) |
| GET `/api/external/reminders/preferences` | `modules/external-api/routes.ts:198` | 外部 API クライアント (API キー)。利用者は未確認 |
| PUT `/api/external/reminders/preferences` | `modules/external-api/routes.ts:225` | 外部 API クライアント (API キー)。利用者は未確認 |
| GET `/api/external/reminders/notifications` | `modules/external-api/routes.ts:282` | 外部 API クライアント (API キー)。利用者は未確認 |
| POST `/api/external/reminders/notifications/:id/read` | `modules/external-api/routes.ts:292` | 外部 API クライアント (API キー)。利用者は未確認 |
| GET `/api/external/reminders/webhooks` | `modules/external-api/routes.ts:301` | 外部 API クライアント (API キー)。利用者は未確認 |
| GET `/api/external/tasks` | `modules/external-api/routes.ts:514` | 外部 API クライアント (tasks scope)。コード中の注記は EducationLab×Calliope 連携。相手側コードは未確認 |
| GET `/api/external/tasks/:id` | `modules/external-api/routes.ts:524` | 外部 API クライアント (tasks scope)。コード中の注記は EducationLab×Calliope 連携。相手側コードは未確認 |
| POST `/api/external/tasks` | `modules/external-api/routes.ts:533` | 外部 API クライアント (tasks scope)。コード中の注記は EducationLab×Calliope 連携。相手側コードは未確認 |
| PUT `/api/external/tasks/:id` | `modules/external-api/routes.ts:590` | 外部 API クライアント (tasks scope)。コード中の注記は EducationLab×Calliope 連携。相手側コードは未確認 |

担当 04 pm (7 行)。ほかに、いま Node へ委譲している 3 経路 (同期実行・状態照会・削除) を C++ の実装に置き換える。

| method path | Node | 呼び出し元 |
|---|---|---|
| PUT `/api/pm/tasks/:taskId` | `modules/pm/routes.ts:253` | frontend (api.ts pmApi) |
| POST `/api/pm/conflicts/:conflictId/auto-merge` | `modules/pm/routes.ts:310` | frontend (api.ts pmApi) |
| GET `/api/pm/tasks/:taskId/related-commits` | `modules/pm/routes.ts:367` | frontend (api.ts pmApi) |
| GET `/api/pm/tasks/:taskId/test-coverage` | `modules/pm/routes.ts:378` | frontend (api.ts pmApi) |
| GET `/api/pm/projects/:id/analytics/progress` | `modules/pm/routes.ts:436` | frontend (api.ts pmApi) |
| GET `/api/pm/projects/:id/analytics/gompertz` | `modules/pm/routes.ts:454` | frontend (api.ts pmApi) |
| GET `/api/pm/projects/:id/analytics/report` | `modules/pm/routes.ts:461` | frontend (api.ts pmApi) |

担当 05 team (6 行)。

| method path | Node | 呼び出し元 |
|---|---|---|
| PUT `/api/tasks/:id` | `modules/task/routes.ts:399` | 未確認 (frontend の /api/tasks は PATCH。Concordia 側は未確認) |
| GET `/api/tasks/notifications` | `modules/task/notifications/admin-routes.ts:15` | 管理者の手作業 (仕様 task-integration)。frontend に無し |
| PUT `/api/teams/:teamId/ai-members/:identifier` | `modules/task/team/ai-member-routes.ts:30` | frontend (planning-api.ts) |
| DELETE `/api/teams/:teamId/ai-members/:callName` | `modules/task/team/ai-member-routes.ts:47` | frontend (planning-api.ts) |
| POST `/api/teams/planning/sprint-transfers` | `modules/task/planning/sprint-transfer-routes.ts:21` | 運用者の手作業 (仕様 team-task/spec.md §468 付近)。frontend に無し |
| GET `/api/projects/cc/:code/sprints` | `modules/task/team/project-routes.ts:33` | Breviarium (project-routes.ts の注記。相手側は未確認)。frontend に無し |

担当 06 plansupport (20 行)。

| method path | Node | 呼び出し元 |
|---|---|---|
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/implementation` | `modules/task/implementation/routes.ts:30` | frontend (implementation-api.ts) |
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/implementation/service` | `modules/task/implementation/routes.ts:31` | サービス (API キー tasks scope + X-Decided-By。仕様 praeforma-implementation-review.md。相手側は未確認) |
| POST `/api/teams/:teamId/planning/praeforma/projects/:pid/implementation/:kind/:id` | `modules/task/implementation/routes.ts:32` | frontend (implementation-api.ts) |
| GET `/api/teams/:teamId/planning/praeforma/projects` | `modules/task/planning/spec-routes.ts:16` | frontend (planning-api.ts) |
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/specs` | `modules/task/planning/spec-routes.ts:20` | frontend (planning-api.ts) |
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/specs/:sid` | `modules/task/planning/spec-routes.ts:24` | frontend (planning-api.ts) |
| POST `/api/teams/:teamId/planning/praeforma/projects/:pid/specs/:sid/backlog` | `modules/task/planning/spec-routes.ts:36` | frontend (planning-api.ts) |
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/revision-tasks` | `modules/task/planning/revision-routes.ts:30` | frontend (revision-tasks-api.ts) |
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/revision-tasks/:tid` | `modules/task/planning/revision-routes.ts:41` | frontend (revision-tasks-api.ts) |
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/revision-tasks/:tid/images/:shotId` | `modules/task/planning/revision-routes.ts:59` | frontend (revision-tasks-api.ts) |
| POST `/api/teams/:teamId/planning/praeforma/projects/:pid/revision-tasks/:tid/backlog` | `modules/task/planning/revision-routes.ts:79` | frontend (revision-tasks-api.ts) |
| GET `/api/teams/:teamId/planning/terpsichore/plan` | `modules/task/terpsichore/routes.ts:26` | frontend (terpsichore-api.ts) |
| POST `/api/teams/:teamId/planning/terpsichore/assess` | `modules/task/terpsichore/routes.ts:38` | frontend (terpsichore-api.ts) |
| PUT `/api/teams/:teamId/planning/terpsichore/plan` | `modules/task/terpsichore/routes.ts:42` | frontend (terpsichore-api.ts) |
| POST `/api/teams/:teamId/planning/terpsichore/advice` | `modules/task/terpsichore/routes.ts:49` | frontend (terpsichore-api.ts) |
| GET `/api/teams/:teamId/planning/terpsichore/execution/templates` | `modules/task/terpsichore/execution-routes.ts:39` | frontend (terpsichore-api.ts) |
| GET `/api/teams/:teamId/planning/terpsichore/execution/preview` | `modules/task/terpsichore/execution-routes.ts:40` | frontend (terpsichore-api.ts) |
| GET `/api/teams/:teamId/planning/terpsichore/execution/:id/manifest` | `modules/task/terpsichore/execution-routes.ts:45` | Cc の委託先セッション (execution-prompt.ts の文面。相手側は未確認) |
| POST `/api/teams/:teamId/planning/terpsichore/execution` | `modules/task/terpsichore/execution-routes.ts:46` | frontend (terpsichore-api.ts) |
| GET `/api/teams/:teamId/planning/terpsichore/execution` | `modules/task/terpsichore/execution-routes.ts:75` | frontend (terpsichore-api.ts) |

担当 07 sprint (17 行)。`/phase` の 3 経路は 2 つのルーターが同じ宛先を持つ。C++ では 1 つの経路がヘッダーで分ける。

| method path | Node | 呼び出し元 |
|---|---|---|
| GET `/api/teams/:teamId/planning/sprints/:id/phase` | `modules/task/scrum-master/phase-routes.ts:34` | frontend (sprint-phase-api.ts) と Terpsichore スキル (X-Actio-Scrum-Master。仕様 scrum-master.md。スキル側は未確認) |
| PUT `/api/teams/:teamId/planning/sprints/:id/phase/context` | `modules/task/scrum-master/phase-routes.ts:41` | frontend (sprint-phase-api.ts) と Terpsichore スキル (X-Actio-Scrum-Master。仕様 scrum-master.md。スキル側は未確認) |
| POST `/api/teams/:teamId/planning/sprints/:id/phase/decisions` | `modules/task/scrum-master/phase-routes.ts:49` | frontend (sprint-phase-api.ts) と Terpsichore スキル (X-Actio-Scrum-Master。仕様 scrum-master.md。スキル側は未確認) |
| GET `/api/teams/:teamId/planning/scrum-master` | `modules/task/scrum-master/role-routes.ts:32` | frontend (scrum-master-api.ts) |
| PUT `/api/teams/:teamId/planning/scrum-master` | `modules/task/scrum-master/role-routes.ts:47` | frontend (scrum-master-api.ts) |
| DELETE `/api/teams/:teamId/planning/scrum-master` | `modules/task/scrum-master/role-routes.ts:63` | frontend (scrum-master-api.ts) |
| GET `/api/teams/:teamId/planning/sprints/:id/phase` | `modules/task/sprint-gates/routes.ts:21` | frontend (sprint-phase-api.ts) と Terpsichore スキル (X-Actio-Scrum-Master。仕様 scrum-master.md。スキル側は未確認) |
| PUT `/api/teams/:teamId/planning/sprints/:id/phase/context` | `modules/task/sprint-gates/routes.ts:30` | frontend (sprint-phase-api.ts) と Terpsichore スキル (X-Actio-Scrum-Master。仕様 scrum-master.md。スキル側は未確認) |
| POST `/api/teams/:teamId/planning/sprints/:id/phase/decisions` | `modules/task/sprint-gates/routes.ts:35` | frontend (sprint-phase-api.ts) と Terpsichore スキル (X-Actio-Scrum-Master。仕様 scrum-master.md。スキル側は未確認) |
| GET `/api/teams/:teamId/planning/autonomous-sprint` | `modules/task/autonomous-sprint/routes.ts:40` | frontend (autonomous-sprint-api.ts) |
| POST `/api/teams/:teamId/planning/autonomous-sprint` | `modules/task/autonomous-sprint/routes.ts:47` | frontend (autonomous-sprint-api.ts) |
| POST `/api/teams/:teamId/planning/autonomous-sprint/:sprintId/pause` | `modules/task/autonomous-sprint/routes.ts:61` | frontend (autonomous-sprint-api.ts) |
| POST `/api/teams/:teamId/planning/autonomous-sprint/:sprintId/reconcile` | `modules/task/autonomous-sprint/routes.ts:61` | frontend (autonomous-sprint-api.ts) |
| POST `/api/teams/:teamId/planning/autonomous-sprint/:sprintId/release` | `modules/task/autonomous-sprint/routes.ts:61` | frontend (autonomous-sprint-api.ts) |
| GET `/api/teams/:teamId/planning/autonomous-sprint/dots` | `modules/task/autonomous-sprint/routes.ts:70` | dots (仕様 autonomous-sprint.md。dots 側コードは未確認) |
| POST `/api/teams/:teamId/planning/autonomous-sprint/dots/control` | `modules/task/autonomous-sprint/routes.ts:76` | dots (仕様 autonomous-sprint.md。dots 側コードは未確認) |
| POST `/api/teams/:teamId/planning/autonomous-sprint/dots/claims` | `modules/task/autonomous-sprint/routes.ts:82` | dots (仕様 autonomous-sprint.md。dots 側コードは未確認) |

担当 08 chat (12 行)。

| method path | Node | 呼び出し元 |
|---|---|---|
| POST `/api/chat/commands/access` | `modules/task/chat/command-routes.ts:18` | Concordia (command-routes.ts の注記。Cc 側コードは未確認) |
| POST `/api/chat/commands/discord/:team/interactions` | `modules/task/chat/command-routes.ts:28` | Discord (Interactions Endpoint) |
| POST `/api/teams/chat/local-team` | `modules/task/chat/routes.ts:28` | frontend (chat-api.ts / api.ts) |
| POST `/api/teams/chat/local-project` | `modules/task/chat/routes.ts:33` | frontend (chat-api.ts / api.ts) |
| GET `/api/teams/:teamId/chat/state` | `modules/task/chat/routes.ts:39` | frontend (chat-api.ts / api.ts) |
| GET `/api/teams/:teamId/chat/logs/:channel` | `modules/task/chat/routes.ts:56` | frontend (chat-api.ts / api.ts) |
| POST `/api/teams/:teamId/chat/commands` | `modules/task/chat/routes.ts:69` | frontend (chat-api.ts / api.ts) |
| PUT `/api/teams/:teamId/chat/connection` | `modules/task/chat/routes.ts:81` | frontend (chat-api.ts の base から。文字列一致は未確認) |
| PUT `/api/teams/:teamId/chat/destination` | `modules/task/chat/routes.ts:95` | frontend (chat-api.ts の base から。文字列一致は未確認) |
| PUT `/api/teams/:teamId/chat/discussion/:channel` | `modules/task/chat/routes.ts:107` | frontend (chat-api.ts の base から。文字列一致は未確認) |
| POST `/api/teams/:teamId/chat/intakes/:id/confirm` | `modules/task/chat/routes.ts:122` | frontend (chat-api.ts の base から。文字列一致は未確認) |
| POST `/api/teams/:teamId/chat/outbox/:id/retry` | `modules/task/chat/routes.ts:127` | frontend (chat-api.ts の base から。文字列一致は未確認) |

合計は 13 + 31 + 63 + 7 + 6 + 20 + 17 + 12 = 169。対象外 1、移さない 1 を足して 171。

### 3.2 WebSocket コマンド

| コマンド | Node | 呼び出し元 | 担当 |
|---|---|---|---|
| Upgrade のトークン認証 (`?token=`、HS256) | `src/ws/handler.ts:39-100` | frontend (`frontend/src/contexts/AuthContext.tsx` が `/api/auth/ws-token` を呼ぶ) | 01 |
| `group.create` `join` `leave` `invite` `update_member_role` `update_modules` | `src/ws/commands/group.ts:24,59,91,121,170,401` | frontend (`ws-commands.ts`。個々の使用箇所は未確認) | 03 |
| `pm.create_project` `update_project` `delete_project` `sync` `update_task` `resolve_conflict` `validate_task` | `src/ws/commands/pm.ts:43,66,86,107,131,179,193` | 同上 | 04 |
| `admin.update_settings` `update_user_role` | `src/ws/commands/admin.ts:26,60` | 同上 | 02 |
| `example.ping` | `modules-ext/example/server.ts` (`src/plugins/loader.ts:250` が登録) | 未確認 (PoC) | 02 |

`group.create_schedule` `create_event` `update_event` `delete_event` は移行済み。

### 3.3 定期処理

すべて `Area::every` で登録する。C++ は `ACTIO_BACKGROUND_JOBS=1` のときだけ動かす。Node 版はこの変数を読まず、常に動かす (`src/index.ts:64-82`)。

| 名前 (`every` の name) | 間隔 | Node | 外部通信 | 担当 |
|---|---|---|---|---|
| `team-sync` | 10 分、起動時にも | `modules/task/team/cc-sync.ts` (チーム → プロジェクトの順) | Concordia `GET /v1/teams` ほか | 05 |
| `task-notify` | 1 分、起動時にも | `modules/task/notifications/tick.ts` | Concordia `POST /v1/teams/:id/cards`、Memoria `POST /api/notifications` | 05 |
| `pm` | 1 分、起動時にも | `modules/pm/runtime/tick.ts` | GitHub、Notion、LLM | 04 |
| `sprint-gates` | 30 秒、起動時にも | `modules/task/sprint-gates/runtime.ts` | Concordia (会話の公開・イベント)、Cernere (Discord 本人照合) | 07 |
| `autonomous-sprint` | 30 秒、起動時にも | `modules/task/autonomous-sprint/runtime.ts` | Concordia `POST /v1/autonomous-loop/circuit-breaker/check` | 07 |
| `chat` | 30 秒、起動時にも | `modules/task/chat/runtime.ts` | Discord、Slack、Concordia、Discutere、LLM | 08 |
| `paseto-key` | 6 時間、起動時にも | `src/auth/paseto-verify.ts` | Cernere `GET /.well-known/cernere-public-key` | 01 |

Node にあって移さないもの: rate limit の掃除 (`src/middleware/rate-limit.ts` の 5 分タイマー。02 が要求時に掃除する形で持つ)、一覧キャッシュの無効化 (`notifyTaskWrite`。C++ は一覧をキャッシュしない)。

### 3.4 起動時処理

| 処理 | Node | 扱い | 担当 |
|---|---|---|---|
| 設定の取り込み (注入値 > 暗号化ローカル config > 取得 secret) | `src/bootstrap.ts`、`src/config/secrets.ts`、`local-config.ts` | `Services::setting` の差し替え。main.cpp とのつなぎは 4.5 | 02 |
| DB 接続先が無いときの初回設定画面 | `src/bootstrap.ts`、`src/setup/` | 仮: 移さない (N5) | — |
| ローカルモードの設定検査、`FRONTEND_URL`・`JWT_SECRET`・`CERNERE_URL` の必須確認 | `src/index.ts:21-29`、`src/auth/local-mode-policy.ts` | 不正な設定は起動エラー | 01 |
| Vestigium の導入、接続断ガード | `src/index.ts:9-17` | ログは Portus の `VestigiumSink`。接続断ガードは Node 固有なので移さない | 02 |
| スキーマの起動時 migration | `src/db/*-migration.ts` | 移さない。C++ はスキーマを作らない (8 章) | — |
| Composite の初期化、PASETO の鍵取得 | `src/auth/composite.ts`、`paseto-verify.ts` | 起動時に設定を読み、鍵は定期処理で取る | 01 |
| Cernere への userData スキーマ同期 | `src/plugins/schema-sync.ts` | 仮: 移さない (N6) | — |
| peer service adapter | `src/service-adapter.ts` | 仮: 移さない (N6)。パッケージの中身を読めていない | — |
| モジュールの登録 (`installModule`) | `src/app.ts`、`src/plugins/loader.ts` | example だけを固定で登録 (N3) | 02 |
| 契約ログの flush | `src/contract-runtime.ts` | C++ は Portus の `augur/contract_runtime.hpp` | — |

## 4. 共通部品

土台の API は `cpp/include/actio/area.hpp`。各部品に持ち主を 1 人決める。持ち主以外は API を使うだけで、差し替えや設定の変更はしない。

### 4.1 認証と権限 (持ち主 01)

- 利用者の特定は `Services::identity` (`Identity::resolve`)。`Area::route` がハンドラの前に必ず呼ぶ。01 が、直接ループバック (`Access::Loopback`)、Cloudflare Access (`Access::CfAccess`)、トークン (`Access::Token`。PASETO v4 → HS256 の順) を判定する実装に差し替える。ほかの担当は差し替えない。
- 経路の条件は `Guard` で書く。`Guard::open()` でも `resolve` は呼ばれるので、ローカルモードの境界 (403 `local_access_required`) は全経路に掛かる。
  - `Guard::user()`: 匿名に 401 `Authentication required`。Node の文言が違う経路 (`No token provided`、`Unauthorized`、400 など) は `Guard::open()` にして、ハンドラで `call.principal.anonymous()` を見て `HttpReject` を投げる。
  - `Guard::hasRole("admin")`: Node の `requireRole("admin")` と同じ 403 `Forbidden`。ローカルの持ち主は role が `general` なので通らない。これは Node と同じ。
  - `Guard::teamMember()` / `teamLeader()`: Node の `requireTeamRole`。経路の変数名は `{teamId}` に固定。通ると `call.teamRole` に `leader`・`member`・`admin` が入る。
- `Guard` に無い条件は、01 が出すヘッダ `actio/access/guards.hpp` の関数をハンドラの先頭で呼ぶ。宣言はこの文書で固定する (名前空間 `actio::access`)。

```cpp
struct ApiClient { std::string id; std::string userId; };   // id は api_clients の行 ID (Node の apiClientId)
// Node の requireApiKey と同じ順で判定し、拒否は HttpReject で投げる。last_used_at を更新する。
ApiClient requireApiClient(HttpCall& call, std::string_view scope);
// Node の requireTeamRole のサービス経路。X-Decided-By の利用者が役割を持たなければ 403。戻り値は判断者の ID。
std::string requireDecidedBy(HttpCall& call, std::string_view team, bool leader);
bool loopbackOrAdmin(const Call& call);     // requireLoopbackOrAdmin。false なら呼び出し側が 403 Forbidden
bool localOwnerOrAdmin(const Call& call);   // allowLocalOwnerOr(requireRole("admin"))
bool humanLogin(const Call& call);          // トークンの人間。持ち主・AI メンバー・匿名は false
```

- 持ち主かどうかは `call.principal.localOwner()` だけで決める。申告された ID では決めない。
- タスクの閲覧範囲 (`src/auth/task-visibility.ts`) は 01 が `actio/access/task_view.hpp` で出す。
- Cernere への問い合わせのうち、`UserDirectory` に無いもの (Discord の ID から利用者を引く `resolveDiscordUser`、プロフィールの取得と更新) は 01 が `actio/access/cernere.hpp` で出す。07 の定期処理が使う。

### 4.2 エラー応答 (全体の既定は 02、経路ごとは各担当)

- Node と同じ本文を返すときは `throw HttpReject(status, body)`。`{"error": 文}` だけなら `HttpReject(status, "文")`。
- 計画系 (`PlanningError`) は `{"error": message}` と 400・403・404・409。`SprintPhaseError` は 409。チャット系 (`ChatError`) はその status、それ以外の失敗は 503 `チャット処理を完了できませんでした`。
- zod の検査で落ちる入力は 400。文言は zod と同じにできないので「決めた違い Z1」(7 章) とする。status と、どの入力で落ちるかは合わせる。
- 壊れた JSON は経路で違う。`await c.req.json()` をそのまま使う経路は全体の `invalid_json` (400)。`.catch(() => null)` を付けた経路は zod の 400。チャットは 400 `入力内容を確認してください`。`HttpCall::body()` は壊れた JSON に `invalid_json` を返し、`.catch(() => null)` の経路では `HttpCall::bodyOrNull()` を使う。移行済み経路の `parseWriteBody` は `Invalid JSON body` のまま (残件。9 章)。
- 捕まえなかった例外の 500 (`{"error":"Internal server error"}`。production 以外は `message` 付き)、404、413 の本文は 02 が `Area::configure` で `internal_error`・`not_found`・`body_too_large` に設定する。
- DB の時間切れと切断は土台が 503 `Database unavailable` にする。Node には無い応答なので「決めた違い Z4」。

### 4.3 個人情報 (持ち主 01)

- 名前・メール・役割は `Services::users` (`UserDirectory::find`) で表示の直前に取り、Actio の DB に書かない。01 が Cernere への問い合わせとキャッシュに差し替える。届かないときは Node と同じ代役 (`user-<id の先頭 8 字>`、`<id>@unknown.local`、`general`) を返す。
- 旧列 (`users.name`・`email`・`role` など) は読まないし書かない。Node が旧列を読んでいる所 (2.2) は、仮に「旧列が NULL のときに Node が返す値」を返す (N1)。
- ログ、エラー本文、契約の観測値に、トークン・secret・メールを入れない。`setting` の値も同じ。

### 4.4 外部 HTTP (クライアントは各担当)

- 送信は必ず `call.services.fetch(url, request)`。テストと parity が差し替える。`portus::fetch` を直接呼ばない。
- `portus::fetch` はリダイレクトに従わない (3xx は `FetchError`)。Node の `redirect: "error"` と同じ。
- 時間切れは Node の値を `FetchRequest::timeout_ms` に入れる (Concordia の遮断照会 5 秒、チーム同期 10 秒、Genius 8 秒、Cc 委託 15 秒、Discord 20 秒 など。指示書に書く)。
- 接続先の URL は Node と同じ検査をする (http/https だけ、利用者名・パスワード・クエリ・フラグメントなし)。
- トランザクションを開いたまま外へ出ない (4.9)。
- 同じ相手のクライアントを 2 人が書かない。Concordia は用途が分かれているので担当ごとに持つ (05 チーム同期と通知、06 委託、07 遮断照会と会話、08 チャット中継)。Praeforma は 06、Cernere は 01、GitHub・Notion は 04、Discord・Slack・Discutere は 08。

### 4.5 設定と secret (持ち主 02)

- 読むのは `call.services.setting("KEY")` だけ。未設定は空文字。`portus::get_env` を直接呼ばない。
- 02 が、注入された環境変数 > 暗号化ローカル config > 取得した secret の順に読む実装へ差し替える。差し替え前でも環境変数は読めるので、ほかの担当は待たない。
- 設定の層は main が最初に組み立てる。area は名前順に登録され、登録中に `setting` を読む area があるため。`cpp/src/main.cpp` と `readLocalMode` (`cpp/src/http/local_access.cpp`) が環境変数から直接読んでいる `ACTIO_LOCAL_MODE`・`ACTIO_PORT`・`ACTIO_PM_NODE_PORT`・`ACTIO_ISSUE_CUSTOM_FIELDS`・`EXCUBITOR_SERVICE_VERSION` も、そこから読む。02 の部品が統合ブランチに入ったあと、統合の担当がつなぐ。いまはつながっていない。既定の `setting` もこれらの値も、環境変数だけを見る。
- 新しいキーを足さない。Node が読むキーをそのまま使う。Node が `process.env` を直接読む所 (`ACTIO_CC_SUBSIDIARY_IDS`、`NODE_ENV`) も `setting` で読む。

### 4.6 操作ログ (持ち主 02)

- `call.services.activity->write(userId, name, action, detail)`。Node の `logActivity` と同じ JSON 行を `logs/activity.log` に足す。既定の実装がそのまま使える。
- 書く場所と文言は Node の `logActivity` の呼び出しを写す。name の引数は Node が旧列を読む所では `"Unknown"` (4.3)。
- ログの失敗で応答を変えない。
- `x-actio-acting-for` の記録 (`src/auth/acting-for.ts`) は 02 が middleware で持つ。

### 4.7 通知の push (WebSocket は 01、呼ぶのは各担当)

- `call.services.push->notify(users, event, payload)`。対象の利用者の全接続へ `notification` フレームを送る。どのスレッドからでも呼べる。
- DB の確定後に呼ぶ。配信先はトランザクションの中で読んでおく (移行済みのグループ予定と同じ)。
- WebSocket のコマンドは `Area::command(module, action, handler, role)`。失敗は `WriteError` を投げると `command_error` とその文になる。

### 4.8 定期処理 (各担当)

- `area.every(name, interval, handler, runAtStart)`。同じ処理は重ならない。例外は土台がログに出して次回へ進む。
- 処理ごとに 1 本のスレッドで動く。`Call` は利用者なし (`anonymous`) で、期限は既定 60 秒。長い処理は `every` の最後の引数 `timeout` で延ばす。
- 外部を呼ぶ前にトランザクションを閉じ、`call.releaseDb()` で接続を返す。次の `call.db()` で取り直す。
- 応答を返したあとに走らせる処理 (Node の `void 関数()`) は `call.services.defer(name, timeout, work)`。1 本のスレッドで受けた順に動く。
- Node と C++ が同じ DB で同時に動かさない。Node は常に動かすので (3.3)、併走中の C++ には `ACTIO_BACKGROUND_JOBS=1` を入れない。チャットだけは DB のリース (`chat-runtime`) を自分で持つので二重でも片方しか進まない。

### 4.9 DB のロックとトランザクション (各担当。決まりは共通)

- 書き込みは `portus::run_postgres_transaction`。接続は `call.db()` (1 回の要求で 1 本)。接続上限 10、文の上限 7 秒、1 クエリ 1,024 行・16 MiB。これを超える読み取りは分けて読む。
- 計画・ゲート・チャット・委託・取り込みは、Node の `GateDatabase.transaction` と同じ順でロックを取る。
  1. `SELECT pg_advisory_xact_lock(hashtextextended($1, 0))`。キーは `actio-planning:<teamId>`。複数チームなら重複を除いて昇順。チームでない固定キー (`scan`、`outbox`、`events`、`autonomous-sprint-scan`、`chat-catalog`、`chat-runtime`) も同じ形で `actio-planning:` を前に付ける。
  2. `lockTasks` が false でなければ `LOCK TABLE tasks IN SHARE ROW EXCLUSIVE MODE`。
  3. トランザクション内の `SELECT ... FROM tasks` には `FOR UPDATE` (別名 `t` があれば `FOR UPDATE OF t`) を付ける。Node は SQL の文字列を見て自動で付けている (`src/db/planning-postgres.ts`)。
- 既存の `lockTeamPlan` (`planning_lock.hpp`) は `team_refs` に無いチームを 403 にする。Node のゲート系はこの確認をしないので、ゲート系では `lockPlanScopes` (`cpp/src/db/planning_scope.hpp`。1 と 2 を行う) を使い、3 は SQL に書く。
- タスクの通常の書き込みは既存の `lockTaskWrites` (`ROW EXCLUSIVE`) → 行ロックの順。ゲート系の `SHARE ROW EXCLUSIVE` と競合するので、順番を変えない。
- 外部 HTTP をまたぐ処理は、Node と同じく「準備のトランザクション → 外部 → 確定のトランザクション」に分ける (自律スプリントの着手許可、スクラムマスターの開始、委託の予約)。確定側で、準備のあとに対象が変わっていないことを確かめる。
- 再送に備える一意キー (`sprint_gate_events.event_id`、`terpsichore_runs`、タスクの `source/source_ref`) の意味を変えない。切り戻し期間は Node が同じ行を読む。

### 4.10 時刻の表現 (各担当。決まりは共通)

- 応答の日時は Node の `Date` の JSON と同じ `YYYY-MM-DDTHH:MM:SS.mmmZ` (`portus::iso_time(portus::now_ms())`)。
- 計画系の表 (`sprint_gate_*`、`sprint_scrum_master_*`、`sprint_transfers`、`task_chat_records` など) は text 列に ISO 文字列を入れる (`PlanningPostgres.timestamp`)。`tasks`・`sprints` の timestamp 列は UTC で入れる。
- Node は計画系の読み取りで、`tasks` の `deadline`・`updated_at` を秒 (切り捨て) に直して返す (`modules/task/sprint-gates/db-time.ts` の `toEpochSeconds`)。drizzle が postgres.js の日時の parser を外すので、生の SQL の timestamp は `YYYY-MM-DD HH:MM:SS[.ffffff]` の文字列で届く。応答の `deadline`・`updatedAt` が秒の整数になる経路はそのまま秒で返す。
- タイムゾーンを持たない時刻は UTC として読む。プロセスの TZ に左右されない。C++ は `cpp/src/db/db_time.hpp` の `epochSeconds` を使う。`infinity` など Node が読めない値は null。
- 指紋を計算するのが秒に直す前か後かは、場所で違う。計画一覧 (`modules/task/planning/postgres-backlog-store.ts`、`cpp/src/db/backlog_rows.cpp`) は DB の時刻の文字列のまま計算し、そのあとで秒に直す。スプリントのゲート (`modules/task/sprint-gates/snapshot.ts` の `loadTasks`) は秒に直してから計算する。2 つの指紋は別物。
- 暦の日付は `YYYY-MM-DD` の文字列で、実在する日付だけを通す。

## 5. 依存関係と始める順番

全員が今日から始められる。土台の既定 (`identity` は持ち主、`users` は代役、`setting` は環境変数) のままで、どの担当の経路も書いてテストできる。parity もローカルモードの持ち主として全経路に届く。

待つ必要があるのは次の 7 つだけ。

| 待つもの | 待つ担当 | 待たずに進める方法 |
|---|---|---|
| 01 の `actio/access/guards.hpp` (API キー、`X-Decided-By`、人間の判定) | 03 (外部 API)、06 (`/implementation/service`)、07 (dots、スクラムマスター)、08 | 01 が最初の PR でヘッダと実装を出す。それまでは 4.1 の宣言どおりに呼ぶコードを書き、持ち主だけで通る経路から進める |
| 07 の `actio/sprint/gates.hpp` (フェーズの読み取り `gateView(call, team, sprint)`) | 08 (スプリントの公開) | 08 は受付・ログ・設定の経路から進め、公開の部分は 07 の PR 後に繋ぐ |
| 05 の `actio/team/ledger.hpp` (Cc の変更列へ送る `recordLedgerEvent`) | 03 (外部タスクの更新)、06 (委託) | 05 が最初の PR でヘッダを出す。それまでは呼ぶ場所に印を付けて先へ進む |
| 01 の `actio/access/cernere.hpp` (`resolveDiscordUser`) | 07 (Concordia 経由の判断の本人照合) | 07 は経路と判断から進め、定期処理のイベント処理を最後にする |
| Terpsichore の置き場所 (B1) | 06 (判定エンジン)、07 (全体) | 書いてテストするのは進めてよい。判定ロジックを含む PR は B1 が決まるまで push しない |
| 02 の `not_found`・`internal_error`・`invalid_json` | 全員 (parity で 404・500 を比べる経路) | 比べる step に `differs` を付けず、02 の PR 後に再実行する。それまでは 4xx の正常系で確かめる |
| 01 の `concordia_routes.cpp` の作り替え | 05 (移行済み経路の残件) | 05 は自分の area に書ける分 (`PUT /api/tasks/:id`、AI メンバー、同期、通知) から進める。`task_write*.cpp`・`team_admin.cpp` は 05 の持ち物なので 01 を待たない |

順番の目安。

1. 01 は guards のヘッダを最初に出す。02 は全体のエラー応答と middleware を最初に出す。
2. 03〜08 は並行。経路 → 定期処理 → parity の順。
3. 01 が `concordia_routes.cpp` を `Identity` に載せ替えるのは、01 の自分の経路が済んでから。ここは K.M. の答え (N2) で範囲が変わる。

## 6. 担当の分担

8 本。area 名は `cpp/areas/<name>/`。共通の決まり。

- 触ってよいのは、自分の area のディレクトリ、自分の parity suite (`cpp/parity/<name>*.mjs`)、下の表で自分が持ち主の既存ファイルだけ。
- だれも触らないもの: `cpp/src/main.cpp`、`cpp/CMakeLists.txt`、`cpp/src/app/*`、`cpp/include/actio/area.hpp`・`app.hpp`、`cpp/tests/areas.cpp`、`cpp/augur.contracts.json`、`cpp/augur.inject.json`、`scripts/cpp-*`、`src/`、`modules/`、`lib/`、`frontend/`、`packages/`。土台に変更が要るときは、理由と直す案を管制チャンネルに書いて管制に頼む。
- この設計書も担当は書き換えない。決めた違いと気付いた食い違いは、自分の area の `NOTES.md` に書く。管制がまとめる。
- C++ の名前空間は `actio::<area>`。ほかの area に見せるヘッダは `cpp/areas/<name>/include/actio/<name>/` に置く。

既存の C++ ファイルの持ち主 (1 ファイル 1 人)。

| ファイル | 持ち主 | 理由 |
|---|---|---|
| `cpp/src/http/concordia_routes.cpp`、`local_access.cpp`、`local_owner.cpp`、`api_client_auth.cpp` | 01 | 認証の載せ替え。`authenticateApiClient` がクライアントの行 ID を返すようにする |
| `cpp/src/ws/service.cpp`、`sessions.cpp`、`upgrade.cpp`、`protocol.cpp` | 01 | トークンでの接続 |
| `cpp/src/ws/group_commands.cpp`、`cpp/src/db/group_events.cpp`、`group_schedule.cpp`、`group_event_input.cpp` | 03 | グループの残りと活動ログ |
| `cpp/src/http/external_routes.cpp`、`cpp/src/db/external_*.cpp` | 03 | 外部 API の残り |
| `cpp/src/http/pm_operations.cpp`、`cpp/src/db/pm_*.cpp`、`cpp/include/actio/pm_operations.hpp` | 04 | Node への委譲を置き換える |
| `cpp/src/db/team_admin.cpp`、`team_settings.cpp`、`task_write*.cpp`、`task_notifications.cpp` | 05 | members の `kind`・`callName`、AI の拒否、作業者そろえ、変更列、`skipped` |
| `cpp/src/db/sprint_write*.cpp`、`sprint_impact.cpp`、`planning_lock.hpp` | 07 | ゲートとの整合 |
| `cpp/src/db/backlog_*.cpp`、`planning_read.cpp`、`task_read*.cpp`、`task_list_query.cpp`、`task_projection.cpp` | 01 | 閲覧範囲 (トークン利用者) を SQL に入れるとき。N2 が決まるまで触らない |
| 上に無い既存ファイル | 管制 | 変更が要るときは頼む |

`concordia_routes.cpp` に 1 行足せば済むこと (例: `PUT /api/tasks/{id}` の登録) も、持ち主でない担当は自分の area から同じ関数を呼ぶ経路を登録して済ませる。

### 01 access — 認証・境界・プロフィール

- area: `cpp/areas/access/`。経路 13、WebSocket のトークン認証、定期処理 `paseto-key`。
- 中身: `Identity` と `UserDirectory` の差し替え、`allowed_hosts` への公開 host の追加、guards のヘッダ、`/api/auth/*`、`/api/profile/*`、Cernere のクライアント (HTTP ログイン + プロジェクト WebSocket)、既存 `LocalRoutes` の載せ替え。
- 受け入れ条件: (1) ループバック・Cloudflare Access・トークン・匿名・それ以外の 5 通りで、Node と同じ status と本文になる。(2) `ACTIO_TUNNEL_AUTH` の 2 つの値と不正な設定の起動エラーを単体テストで確かめる。(3) guards の 5 関数が 4.1 の宣言どおり。(4) 土台の CTest 17 件が通る。
- テスト: `cpp/areas/access/tests/`。JWT・PASETO・Access の署名は固定の鍵で作った入力で確かめる。parity は `access.mjs` (ローカル) と `access_token.mjs` (`ACTIO_LOCAL_MODE=0` と `JWT_SECRET`)。

### 02 platform — 入口・全体 middleware・管理・設定

- area: `cpp/areas/platform/`。経路 31、WebSocket コマンド 3、起動時処理。
- 中身: request id、access log、CORS、セキュリティヘッダー、500・404・413・`invalid_json`、rate limit (`/api/setup/*`)、`acting-for` の記録、`setting` の差し替え、`/`・`/api/ready`・`/api/health`・corpus、setup、settings、secrets、user-prefs、DB 閲覧、モジュール管理、example、`/api/tasks/plugins`、活動ログの一覧。
- 受け入れ条件: (1) 移行済み経路を含む全経路の応答に、Node と同じヘッダー (X-Request-Id、セキュリティ 6 種、CORS) が付く。X-Request-Id の値は Z5 (7.3)。(2) 存在しない経路と例外の本文が Node と一致するか、違いを `NOTES.md` に書いて管制に上げる。(3) secret の値がどの応答にもログにも出ない。
- テスト: `cpp/areas/platform/tests/`。parity は `platform.mjs`。ヘッダーは step の `compareHeaders` で比べる。

### 03 collab — グループ・通知管理・外部 API

- area: `cpp/areas/collab/`。経路 63 (実体は 44)、WebSocket コマンド 6。
- 中身: `/api/groups` の残り 10、`/api/m5` と `/api/webhooks` の 19 経路を 2 つの付け根に登録、テンプレートの描画、外部 API のクライアント管理 5・docs 1・リマインダー 5・タスク 4。
- 受け入れ条件: (1) 2.2 の動作を仮の扱いどおりに写し、写した所を `NOTES.md` に列挙する。(2) `/api/m5/x` と `/api/webhooks/x` が同じ関数を通る。(3) secret (webhook、API クライアント) は作成・再発行の応答にだけ出る。bcrypt はコスト 10 で既存の検証と往復する。
- テスト: `cpp/areas/collab/tests/`。parity は `collab_groups.mjs`、`collab_notify.mjs`、`collab_external.mjs`。

### 04 pm — PM の残りと同期

- area: `cpp/areas/pm/`。経路 7、WebSocket コマンド 7、定期処理 `pm`、委譲している 3 経路の置き換え。
- 中身: タスク更新と review 遷移の証跡、関連コミット・テスト照会、LLM マージ、進捗・ゴンペルツ・総合レポート、GitHub・Notion の同期、同期ロック、リマインダーの周期。
- 受け入れ条件: (1) 同じプロジェクトの同期が REST・WebSocket・定期処理のどこから来ても 1 本しか走らない。同期中の削除は 409。(2) `ACTIO_PM_NODE_PORT` があるときは従来どおり Node へ委譲し、無いときだけ C++ の実装を使う (N7 の仮の扱い)。(3) トークンは既存の `pm_token_box` の形式のまま。
- テスト: `cpp/areas/pm/tests/`。parity は `pm.mjs`。GitHub・Notion は mock。

### 05 team — チーム同期・AI メンバー・通知の配送

- area: `cpp/areas/team/`。経路 6、定期処理 `team-sync` と `task-notify`、移行済み経路の残件。
- 中身: AI メンバーの登録・削除、スプリント移管、プロジェクト別スプリント集計、通知の管理一覧、`PUT /api/tasks/:id`、Concordia からのチーム・プロジェクト同期、期限前の検出と送信箱の配送、Cc の変更列、members の `kind`・`callName`、作業者そろえ、`skipped`。
- 受け入れ条件: (1) facts.md の残った違い (1)(2) が parity で消える。(2) 同期は子会社 ID ごとに独立して取り、`cc_settings.subsidiary_id` を保存し、1 つの失敗でほかを止めない。(3) 移管は両チームの計画ロック、dry-run、監査、逆操作を保つ。
- テスト: `cpp/areas/team/tests/`。既存の `tests/team_admin.cpp`・`task_write.cpp` も 05 が直す。parity は `team.mjs` と、既存 `migrated.mjs` の `differs` 外し。

### 06 plansupport — 仕様の取り込みとスプリント支援

- area: `cpp/areas/plansupport/`。経路 20。
- 中身: Praeforma のプロジェクト・仕様・仕様修正タスク・画像・実装確認、バックログへの登録、Terpsichore の支援計画・評価・助言、Cc への実行委託、判定エンジンのうち支援と委託の部分。
- 受け入れ条件: (1) Pf に届かないとき 502 と Node と同じ文。(2) 登録は直前に Pf を読み直し、指紋が変わっていれば 409。(3) 委託は再送しない。応答を失ったら `unknown` で残す。(4) 評価の `sourceFingerprint` が Node と同じ値になる。
- テスト: `cpp/areas/plansupport/tests/`。parity は `plansupport_pf.mjs`、`plansupport_tp.mjs`。Pf・Genius・Concordia は mock。

### 07 sprint — フェーズ・スクラムマスター・自律スプリント

- area: `cpp/areas/sprint/`。経路 17 (宛先 14)、middleware 1、定期処理 `sprint-gates` と `autonomous-sprint`。
- 中身: フェーズの表示・確認内容・判断、スクラムマスターの付け外しと代行、`X-Actio-Scrum-Master` の境界、自律スプリントの登録・操作・dots の管制・着手許可、判定エンジンのうちフェーズの部分。
- 受け入れ条件: (1) 判断の再送 (同じ `eventId`) が同じ結果を返し、内容が違えば 409。`request_hash` が Node と同じ値。(2) 最初の業務書き込みより後の失敗は全体を戻す。(3) 境界の middleware が移行済みの書き込み経路にも効く。(4) 遮断照会が `open` で 409、確認不能で 503。
- テスト: `cpp/areas/sprint/tests/`。parity は `sprint_gates.mjs`、`sprint_auto.mjs`。Concordia は mock。

### 08 chat — チャット連携

- area: `cpp/areas/chat/`。経路 12、定期処理 `chat`。
- 中身: 接続・投稿先・議論参加の設定、ログ、受付の確定、送信箱の再送、Discord の Interactions、Concordia 向けの入場確認、Discord・Slack・Concordia の transport、受付の審査、スプリントの公開。
- 受け入れ条件: (1) 定期処理は DB のリースを持つ 1 プロセスだけが進む。(2) Discord の署名 (Ed25519) を検証し、5 分より古い時刻を拒否する。(3) 送信結果が不明な送信は再送しない。(4) 権限の無い接続先のログを返さない。
- テスト: `cpp/areas/chat/tests/`。parity は `chat.mjs`。Discord・Slack・Concordia・Discutere は mock。

### 8 本にした理由

機能のまとまりで切ると 11 個 (認証、入口と管理、グループ、通知、外部 API、PM、チーム、Pf、支援、スプリント、チャット) になった。グループ・通知管理・外部 API は 1 つずつが小さく、同じ CRUD の形なので 03 にまとめた。Pf の取り込みと Terpsichore の支援はどちらも計画画面の補助で、合わせて 1 人分なので 06 にまとめた。判定エンジンは使う側に付けて 06 と 07 に分けた。

## 7. 契約 ID と Node 版との照合

### 7.1 契約 ID

使用中の番号 (`cpp/augur.contracts.json`) は C-28〜C-87。C-81 からではなく、次の範囲を使う。

| 担当 | 範囲 |
|---|---|
| 管制・土台 | C-88〜C-99 |
| 01 access | C-100〜C-119 |
| 02 platform | C-120〜C-139 |
| 03 collab | C-140〜C-169 |
| 04 pm | C-170〜C-189 |
| 05 team | C-190〜C-209 |
| 06 plansupport | C-210〜C-229 |
| 07 sprint | C-230〜C-259 |
| 08 chat | C-260〜C-279 |

足りなくなったら管制に頼む。範囲の外を使わない。

`cpp/augur.contracts.json` はだれも直接書かない。担当は次の 2 つを自分の area に置く。

- 述語: `cpp/areas/<name>/contracts/<symbol>_contract.hpp` (既存の `cpp/contracts/*.hpp` と同じ書き方)
- 登録の断片: `cpp/areas/<name>/contracts.json`。`cpp/augur.contracts.json` の `contracts` の要素と同じ形の配列

`::augur::invoke_observed(...)` の包みは Augur の道具がハッシュ付きで注入する。クラウドには `augur` が無いので、担当は包みを書かない。契約の対象にする関数を、断片の `symbol` と同じ名前の独立した関数にしておく。述語は area のテストから直接呼んで確かめる。断片の取り込みと注入は、全担当の PR が入ったあとで管制が 1 回で行う (N8)。

### 7.2 照合の方法

- 準備: `scripts/cpp-cloud.sh` (依存・ビルド・CTest) と `node scripts/cpp-parity/node-ref.mjs` (Node 版の写し)。写しの依存は `package-lock.json` の版をそのまま入れる。lock と違う版が入れば node-ref が止まり、写しがいまの lock と合わなければ run.mjs が止まる。
- 実行: `node scripts/cpp-parity/run.mjs <suite> [-v]`。使い捨ての PostgreSQL に同じ初期状態を 2 つ作り、Node 版と C++ に同じ要求を送って、応答・行・外部への要求を比べる。照合用の DB は宣言された表 (`drizzle-kit export`) をすべてそろえ、足りなければ止まる。`-v` で Node 版の応答も出るので、両方が同じ誤りを返しているだけでないかを見る。
- 経路の網羅: `node scripts/cpp-parity/routes.mjs --missing`。自分の行が消えていること。

suite は `cpp/parity/<area>*.mjs`。1 ファイルが 1 つの `export default`。書き方の詳細は `cpp/parity/README.md`。

```js
export default {
  env: { ACTIO_BACKGROUND_JOBS: "1" },           // 両方の backend に渡す環境変数
  mocks: { CONCORDIA_URL: call => ({ status: 200, json: { teams: [] } }) },  // 名前が環境変数になり、値は代役の URL
  seed: `INSERT INTO ...;`,                     // 両方の DB に入れる初期データ
  steps: [
    { name: "作成", method: "POST", path: "/api/x", body: { a: 1 }, save: { id: "item.id" } },
    { path: "/api/x/{{id}}", volatile: ["item.fingerprint"] },
    { name: "決めた違い", path: "/api/y", differs: "Z1: zod の文言" },
  ],
  tables: ["x_rows", "SELECT a, b FROM y ORDER BY a"],   // 終了後に比べる行
  settleMs: 500,                                // 定期処理や後追いの書き込みを待つ時間
};
```

- 比べるのは status、`content-type`、本文。step に `compareHeaders: ["x-request-id"]` を書くと、比べるヘッダーはその一覧に置き換わる。本文を比べない step は `ignoreBody: true`。
- UUID は出た順の番号に、実行中の時刻は `<now>` に置き換わる。指紋やカーソルのように値が毎回変わる項目は `volatile` で有無だけの比較にする。
- 両方が 500 番台を返した要求は、応答が同じでも失敗に数える。Node がそう答えると確かめた要求だけ、step に `fails: "理由"` を付ける。
- 外部への要求は mock が記録し、Node と C++ で同じ順・同じ本文かを比べる。suite の `calls` で、比べる送信を選べる。
- parity は既定で `ACTIO_LOCAL_MODE=1`、`TZ=UTC`。`ACTIO_PARITY_TZ=Asia/Tokyo` を付けると両方の TZ を変えて流す。時刻を扱う経路は UTC 以外でも確かめる。要求はすべて持ち主として届く。トークンの経路は suite の `env` で `ACTIO_LOCAL_MODE: "0"` と `JWT_SECRET` を入れ、step の `headers` に Bearer を付ける。
- 定期処理を比べる suite は `env` に `ACTIO_BACKGROUND_JOBS: "1"` を入れる。
- WebSocket は step に `{ ws: "connect", path: "/ws?token=..." }` と `{ ws: "module.action", payload: {...} }` を書く。応答と、その接続に届いた通知を比べる。
- 名前を付けずに実行すると、2 つの suite を並べてすべて流す。

### 7.3 決めた違いの扱い

応答を Node と変える所は、勝手に増やさない。次の 5 種類は、該当する step に `differs: "Z1: ..."` を付けてよい。

| 記号 | 内容 | 前例 |
|---|---|---|
| Z1 | 400 の文言が zod と同じでない (status は同じ) | portus-backend.md のチーム設定・並び替え |
| Z2 | Node が 500 や型の読み替えで扱う入力を 400 で拒否する | 同、グループ予定・外部 API |
| Z3 | Node が PostgreSQL で 500 になる表 (`issue_links` など) を C++ は扱える | `cpp/parity/migrated.mjs` |
| Z4 | DB の時間切れ・切断に 503 `Database unavailable` | 土台 |
| Z5 | 来た `X-Request-Id` を応答に返さない。応答には Portus の作った値が付く。Portus は変えない。ハンドラには元の値が届く | 02 の `cpp/areas/platform/envelope.cpp` (実装の予定。統合ブランチには入っていない) |

それ以外の違いは、`differs` を付けずに `NOTES.md` に「Node の応答、C++ の応答、理由」を書いて管制に上げる。K.M. が決めるまで PR の説明に未決として残す。

## 8. PR の流れと切り替え前の条件

### 8.1 PR

- ブランチは `feat/cpp-backend` から `cpp/<番号>-<area>` (例 `cpp/03-collab`)。大きければ `cpp/03-collab-groups` のように分ける。
- PR の向き先は GitHub の `feat/cpp-backend`。`main` へ向けない。CLAUDE.md は Revisor の local PR を求めるが、この移行は K.M. の 12/22 の指示で GitHub の PR を使う。
- PR に書くこと: 担当した経路、CTest の結果、parity の結果 (差の数と決めた違いの数)、`routes.mjs --missing` で消えた行、`NOTES.md` の未決事項。
- `feat/cpp-backend` への PR は、統合の担当 (土台のスレッド) が確認する。マージしてよいかは K.M. に確認中。`main` へのマージは K.M.。
- GitHub の CI (`scripts/ci-check.sh`) は C++ をビルドしない。C++ の確認は担当が `scripts/cpp-cloud.sh` と parity で行い、結果を PR に貼る。
- Windows/MSVC でのビルドはクラウドで確かめられない。8.2 の条件に入れる。

### 8.2 切り替え前の条件 (この移行ではやらない。残りの確認事項)

- `routes.mjs --missing` が、移さないと決めた行だけになる。
- 全 suite の parity が差 0。決めた違いは一覧になっていて、K.M. が見ている。
- 本番の DB に、Node の起動時 migration が作らない表 (`app_settings`、`webhook_endpoints`、`webhook_delivery_logs`、`notifications`、`notification_preferences`、`personal_events`、`plans`、`my_plans`、`sessions` など) と `cpp/sql/issue_extensions.sql` の表がある。C++ はスキーマを作らない。本番にあるかは未確認。
- 本番の認証の形 (`ACTIO_TUNNEL_AUTH` が `cf-access` か `cernere` か) を確かめる。リポジトリの catalog には指定が無く、既定は `cf-access`。`cernere` なら、移行済み 77 経路のトークン利用者対応 (N2) が済んでいること。
- `ACTIO_BACKGROUND_JOBS=1` を C++ に入れるのと同時に Node の定期処理を止める手順がある。PM の同期ロックはプロセス内なので、同期を走らせるのは 1 プロセスだけ。
- Windows (VS 2026、MSVC) でビルドと CTest が通る。Revisor の審査を通す。
- Augur の契約の注入と観測 (C-100 以降) を行う。
- 設定の読み方 (暗号化 config、Vault) が本番の起動経路で動く。`DATABASE_URL` の出どころは未確認。
- `actio-web` の中継先を C++ に向けて、ログイン・購読・一覧の最終ページ・更新を実経路で確かめる (portus-backend.md の段階 6)。
- 切り戻し: 旧 catalog と配布物で Node に戻せること。C++ が書いた行を Node が読めること (時刻・JSON の表現)。
- 仮に「移さない」とした起動時処理 (初回設定画面、Cernere のスキーマ同期、peer adapter) の扱いが決まっている。

## 9. 土台の状態

担当は土台を直さない。困った所は管制に頼む。設計中に見つかった不足のうち、次は土台に入れた。

- `HttpCall::body()` の `invalid_json`、`bodyOrNull()`
- 定期処理ごとのスレッドと期限、`Call::releaseDb()`、応答後の処理 `Services::defer`
- WebSocket コマンドごとの期限 (`Area::command` の最後の引数)
- `DATABASE_URL` を、各 area の登録のあとに `Services::setting` で読む (02 の差し替えが効く)
- middleware が `next()` のあとに `request.state` の `userId` を読める (area の経路だけ。移行済み経路は 01 の載せ替え後)
- 計画・ゲート系のロック `lockPlanScopes`
- parity での WebSocket

残っているもの。

1. `Guard` に無い条件 (API キー、`X-Decided-By`、ループバックまたは管理者) は、01 が 4.1 の guards で出す。
2. 移行済み経路の壊れた JSON は `Invalid JSON body` のまま。既存テストがこの文言を確かめているので、02 の全体のエラー応答が入ったあとで管制が合わせる。
3. 待受は常に 127.0.0.1。公開モードで外から受けるかは切り替えのときに決める。
4. Hono との既定の違い (HEAD、末尾スラッシュ、404・413 の本文) は、02 が `Area::configure` で合わせる。
5. WebSocket のコマンドは全接続で 1 本のスレッドを使う。`pm.sync` が長いと、ほかのコマンドが待つ。01 と 04 で困ったら管制に上げる。
6. `augur.inject.json` の対象に `areas/**` が無い。契約の取り込みのとき (N8) に管制が足す。
7. 非公開の Terpsichore を取り込む CMake の口は、B1 が決まってから管制が足す。
8. Cernere との通信は WebSocket なので、parity の mock で代役を立てられない。
9. main.cpp が設定の層を組み立てていない (4.5)。

middleware の order (小さいほど外側)。Node の `src/app.ts` の順。

| order | 中身 | 担当 |
|---:|---|---|
| 100 | request id (`X-Request-Id`) | 02 |
| 200 | access log | 02 |
| 300 | CORS | 02 |
| 400 | セキュリティヘッダー | 02 |
| 500 | スクラムマスターの境界 | 07 |
| 600 | `acting-for` の記録 | 02 |

Node ではローカルモードの境界がいちばん外側にある。C++ では `Identity::resolve` がハンドラの直前で動くので、境界で 403 になる応答にもヘッダーが付く。本文と status は同じ。

## 10. K.M. に決めてもらう点

### 作業を止めるもの

**B1. Terpsichore の判定ロジックをどこに置くか。** `lib/terpsichore` は非公開リポジトリ、Actio は公開リポジトリ。C++ に写して Actio の PR に入れると公開される。
- (a) Terpsichore のリポジトリに `cpp/` を足し、Actio は submodule から取り込む。**推奨**。公開範囲が今と変わらない。CMake に取り込み口を足す必要がある。
- (b) Actio に置く (公開してよいと決める)。いちばん簡単。
- (c) 判定だけ Node に残し、C++ から呼ぶ。Node が残る。
- 止まるもの: 06 の判定エンジンと 07 のフェーズ判定を含む PR の push。決まるまで、06・07 は手元でビルドとテストまで進め、判定を含まない部分 (06 の Pf 取り込み、07 のスクラムマスターの付け外し) から PR を出す。

### 止めずに進められるもの (決まるまでの仮の扱いつき)

**N1. Node の不具合に見える動作 (2.2) を写すか直すか。** (a) そのまま写す。**推奨**。切り替えと修正を分けられる。(b) 移行のついでに直す。
仮: そのまま写す。旧列 `users.name` は読まず、NULL のときの値 (`Unknown` など) を返す。写した所は各 `NOTES.md` に残す。

**N2. トークン利用者 (Cernere ログイン) を、移行済み 77 経路にも入れるか。** いまの C++ は持ち主専用で、Node の閲覧範囲 (`task-visibility.md`) を持たない。(a) この移行に入れる。本番が `ACTIO_TUNNEL_AUTH=cernere` なら必須。(b) 持ち主と Cloudflare Access だけにして、トークンは切り替え後に回す。
**推奨は (a)**。`tunnel-cernere-login.md` が本社と MELPOT の共用を目的にしているため。本番がいまどちらかは未確認。
仮: 01 は `Identity` を 3 経路とも実装する。77 経路の載せ替えは 01 の最後に回し、答えが出てから着手する。

**N3. モジュール SDK (動的な install、uninstall、example) を C++ に持つか。** C++ は npm パッケージを読み込めない。(a) 一覧・有効無効・example だけ持ち、install-package は Node の「読み込み失敗」と同じ 500 を返す。**推奨**。(b) 経路ごと廃止する (frontend の変更が要る)。
仮: (a)。

**N4. DB 閲覧と `/api/settings/export` の値の表現。** Node は postgres.js の型変換 (timestamp は ISO、bigint は文字列、jsonb は値) で返す。(a) 型ごとに同じ表現へ変換する。**推奨**。(b) PostgreSQL の `to_jsonb` のまま返し、決めた違いにする。
仮: (a)。合わない型は `NOTES.md` に書く。export は 1,024 行・16 MiB の上限に当たるので、表ごとに分けて読む。

**N5. 初回設定画面 (`src/setup/`) を移すか。** (a) 移さない。**推奨**。DB 接続先が無いときは起動エラーにし、設定は Excubitor と暗号化 config で行う。(b) 移す。
仮: 移さない。暗号化 config の読み取りは 02 が移す。

**N6. Cernere へのスキーマ同期と peer service adapter を移すか。** どちらも起動時に 1 回動く連携で、adapter のパッケージは中身を読めていない。(a) 切り替え前に必要かを確かめてから決める。**推奨**。(b) いま移す。
仮: 移さない。8.2 の条件に残す。

**N7. PM の同期を C++ に切り替える時期。** (a) C++ の実装を入れ、`ACTIO_PM_NODE_PORT` があるうちは Node へ委譲し続ける。**推奨**。併走中の二重同期を避けられる。(b) すぐ C++ に切り替える。
仮: (a)。

**N8. Augur の契約の注入をだれがどこで行うか。** クラウドに `augur` が無い。(a) 担当は述語と断片だけ書き、管制が `augur` のある環境で 1 回で注入する。**推奨**。(b) クラウドに `augur` を入れる (入手方法は未確認)。
仮: (a)。

**N9. `actio-web` (Node の静的配信と中継) を範囲に入れるか。** (a) 入れない。**推奨**。バックエンドではない。(b) Portus の静的配信に移す。
仮: 入れない。

**N10. セッションと利用者情報のキャッシュに Redis を使うか。** Node は Redis があれば使い、無ければキャッシュなしで動く。(a) C++ はプロセス内に持ち、Redis を使わない。**推奨**。依存が減る。併走中は Node とキャッシュを共有しない。(b) Portus の Redis クライアントで同じキーを使う。
仮: (a)。TTL は Node と同じ 1 時間。
