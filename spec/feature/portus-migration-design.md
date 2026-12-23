# Actio バックエンドの C++ 移行 — 設計と現状

要件 ID `AT-PORTUS-BACKEND` の続き。[C++ 移行仕様](portus-backend.md) の段階 5 の残りを、Portus (C++23) の上で 8 つの area に分けて移した。この文書は、いまの構成、決めたこと、残っている作業をまとめる。

書いてある状態は 2026-12-23 05:30 JST のもの。統合ブランチ `feat/cpp-backend` (PR #152〜#177 と、閉鎖テストの直しまで)、Portus `57c5a18`、Lorica `6a7af5d`。

書いていないことは決めていない。確かめていないことは「未確認」と書く。

## 1. 目的と範囲

目的は、Node.js (Hono) のバックエンドが受けている HTTP 経路・WebSocket コマンド・定期処理・起動時処理を、同じ URL と同じ応答のまま Portus の実行ファイル `actio_backend` に移すこと。DB のスキーマとデータは Node 版と共用する。

範囲に入れないもの。この移行では行わない。

- 本番の切り替え (Excubitor の catalog と runtime の変更)。K.M. が声をかけるまでしない
- 本社 PC での再起動
- Node 版 (`src/`、`modules/`、Hono 依存) の削除
- `frontend/` の変更。URL と応答を変えないので、変更は不要なはず
- `actio-web` (`src/web-server/`。静的ファイルの配信と `/api`・`/ws` の中継をする別プロセス。N9)

## 2. いまの状態

### 2.1 数字

| 項目 | 結果 |
|---|---|
| CTest (Linux) | 58 件すべて合格。判定の部品 (9 章) が無いビルドでは 54 件すべて合格 |
| Node 版との照合 (7.2) | 43 組 1,491 要求で差 0。UTC と日本時間で流した。決めた違いは 54 step (7.3) |
| Node と C++ の入れ替え (7.2) | 同じ DB のまま、途中で Node → C++、C++ → Node に入れ替える。43 組すべて差 0 |
| HTTP 経路 | Node 248 行のうち 245 行が移行済み。残る 3 行は数え方の都合で、移していない経路は無い (3.1) |
| WebSocket | トークンでの接続と、全コマンドが移行済み (3.2) |
| 定期処理 | 7 本すべて移行済み (3.3) |
| 並行処理の検査 (ThreadSanitizer) | 43 組をすべて流して、指摘 0 |
| Augur の契約 (7.1) | 113 件を注入した。43 組の照合で違反 0 |
| Windows (MSVC) | 未確認。Portus だけは CI で通っている |

### 2.2 Node 版の動作のうち、そのまま写したもの

不具合に見える動作も、直さずに写した (N1 の仮の扱い)。切り替えと修正を分けるため。主なもの。

| 場所 | 動作 |
|---|---|
| 通知管理 (`/api/m5`・`/api/webhooks`) | 未ログインに 401 ではなく 400 `Authentication required` (webhook は 401) |
| `GET /api/groups/:id` | メンバーの名前は常に `"Unknown"`、email は `""` |
| `GET /api/groups/users/search` | `{id}` だけを返す |
| グループの招待、活動ログ | Node は読み書き禁止の旧列 `users.name` を使う。C++ は旧列を読まず、旧列が NULL のときに Node が返す値 (`null`、`Unknown`) を返す。本番の旧列に値が残っているかは未確認 |
| グループの `enabledModules` | PostgreSQL に列が無い。読み取りは常に `[]`、更新は検査を通ると必ず 500 |
| `/api/m5/test-send`、`/webhooks/:id/test` | 廃止済みで 501 |

ほかは各 `cpp/areas/<name>/NOTES.md` の「写した動作」にある。どれも 1 か所で直せる形にしてある。

### 2.3 残っている作業

1. 判定の部品 (lib/terpsichore) の C++ を、標準のビルドに入れる。C++ は Terpsichore の PR に出してある。その `main` に入ったあと、Actio の submodule の参照先を進める。それまで、部品を使う 23 行と定期処理 2 本 (`sprint-gates`、`autonomous-sprint`) はビルドから外れ、チャットの定期処理はスプリントの投稿を止める。
2. 切り替え前の条件 (8.2)。
3. 切り替えのあと: トークンの利用者 (Cernere のログイン) を、早い時期に移した経路に通す (N2)。

## 3. 経路と処理の一覧

担当番号は 6 章の担当。呼び出し元は `frontend/src` と資料を grep して確かめた。Concordia・dots・Breviarium などの相手側リポジトリのコードは未確認。

### 3.1 HTTP 経路

Node の 248 行のうち 77 行は、この文書より前に移行済み ([C++ 移行仕様](portus-backend.md))。ここには残りの 171 行を載せる。

- 移行済み 168 行、数え方の都合 3 行。`node scripts/cpp-parity/routes.mjs --missing` にはこの 3 行だけが出る。
- 下の表で「部品」と書いた 23 行は、判定の部品があるビルドにだけ入る (9 章)。
- 数え方の都合の 3 行は、道具が `ALL` と Upgrade を突き合わせられないもの。実際には C++ にある。

| method path | Node | C++ |
|---|---|---|
| GET `/ws` | `src/ws/handler.ts:36` | Upgrade と購読 (`cpp/src/ws/`) |
| ALL `/api/public/issues` | `modules/public-issues/routes.ts:22` | GET・HEAD のほか、主要メソッドごとに 405 を登録。独自メソッド名への応答は未確認 |
| ALL `/api/setup/*` | `modules/setup/routes.ts:12` | メソッドごとに登録 (410)。下の 02 の表にも載せている |

担当 01 access (13 行)。すべて移行済み。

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

担当 02 platform (31 行)。すべて移行済み。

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

担当 03 collab (63 行)。すべて移行済み。`/api/webhooks` と `/api/m5` は同じルーターで、実体は 44 経路。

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

担当 04 pm (7 行)。すべて移行済み。同期実行・状態照会・削除の 3 経路も C++ の実装がある。`ACTIO_PM_NODE_PORT` があるあいだは Node へ中継する (N7)。

| method path | Node | 呼び出し元 |
|---|---|---|
| PUT `/api/pm/tasks/:taskId` | `modules/pm/routes.ts:253` | frontend (api.ts pmApi) |
| POST `/api/pm/conflicts/:conflictId/auto-merge` | `modules/pm/routes.ts:310` | frontend (api.ts pmApi) |
| GET `/api/pm/tasks/:taskId/related-commits` | `modules/pm/routes.ts:367` | frontend (api.ts pmApi) |
| GET `/api/pm/tasks/:taskId/test-coverage` | `modules/pm/routes.ts:378` | frontend (api.ts pmApi) |
| GET `/api/pm/projects/:id/analytics/progress` | `modules/pm/routes.ts:436` | frontend (api.ts pmApi) |
| GET `/api/pm/projects/:id/analytics/gompertz` | `modules/pm/routes.ts:454` | frontend (api.ts pmApi) |
| GET `/api/pm/projects/:id/analytics/report` | `modules/pm/routes.ts:461` | frontend (api.ts pmApi) |

担当 05 team (6 行)。すべて移行済み。

| method path | Node | 呼び出し元 |
|---|---|---|
| PUT `/api/tasks/:id` | `modules/task/routes.ts:399` | 未確認 (frontend の /api/tasks は PATCH。Concordia 側は未確認) |
| GET `/api/tasks/notifications` | `modules/task/notifications/admin-routes.ts:15` | 管理者の手作業 (仕様 task-integration)。frontend に無し |
| PUT `/api/teams/:teamId/ai-members/:identifier` | `modules/task/team/ai-member-routes.ts:30` | frontend (planning-api.ts) |
| DELETE `/api/teams/:teamId/ai-members/:callName` | `modules/task/team/ai-member-routes.ts:47` | frontend (planning-api.ts) |
| POST `/api/teams/planning/sprint-transfers` | `modules/task/planning/sprint-transfer-routes.ts:21` | 運用者の手作業 (仕様 team-task/spec.md §468 付近)。frontend に無し |
| GET `/api/projects/cc/:code/sprints` | `modules/task/team/project-routes.ts:33` | Breviarium (project-routes.ts の注記。相手側は未確認)。frontend に無し |

担当 06 plansupport (20 行)。すべて移行済み。

| method path | Node | 呼び出し元 | 状態 |
|---|---|---|---|
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/implementation` | `modules/task/implementation/routes.ts:30` | frontend (implementation-api.ts) | 移行済み |
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/implementation/service` | `modules/task/implementation/routes.ts:31` | サービス (API キー tasks scope + X-Decided-By。仕様 praeforma-implementation-review.md。相手側は未確認) | 移行済み |
| POST `/api/teams/:teamId/planning/praeforma/projects/:pid/implementation/:kind/:id` | `modules/task/implementation/routes.ts:32` | frontend (implementation-api.ts) | 移行済み |
| GET `/api/teams/:teamId/planning/praeforma/projects` | `modules/task/planning/spec-routes.ts:16` | frontend (planning-api.ts) | 移行済み |
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/specs` | `modules/task/planning/spec-routes.ts:20` | frontend (planning-api.ts) | 移行済み |
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/specs/:sid` | `modules/task/planning/spec-routes.ts:24` | frontend (planning-api.ts) | 移行済み |
| POST `/api/teams/:teamId/planning/praeforma/projects/:pid/specs/:sid/backlog` | `modules/task/planning/spec-routes.ts:36` | frontend (planning-api.ts) | 移行済み |
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/revision-tasks` | `modules/task/planning/revision-routes.ts:30` | frontend (revision-tasks-api.ts) | 移行済み |
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/revision-tasks/:tid` | `modules/task/planning/revision-routes.ts:41` | frontend (revision-tasks-api.ts) | 移行済み |
| GET `/api/teams/:teamId/planning/praeforma/projects/:pid/revision-tasks/:tid/images/:shotId` | `modules/task/planning/revision-routes.ts:59` | frontend (revision-tasks-api.ts) | 移行済み |
| POST `/api/teams/:teamId/planning/praeforma/projects/:pid/revision-tasks/:tid/backlog` | `modules/task/planning/revision-routes.ts:79` | frontend (revision-tasks-api.ts) | 移行済み |
| GET `/api/teams/:teamId/planning/terpsichore/plan` | `modules/task/terpsichore/routes.ts:26` | frontend (terpsichore-api.ts) | 移行済み (部品) |
| POST `/api/teams/:teamId/planning/terpsichore/assess` | `modules/task/terpsichore/routes.ts:38` | frontend (terpsichore-api.ts) | 移行済み (部品) |
| PUT `/api/teams/:teamId/planning/terpsichore/plan` | `modules/task/terpsichore/routes.ts:42` | frontend (terpsichore-api.ts) | 移行済み (部品) |
| POST `/api/teams/:teamId/planning/terpsichore/advice` | `modules/task/terpsichore/routes.ts:49` | frontend (terpsichore-api.ts) | 移行済み (部品) |
| GET `/api/teams/:teamId/planning/terpsichore/execution/templates` | `modules/task/terpsichore/execution-routes.ts:39` | frontend (terpsichore-api.ts) | 移行済み (部品) |
| GET `/api/teams/:teamId/planning/terpsichore/execution/preview` | `modules/task/terpsichore/execution-routes.ts:40` | frontend (terpsichore-api.ts) | 移行済み (部品) |
| GET `/api/teams/:teamId/planning/terpsichore/execution/:id/manifest` | `modules/task/terpsichore/execution-routes.ts:45` | Cc の委託先セッション (execution-prompt.ts の文面。相手側は未確認) | 移行済み (部品) |
| POST `/api/teams/:teamId/planning/terpsichore/execution` | `modules/task/terpsichore/execution-routes.ts:46` | frontend (terpsichore-api.ts) | 移行済み (部品) |
| GET `/api/teams/:teamId/planning/terpsichore/execution` | `modules/task/terpsichore/execution-routes.ts:75` | frontend (terpsichore-api.ts) | 移行済み (部品) |

担当 07 sprint (17 行)。すべて移行済み。`/phase` の 3 経路は Node の 2 つのルーターが同じ宛先を持つので、宛先は 14。C++ では 1 つの経路がヘッダーで分ける。

| method path | Node | 呼び出し元 | 状態 |
|---|---|---|---|
| GET `/api/teams/:teamId/planning/sprints/:id/phase` | `modules/task/scrum-master/phase-routes.ts:34` | frontend (sprint-phase-api.ts) と Terpsichore スキル (X-Actio-Scrum-Master。仕様 scrum-master.md。スキル側は未確認) | 移行済み (部品) |
| PUT `/api/teams/:teamId/planning/sprints/:id/phase/context` | `modules/task/scrum-master/phase-routes.ts:41` | frontend (sprint-phase-api.ts) と Terpsichore スキル (X-Actio-Scrum-Master。仕様 scrum-master.md。スキル側は未確認) | 移行済み (部品) |
| POST `/api/teams/:teamId/planning/sprints/:id/phase/decisions` | `modules/task/scrum-master/phase-routes.ts:49` | frontend (sprint-phase-api.ts) と Terpsichore スキル (X-Actio-Scrum-Master。仕様 scrum-master.md。スキル側は未確認) | 移行済み (部品) |
| GET `/api/teams/:teamId/planning/scrum-master` | `modules/task/scrum-master/role-routes.ts:32` | frontend (scrum-master-api.ts) | 移行済み |
| PUT `/api/teams/:teamId/planning/scrum-master` | `modules/task/scrum-master/role-routes.ts:47` | frontend (scrum-master-api.ts) | 移行済み |
| DELETE `/api/teams/:teamId/planning/scrum-master` | `modules/task/scrum-master/role-routes.ts:63` | frontend (scrum-master-api.ts) | 移行済み |
| GET `/api/teams/:teamId/planning/sprints/:id/phase` | `modules/task/sprint-gates/routes.ts:21` | frontend (sprint-phase-api.ts) と Terpsichore スキル (X-Actio-Scrum-Master。仕様 scrum-master.md。スキル側は未確認) | 移行済み (部品) |
| PUT `/api/teams/:teamId/planning/sprints/:id/phase/context` | `modules/task/sprint-gates/routes.ts:30` | frontend (sprint-phase-api.ts) と Terpsichore スキル (X-Actio-Scrum-Master。仕様 scrum-master.md。スキル側は未確認) | 移行済み (部品) |
| POST `/api/teams/:teamId/planning/sprints/:id/phase/decisions` | `modules/task/sprint-gates/routes.ts:35` | frontend (sprint-phase-api.ts) と Terpsichore スキル (X-Actio-Scrum-Master。仕様 scrum-master.md。スキル側は未確認) | 移行済み (部品) |
| GET `/api/teams/:teamId/planning/autonomous-sprint` | `modules/task/autonomous-sprint/routes.ts:40` | frontend (autonomous-sprint-api.ts) | 移行済み (部品) |
| POST `/api/teams/:teamId/planning/autonomous-sprint` | `modules/task/autonomous-sprint/routes.ts:47` | frontend (autonomous-sprint-api.ts) | 移行済み (部品) |
| POST `/api/teams/:teamId/planning/autonomous-sprint/:sprintId/pause` | `modules/task/autonomous-sprint/routes.ts:61` | frontend (autonomous-sprint-api.ts) | 移行済み (部品) |
| POST `/api/teams/:teamId/planning/autonomous-sprint/:sprintId/reconcile` | `modules/task/autonomous-sprint/routes.ts:61` | frontend (autonomous-sprint-api.ts) | 移行済み (部品) |
| POST `/api/teams/:teamId/planning/autonomous-sprint/:sprintId/release` | `modules/task/autonomous-sprint/routes.ts:61` | frontend (autonomous-sprint-api.ts) | 移行済み (部品) |
| GET `/api/teams/:teamId/planning/autonomous-sprint/dots` | `modules/task/autonomous-sprint/routes.ts:70` | dots (仕様 autonomous-sprint.md。dots 側コードは未確認) | 移行済み (部品) |
| POST `/api/teams/:teamId/planning/autonomous-sprint/dots/control` | `modules/task/autonomous-sprint/routes.ts:76` | dots (仕様 autonomous-sprint.md。dots 側コードは未確認) | 移行済み (部品) |
| POST `/api/teams/:teamId/planning/autonomous-sprint/dots/claims` | `modules/task/autonomous-sprint/routes.ts:82` | dots (仕様 autonomous-sprint.md。dots 側コードは未確認) | 移行済み (部品) |

担当 08 chat (12 行)。すべて移行済み。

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

合計は 13 + 31 + 63 + 7 + 6 + 20 + 17 + 12 = 169。`/ws` と `/api/public/issues` を足して 171。

存在しない経路は `/{rest:*}` の経路が受けて、Node と同じ 404 を返す。Node がプレフィックス全体に 401 を掛けている `/api/pm/*` にも同じ形の経路がある。これらは `routes.mjs` に「C++ だけにある」と出る。

### 3.2 WebSocket コマンド

すべて移行済み。

| コマンド | Node | 呼び出し元 | 担当 |
|---|---|---|---|
| Upgrade のトークン認証 (`?token=`、HS256) | `src/ws/handler.ts:39-100` | frontend (`frontend/src/contexts/AuthContext.tsx` が `/api/auth/ws-token` を呼ぶ) | 01 |
| `group.create` `join` `leave` `invite` `update_member_role` `update_modules` | `src/ws/commands/group.ts` | frontend (`ws-commands.ts`。個々の使用箇所は未確認) | 03 |
| `pm.create_project` `update_project` `delete_project` `sync` `update_task` `resolve_conflict` `validate_task` | `src/ws/commands/pm.ts` | 同上 | 04 |
| `admin.update_settings` `update_user_role` | `src/ws/commands/admin.ts` | 同上 | 02 |
| `example.ping` | `modules-ext/example/server.ts` | 未確認 (PoC) | 02 |
| `group.create_schedule` `create_event` `update_event` `delete_event` | `src/ws/commands/group.ts` | frontend のグループ画面 | 以前に移行済み。活動ログは 03 が足した |

コマンドは、期限が 8 秒までの短いものを 4 本、長いもの (`pm.sync` など) を 2 本のスレッドで動かす。同じ接続の同じコマンドは、受けた順に 1 つずつ動く。

### 3.3 定期処理

`Area::every` で登録する。C++ は `ACTIO_BACKGROUND_JOBS=1` のときだけ動かす。Node 版はこの変数を読まず、常に動かす (`src/index.ts:64-82`)。

| 名前 | 間隔 | Node | 外部通信 | 担当 | 状態 |
|---|---|---|---|---|---|
| `team-sync` | 10 分、起動時にも | `modules/task/team/cc-sync.ts` | Concordia `GET /v1/teams` ほか | 05 | 移行済み |
| `task-notify` | 1 分、起動時にも | `modules/task/notifications/tick.ts` | Concordia `POST /v1/teams/:id/cards`、Memoria `POST /api/notifications` | 05 | 移行済み |
| `pm` | 1 分、起動時にも | `modules/pm/runtime/tick.ts` | GitHub、Notion、LLM | 04 | 移行済み。`ACTIO_PM_NODE_PORT` があるあいだ、同期だけは動かさない |
| `sprint-gates` | 30 秒、起動時にも | `modules/task/sprint-gates/runtime.ts` | Concordia、Cernere (Discord の本人照合) | 07 | 移行済み (部品) |
| `autonomous-sprint` | 30 秒、起動時にも | `modules/task/autonomous-sprint/runtime.ts` | Concordia `POST /v1/autonomous-loop/circuit-breaker/check` | 07 | 移行済み (部品) |
| `chat` | 30 秒、起動時にも | `modules/task/chat/runtime.ts` | Discord、Slack、Concordia、Discutere、LLM | 08 | 移行済み。スプリントの投稿は判定の部品があるときだけ動く |
| `paseto-key` | 6 時間、起動時にも | `src/auth/paseto-verify.ts` | Cernere `GET /.well-known/cernere-public-key` | 01 | 移行済み。鍵が無ければ最初の PASETO でも取りに行く |

Node にあって移さないもの: rate limit の掃除 (5 分タイマー。C++ は要求時に掃除する)、一覧キャッシュの無効化 (C++ は一覧をキャッシュしない)。

### 3.4 起動時処理

| 処理 | Node | C++ |
|---|---|---|
| 設定の取り込み | `src/bootstrap.ts`、`src/config/secrets.ts`、`local-config.ts` | 移行済み (4.5)。AWS SSM から読む方法だけは移していない |
| DB 接続先が無いときの初回設定画面 | `src/bootstrap.ts`、`src/setup/` | 移していない (N5)。接続先が無ければ起動エラー |
| ローカルモードの設定検査、`JWT_SECRET`・`CERNERE_URL` の必須確認 | `src/index.ts:21-29`、`src/auth/local-mode-policy.ts` | 移行済み。不正な設定は起動エラー。`FRONTEND_URL` の必須確認は入っていない |
| Vestigium の導入、接続断ガード | `src/index.ts:9-17` | 移していない。C++ のコードに Vestigium への出力は無い。接続断ガードは Node 固有 |
| スキーマの起動時 migration | `src/db/*-migration.ts` | 移さない。C++ はスキーマを作らない (8.2) |
| PASETO の鍵取得 | `src/auth/paseto-verify.ts` | 定期処理 `paseto-key` |
| Cernere への userData スキーマ同期、peer service adapter | `src/plugins/schema-sync.ts`、`src/service-adapter.ts` | 移していない (N6) |
| モジュールの登録 | `src/app.ts`、`src/plugins/loader.ts` | example だけを固定で登録 (N3) |
| 契約ログの flush | `src/contract-runtime.ts` | Portus の `augur/contract_runtime.hpp` |

## 4. 共通部品

土台の API は `cpp/include/actio/area.hpp`。area の置き方は `cpp/areas/README.md`。部品ごとに持ち主の area を 1 つ決めてある。ほかの area は API を使うだけで、差し替えない。

### 4.1 認証と権限 (access)

- 利用者の特定は `Services::identity` (`Identity::resolve`)。`Area::route` がハンドラの前に必ず呼ぶ。実装は access の `AccessIdentity` で、直接ループバック (`Access::Loopback`)、Cloudflare Access (`Access::CfAccess`)、トークン (`Access::Token`。PASETO v4 → HS256 の順) を判定する。
- ローカルモードの境界 (403 `local_access_required`) は、order 250 の middleware が全経路の外側で掛ける (9 章)。
- 持ち主かどうかは `call.principal.localOwner()` だけで決める。申告された ID では決めない。Cloudflare Access を通った持ち主は、直接つないだときと同じ全経路を使える。
- 経路の条件は `Guard` で書く。
  - `Guard::user()`: 匿名に 401 `Authentication required`。Node の文言が違う経路は `Guard::open()` にして、ハンドラで `call.principal.anonymous()` を見て `HttpReject` を投げる。
  - `Guard::hasRole("admin")`: Node の `requireRole("admin")` と同じ 403 `Forbidden`。ローカルの持ち主は role が `general` なので通らない。Node と同じ。
  - `Guard::teamMember()` / `teamLeader()`: Node の `requireTeamRole`。経路の変数名は `{teamId}` に固定。通ると `call.teamRole` に `leader`・`member`・`admin` が入る。
- `Guard` に無い条件は `actio/access/guards.hpp` の関数をハンドラの先頭で呼ぶ (名前空間 `actio::access`)。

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

- `requireApiClient` は `call.principal` を変えない。以後は戻り値の `userId` を使う。`requireDecidedBy` は通ると `call.teamRole` に判断者の役割を入れる。`humanLogin` は API キーの要求かどうかを見ないので、API キーで受けた要求では呼ばない。
- タスクの閲覧範囲は `actio/access/task_view.hpp` (`resolveTaskViewer`、`canViewTask`)。
- Cernere への問い合わせは `actio/access/cernere.hpp` (`resolveDiscordUser`、`fetchProfile`、`updateProfile`、`findUsers`)。`resolveDiscordUser` は「知らない」を `nullopt`、「答えられない」を `CernereError` で返す。
- 早い時期に移した経路 (`cpp/src/http/concordia_routes.cpp` の 59 経路) と WebSocket のグループ予定の 4 コマンドは、持ち主だけを通す。トークンの利用者を通すのは切り替えのあと (N2)。

### 4.2 エラー応答 (全体の既定は platform、経路ごとは各 area)

- Node と同じ本文を返すときは `throw HttpReject(status, body)`。`{"error": 文}` だけなら `HttpReject(status, "文")`。
- 計画系 (`PlanningError`) は `{"error": message}` と 400・403・404・409。`SprintPhaseError` は 409。チャット系 (`ChatError`) はその status、それ以外の失敗は 503 `チャット処理を完了できませんでした`。
- 読めない JSON の本文は、Node の共通の処理と同じ 400 `invalid_json` (`HttpCall::body()`)。Node が `.catch(() => null)` で受ける経路は `HttpCall::bodyOrNull()` を使う。`PATCH /api/tasks/:id/lane` と `PATCH /api/teams/:teamId/settings` は Node と同じ `Invalid JSON body`。Node が独自の文 (zod など) を返す 8 経路は Z1 (7.3)。
- zod の検査で落ちる入力は 400。status と、どの入力で落ちるかは合わせる。文言を合わせていない経路は Z1。plansupport は zod と同じ文言を返す。
- 捕まえなかった例外の 500 (`{"error":"Internal server error"}`。production 以外は `message` 付き)、404、413 の本文は platform の `envelope.cpp` が持つ。
- DB の時間切れと切断は土台が 503 `Database unavailable` にする (Z4)。

### 4.3 個人情報 (access)

- 名前・メール・役割は `Services::users` (`UserDirectory::find`) で表示の直前に取り、Actio の DB に書かない。実装は Cernere への問い合わせとプロセス内のキャッシュ (1 時間、1 万人まで。N10)。届かないときは Node と同じ代役 (`user-<id の先頭 8 字>`、`<id>@unknown.local`、`general`) を返す。まとめて引くときは `findUsers`。
- 旧列 (`users.name`・`email`・`role` など) は読まないし書かない (2.2)。
- ログ、エラー本文、契約の観測値に、トークン・secret・メールを入れない。`setting` の値も同じ。

### 4.4 外部 HTTP (クライアントは各 area)

- 送信は必ず `call.services.fetch(url, request)`。テストと照合が差し替える。`portus::fetch` を直接呼ばない。
- `portus::fetch` はリダイレクトに従わない (3xx は `FetchError`)。
- 時間切れは Node の値を `FetchRequest::timeout_ms` に入れる (Concordia の遮断照会 5 秒、チーム同期 10 秒、Genius 8 秒、Cc 委託 15 秒、Discord 20 秒 など)。
- 接続先の URL は Node と同じ検査をする (http/https だけ、利用者名・パスワード・クエリ・フラグメントなし)。
- トランザクションを開いたまま外へ出ない (4.9)。
- 定期処理は、手順ごとに `jobStep(services)` で新しい `Call` を作る。期限が手順ごとに分かれ、遅い相手が後ろの手順の時間を使い切らない。停止による中断 (`portus::FetchCancelled`) は失敗として記録せず、そのまま投げ直す。
- 停止の合図 (`Services::stop`) が立つと、既定の `fetch` は応答を待たずに `portus::FetchCancelled` で終わる。自分で打ち切りを持つ要求は `Services::stopFlag()` を渡す。
- 同じ相手のクライアントを 2 つの area が書かない。Concordia は用途ごと (05 チーム同期と通知、06 委託、07 遮断照会と会話、08 チャット中継)。Praeforma は 06、Cernere は 01、GitHub・Notion は 04、Discord・Slack・Discutere は 08。

### 4.5 設定と secret (platform)

- 読むのは `call.services.setting("KEY")` だけ。未設定は空文字。`portus::get_env` を直接呼ばない。
- main が最初に `platform::installSettings` を呼び、全層を組み立てる。読む順は、Excubitor の接続先が決める 3 キー > 注入された環境変数 > `EXCUBITOR_SERVICE_CONFIG_JSON` > 暗号化したローカル config > secret-agent から受け取った secret。`ACTIO_LOCAL_MODE`・`ACTIO_PORT`・`ACTIO_PM_NODE_PORT`・`ACTIO_ISSUE_CUSTOM_FIELDS`・`DATABASE_URL` もここから読む。`EXCUBITOR_SERVICE_VERSION` だけは環境変数から直接読む。
- main を通らない道具とテストでは、platform の登録時に同じ層が入る。それより前に登録される area があるので、値は登録中でなく、要求のときか `Area::configure` の中で読む。
- AWS SSM から読む方法は移していない。`SECRETS_PROVIDER=ssm`、または未指定で `SSM_PATH_PREFIX` があるときは起動エラーにする。
- 新しいキーを足さない。Node が読むキーをそのまま使う。例外は照合の代役のためのキー (`ACTIO_PM_GITHUB_API_URL` など。ループバックだけを受ける)。

### 4.6 操作ログ (platform)

- `call.services.activity->write(userId, name, action, detail)`。Node の `logActivity` と同じ JSON 行を `logs/activity.log` に足す。
- 書く場所と文言は Node の `logActivity` の呼び出しを写す。name は Node が旧列を読む所では `"Unknown"`。
- ログの失敗で応答を変えない。
- `x-actio-acting-for` の記録は platform の middleware (order 600)。

### 4.7 通知の push と WebSocket コマンド

- `call.services.push->notify(users, event, payload)`。対象の利用者の全接続へ `notification` フレームを送る。どのスレッドからでも呼べる。
- DB の確定後に呼ぶ。配信先はトランザクションの中で読んでおく。
- コマンドは `Area::command(module, action, handler, role, timeout)`。失敗は `WriteError` を投げると `command_error` とその文になる。期限が 8 秒を超えるコマンドは長いコマンド用のスレッドで動く (3.2)。

### 4.8 定期処理と、応答後の仕事

- `area.every(name, interval, handler, runAtStart, timeout)`。同じ処理は重ならない。処理ごとに 1 本のスレッドで動く。例外は土台がログに出して次回へ進む。
- `Call` は利用者なし (`anonymous`) で、期限は既定 60 秒。
- 外部を呼ぶ前にトランザクションを閉じ、`call.releaseDb()` で接続を返す。次の `call.db()` で取り直す。
- 応答を返したあとに走らせる仕事 (Node の `void 関数()`) は `call.services.defer(name, timeout, work)`。1 本のスレッドで受けた順に動く。待ちが 256 件あると受けずに false を返す。
- 停止のとき: `Services::stop` のあと、定期処理は新しく始めない (`Services::stopping`)。main は HTTP・定期処理・WebSocket を止めてから `Services::finish` を呼び、受けてあった応答後の仕事が終わるのを待つ。
- Node と C++ を同じ DB で同時に動かさない (8.2)。チャットだけは DB のリース (`chat-runtime`) を自分で持つので、二重でも片方しか進まない。

### 4.9 DB のロックとトランザクション

- 書き込みは `portus::run_postgres_transaction`。接続は `call.db()` (1 回の要求で 1 本)。接続上限 10、文の上限 7 秒、1 クエリ 1,024 行・16 MiB・1 項目 1 MiB。
- 件数の決まっていない SELECT は、必ず `readAllRows` (`src/db/all_rows.hpp`) で読む。短い一覧は 1 回の問い合わせで返し、長い一覧はカーソルで続きを読む。並べ替えは 1 回で済み、途中で行が増減しても 1 時点の結果になる。各 area の薄い包み (`Gate::all`、`Sql::rows`、`Tx::queryAll`、`Session::all`、`queryJsonRows`) も中はこれ。`max_rows` を大きく書いて済ませない。
- 計画・ゲート・チャット・委託・取り込みは、Node の `GateDatabase.transaction` と同じ順でロックを取る。
  1. `SELECT pg_advisory_xact_lock(hashtextextended($1, 0))`。キーは `actio-planning:<teamId>`。複数チームなら重複を除いて昇順。チームでない固定キー (`scan`、`outbox`、`events`、`autonomous-sprint-scan`、`chat-catalog`、`chat-runtime`) も同じ形で `actio-planning:` を前に付ける。
  2. `lockTasks` が false でなければ `LOCK TABLE tasks IN SHARE ROW EXCLUSIVE MODE`。
  3. トランザクション内の `SELECT ... FROM tasks` には `FOR UPDATE` (別名 `t` があれば `FOR UPDATE OF t`) を付ける。Node は SQL の文字列を見て自動で付けている (`src/db/planning-postgres.ts`)。
- `lockTeamPlan` (`planning_lock.hpp`) は `team_refs` に無いチームを 403 にする。Node のゲート系はこの確認をしないので、ゲート系では `lockPlanScopes` (`cpp/src/db/planning_scope.hpp`。1 と 2 を行う) を使い、3 は SQL に書く。
- タスクの通常の書き込みは `lockTaskWrites` (`ROW EXCLUSIVE`) → 行ロックの順。ゲート系の `SHARE ROW EXCLUSIVE` と競合するので、順番を変えない。
- 外部 HTTP をまたぐ処理は「準備のトランザクション → 外部 → 確定のトランザクション」に分ける。確定側で、準備のあとに対象が変わっていないことを確かめる。
- 再送に備える一意キー (`sprint_gate_events.event_id`、`terpsichore_runs`、タスクの `source/source_ref`) の意味を変えない。切り戻し期間は Node が同じ行を読む。

### 4.10 時刻の表現

- 応答の日時は Node の `Date` の JSON と同じ `YYYY-MM-DDTHH:MM:SS.mmmZ` (`portus::iso_time(portus::now_ms())`)。
- 計画系の表 (`sprint_gate_*`、`sprint_scrum_master_*`、`sprint_transfers`、`task_chat_records` など) は text 列に ISO 文字列を入れる。`tasks`・`sprints` の timestamp 列は UTC で入れる。
- Node は計画系の読み取りで、`tasks` の `deadline`・`updated_at` を秒 (切り捨て) に直して返す。応答が秒の整数になる経路はそのまま秒で返す。C++ は `cpp/src/db/db_time.hpp` の `epochSeconds` を使う。タイムゾーンを持たない時刻は UTC として読み、`infinity` など Node が読めない値は null。
- 入力の期限は `cpp/src/db/js_date.hpp` が Node の `Date.parse` と同じ時刻に読む。日付だけなら UTC、オフセットの無い時刻はプロセスの TZ。読むのは年月日と時刻を数字で書く形だけ (7.3)。
- 指紋を計算するのが秒に直す前か後かは、場所で違う。計画一覧 (`cpp/src/db/backlog_rows.cpp`) は DB の時刻の文字列のまま計算し、そのあとで秒に直す。スプリントのゲート (`modules/task/sprint-gates/snapshot.ts` の `loadTasks`) は秒に直してから計算する。2 つの指紋は別物。
- 暦の日付は `YYYY-MM-DD` の文字列で、実在する日付だけを通す。

## 5. area の間の依存

ほかの area に見せるヘッダは `cpp/areas/<name>/include/actio/<name>/` にある。

| ヘッダ | 出す area | 使う area | 状態 |
|---|---|---|---|
| `actio/access/guards.hpp` | 01 | 03、05、06 ほか | あり |
| `actio/access/cernere.hpp`、`task_view.hpp` | 01 | 02、07 ほか | あり |
| `actio/platform/settings.hpp` (`installSettings`) | 02 | main | あり |
| `actio/team/ledger.hpp` (Cc の変更列へ送る `recordLedgerEvent`) | 05 | 03、06 | あり |
| `actio/team/notifications.hpp`、`ai_member.hpp` | 05 | 04 ほか | あり |
| `actio/sprint/gates.hpp` (`gateView(call, team, sprint)`) | 07 | 08 | あり。判定の部品が無いビルドでは常に 503 |
| 判定の部品 `terpsichore/….hpp` | Terpsichore リポジトリ | 06、07 | Terpsichore の PR に出してある (9 章) |

## 6. 担当と PR

area は `cpp/areas/<name>/`。名前空間は `actio::<name>`。PR はすべて `feat/cpp-backend` にマージ済み。

| 担当 | 中身 | PR | 状態 |
|---|---|---|---|
| 01 access | 認証の入口 (`Identity`)、ローカルモードの境界、guards、`/api/auth/*`、`/api/profile/*`、Cernere のクライアント、WebSocket のトークン接続とコマンドの並行、定期処理 `paseto-key` | #152 #163 #166 #170 #173 | 済み。トークンの利用者を早い時期の経路に通すのは切り替えのあと (N2) |
| 02 platform | request id、access log、CORS、セキュリティヘッダー、500・404・413、rate limit、`acting-for`、設定と secret、`/`・ready・health・corpus、setup、settings、secrets、user-prefs、DB 閲覧、モジュール管理、example、活動ログの一覧 | #153 #160 | 済み |
| 03 collab | グループ、通知管理 (`/api/m5`・`/api/webhooks`)、テンプレート、外部 API のクライアント管理・リマインダー・タスク、`group.*` のコマンド | #156 #159 #167 #169 | 済み |
| 04 pm | PM のタスク更新、関連コミット・テスト照会、LLM マージ、分析、GitHub・Notion の同期、`pm.*` のコマンド、定期処理 `pm` | #161 #172 | 済み。同期は `ACTIO_PM_NODE_PORT` があるあいだ Node に任せる (N7) |
| 05 team | AI メンバー、スプリント移管、プロジェクト別スプリント集計、通知の管理一覧と配送、`PUT /api/tasks/:id`、Concordia からの同期、Cc の変更列、期限の読み方 | #154 #157 #162 #168 #171 | 済み |
| 06 plansupport | Praeforma の取り込み・仕様修正タスク・実装確認。スプリント支援と Cc への実行委託 | #158 #165 #174 | 済み |
| 07 sprint | スクラムマスター役の付け外し、`X-Actio-Scrum-Master` の境界、遮断照会。フェーズ、代行、自律スプリント、定期処理 2 本 | #155 #175 #176 | 済み |
| 08 chat | チャットの設定・ログ・受付・送信箱、Discord の Interactions、入場確認、transport、定期処理 `chat` | #164 #177 | 済み |

決まり。

- area が触るのは、自分のディレクトリと自分の照合 suite (`cpp/parity/<name>*.mjs`)。Node と違う所、写した動作、未決は自分の `NOTES.md` に書く。
- 土台 (`cpp/src/main.cpp`、`cpp/CMakeLists.txt`、`cpp/src/app/*`、`cpp/include/actio/area.hpp`、`cpp/augur.*.json`、`scripts/cpp-*`) と、この設計書を直すのはまとめ役。
- `src/`、`modules/`、`lib/`、`frontend/`、`packages/` は変えない。
- 判定の部品を使う実装は `cpp/areas/<name>/terpsichore/` に置き、登録を `#if ACTIO_HAS_TERPSICHORE` で囲む (9 章)。

## 7. 契約 ID と Node 版との照合

### 7.1 契約 ID

番号はファイルごとに見る。`cpp/augur.contracts.json` は C-28〜C-88 と、下の表の番号を使う。Node 用の `augur.contracts.json` (リポジトリ直下) は別の並びで、C-46〜C-61 は 2 つのファイルで別の意味を持つ。area は次の範囲を使う。

| 担当 | 範囲 | 使用中 |
|---|---|---|
| まとめ役・土台 | C-88〜C-99 | C-88 (2 回あった C-55 の片方を付け直した) |
| 01 access | C-100〜C-119 | C-100〜C-104 |
| 02 platform | C-120〜C-139 | C-120〜C-124 |
| 03 collab | C-140〜C-169 | C-140〜C-146 |
| 04 pm | C-170〜C-189 | C-170〜C-177 |
| 05 team | C-190〜C-209 | C-190〜C-198 |
| 06 plansupport | C-210〜C-229 | C-210〜C-216 |
| 07 sprint | C-230〜C-259 | C-230〜C-234 |
| 08 chat | C-260〜C-279 | C-260〜C-265 |

述語は area の `cpp/areas/<name>/contracts/<symbol>_contract.hpp` に 1 つずつ置き、登録はすべて `cpp/augur.contracts.json` に書く。契約は `augur` が関数の本体に注入してある (`/* augur-inject:… */` の付いた所)。注入した行は手で直さない。契約か、契約の付いた関数の位置・引数・戻り値を変えたら、Augur のリポジトリで次を流す。

```sh
node --experimental-strip-types scripts/inject-logs.ts remove --project <Actio>/cpp
node --experimental-strip-types scripts/inject-logs.ts apply --include-existing --project <Actio>/cpp
node --experimental-strip-types scripts/inject-logs.ts check --strict --project <Actio>/cpp
```

- 記録するのは契約の番号・場所・結果だけで、引数と戻り値は記録しない。書き先は `VESTIGIUM_LOGS_DIR` (未設定なら `logs/`) の `contracts.jsonl`。
- 要求ごと・行ごとに呼ばれる関数は、正常の記録を 100 回に 1 回にする (`sample: 0.01`。C-30・C-31・C-78・C-102・C-103・C-104・C-122)。違反は毎回記録する。
- 述語は本体のあとに引数を読む。本体の中で引数を書き換えたり `std::move` したりしない。
- 照合の道具は、C++ 版が違反を 1 件でも記録すると失敗する (7.2)。単体テストは決め打ちの行を返す偽の DB を使うので、テストの記録には違反が残る。

### 7.2 照合の方法

- 準備: `scripts/cpp-cloud.sh` (依存・ビルド・CTest) と `node scripts/cpp-parity/node-ref.mjs` (Node 版の写し)。写しの依存は `package-lock.json` の版をそのまま入れる。
- 実行: `node scripts/cpp-parity/run.mjs [suite] [-v]`。使い捨ての PostgreSQL に同じ初期状態を 2 つ作り、Node 版と C++ に同じ要求を送って、応答・行・外部への要求・WebSocket の通知を比べる。`-v` で Node 版の応答も出るので、両方が同じ誤りを返しているだけでないかを見る。
- 入れ替え: `node scripts/cpp-parity/run.mjs --handover`。各 suite の半分で backend を止め、同じ DB でもう片方を起動して続ける。Node → C++ (切り替え) と C++ → Node (切り戻し) の両方を、Node を途中で起動し直した結果と比べる。片方が書いた行を、もう片方が読めて直せることを確かめる。
- 本番の DB に流す SQL (8.2) は、照合のたびに照合用の DB で使う。スキーマと合わなくなると照合が止まる。`--write-schema` で作り直す。
- 量: `volume` の suite は、使い続けると増える表を 1,100 行以上にして、一覧・計画・書き込み・WebSocket を比べる。
- 経路の網羅: `node scripts/cpp-parity/routes.mjs --missing`。
- suite は `cpp/parity/<area>*.mjs`。判定の部品を使う経路の suite は submodule 側の `cpp/parity` に置き、道具は両方を読む。書き方は `cpp/parity/README.md`。
- 照合のあいだに C++ 版が Augur の契約の違反を記録したら、失敗にする。
- UUID は出た順の番号に、実行中の時刻は `<now>` に置き換わる。毎回変わる値は `volatile` で有無だけの比較にする。
- 両方が 500 番台を返した要求は、応答が同じでも失敗に数える。Node がそう答えるのが正しいと確かめた step だけ `fails: "理由"` を付ける。
- 時刻を扱う経路は `ACTIO_PARITY_TZ=Asia/Tokyo` でも流す。
- Cernere の名前とプロフィールの取得は WebSocket で、照合の `mocks` では代役を立てられない。access のテストが専用の代役で確かめている。

### 7.3 決めた違い

応答を Node と変える所は、勝手に増やさない。次の 5 種類は、該当する step に `differs: "Z1: ..."` を付けてよい。いま付いているのは 54 step (Z1 が 50、Z3 が 4)。

| 記号 | 内容 |
|---|---|
| Z1 | 400 (LLM の応答の検査では 503) の文言が zod と同じでない。status は同じ |
| Z2 | Node が 500 や型の読み替えで扱う入力を 400 で拒否する (NUL を含む文字列、型の違う値など) |
| Z3 | Node が PostgreSQL で 500 になる表 (`issue_links`、`comments`、`custom_field_values`) を C++ は扱える |
| Z4 | DB の時間切れ・切断に 503 `Database unavailable` |
| Z5 | 来た `X-Request-Id` を応答に返さない。応答には Portus の作った値が付く。ハンドラには元の値が届く。Portus の変更待ち (9 章) |

Z のほかに、使う人や運用に影響のある違い。詳しくは各 `NOTES.md`。

| area | Node との違い |
|---|---|
| 05、03 | 期限の `Dec 31, 2026` のような書き方は 400 `Invalid deadline`。数字で書く形だけを読む。読める形は Node と同じ時刻 |
| 05 | `PUT /api/tasks/:id` は持ち主だけ。トークンの利用者は 401 (N2 まで) |
| 05 | Cc・Memoria への送信は、3xx を「届かない」として扱う |
| 05 | Cc の変更列への送信は 1 本のスレッドで順に送る。待ちが 256 件に達すると、警告を残して捨てる |
| 08 | チャットの受付で、元の投稿を読む途中に停止すると、Node は断りの返信を積む。C++ は積まずに、次の起動で読み直す |
| 08 | 記録 1 件は 1 MiB まで (スレッドの全文でおよそ 35 万字)。超えると 503 か処理の失敗 |
| 08 | 本文が上限を超えた要求は、503 を返したあと本文を読まずに接続を閉じる |
| 01 | ローカルモードで知らない Host は、403 ではなく 421 |
| 01 | Cernere への接続に失敗した直後の 5 秒は、同じ失敗を返す。利用者情報のキャッシュはプロセス内 (N10) |
| 01、04 | WebSocket のコマンドは、同じ接続の同じコマンドを受けた順に 1 つずつ動かす。長いコマンドが 3 つ以上重なると、あとのものは待つ |
| 02 | 1 MiB を超える本文は 413 (Node は上限なし)。`Transfer-Encoding: chunked` は 411 |
| 02 | `/api/ready`・`/api/health` の `redis_status` は常に `not_configured`。`last_connection_drop` は出さない |
| 02 | モジュールの有効・無効は毎回 DB を読む。`/api/settings` と `/api/user-prefs` の PUT は 1 つのトランザクション |
| 02 | 500 の `message`、DB のエラーの `detail` などの文は、実装ごとに違う (production では `message` は付かない) |
| 03 | 一覧の並び順を、作成 (所属) の時刻と id の順に固定する。Node は並びを決めていない一覧が多い |
| 03 | 同時の参加・招待がぶつかると 409 (Node は 500 になりうる) |
| 04 | GitHub・Notion が別のホストへ転送すると、従わずに失敗にする。同じホストの中の転送は従う |
| 04 | プロジェクトの削除は終わるまでロックを持つ。重なった同期・削除は 409、消えたあとは 404 |
| 04 | LLM マージ中に利用者が接続を切っても、最後まで続ける |
| 土台 | 外部を待つ要求が上限 (合わせて 48 件、1 つのサービスに 32 件) を超えると 503。Node に上限は無い |
| 06 | Praeforma の応答は 16 MiB、入れ子 512 段まで。超えると 502 |
| 07 | 遮断照会は応答の本文を最後まで読む。5 秒以内に終わらなければ「確認不能」 |
| 07 | Concordia が別の宛先へ転送すると、従わずに失敗にする |
| 07 | フェーズの判断の時刻は、要求を受けた時ではなく、ロックを取った時のもの |

これ以外の違いを見つけたら、`differs` を付けずに `NOTES.md` に「Node の応答、C++ の応答、理由」を書く。

## 8. PR の流れと切り替え前の条件

### 8.1 PR

- area の PR は `feat/cpp-backend` に向ける。この移行は、K.M. の 12/22 の指示で GitHub の PR を使う (CLAUDE.md の Revisor の local PR の例外)。
- PR に書くこと: 扱った経路、CTest の結果、照合の結果 (差の数と決めた違いの数)、`routes.mjs --missing` で消えた行、`NOTES.md` の未決事項。
- 確認の通った PR は、まとめ役 (Claude) が `feat/cpp-backend` に入れる。
- `main` へのマージ (PR #151) は K.M.。
- GitHub の CI は C++ をビルドしない。C++ の確認は `scripts/cpp-cloud.sh` と照合で行い、結果を PR に書く。
- PR #151 の CI は落ちる。Actions が非公開の submodule を取得できないためで、`main` も同じ。

### 8.2 切り替え前の条件

切り替えは K.M. が声をかけるまでしない。そのときに確かめること。

残っている実装と確認。

- 2.3 の 1 が入り、判定の部品を含む標準のビルドで、CTest と全 suite の照合をもう一度通す。
- 決めた違い (7.3) と写した動作 (2.2) を K.M. が見ている。
- Windows (VS 2026、MSVC) でビルドと CTest が通る。Revisor の審査を通す。未確認。
- 本物の Cernere・GitHub・Notion・Concordia・Discord・Slack・LLM との通信。どれも代役だけで確かめた。未確認。
- Augur の契約を、本物の利用で観測する。照合の代役と使い捨ての DB では違反 0。

定期処理。

- Node と C++ の定期処理を同時に動かさない。同じ通知が 2 回届き、同じ LLM マージが 2 回走る。`ACTIO_BACKGROUND_JOBS=1` を C++ に入れるのと同時に、Node を止める。
- PM の同期ロックはプロセス内。同期を走らせるのは 1 プロセスだけ。`ACTIO_PM_NODE_PORT` を外すと C++ が同期する (N7)。

設定と接続。

- Portus の WebSocket クライアントは `wss://` に対応していない。`CERNERE_URL` が `https://` だと、名前とプロフィールの取得が動かない (名前は代役、プロフィールは 502)。Discord からのスプリントの判断も、`ACTIO_SPRINT_CC_ADMINS` に載っている人のほかは本人を照合できず、拒否で確定する。`http://` のループバックなら関係しない。Portus の変更待ち (9 章)。
- `ACTIO_CLOUDFLARE_ENABLED`、`ACTIO_CF_ACCESS_TEAM_DOMAIN`、`ACTIO_CF_PUBLIC_ORIGIN` を C++ 版にも同じ値で渡し、本物の Access で確かめる。テスト用の鍵でしか確かめていない。
- Discord のコマンド (`/api/chat/commands/discord/...`) は、Cloudflare Access の既定の設定では 403 になる可能性がある。Concordia が受けて中継するなら別。
- AWS SSM から secret を読む方法は移していない。使っているなら起動時に止まる。
- 応答の `X-Request-Id` は、来た値を返さない (Z5)。
- 設定の読み方 (暗号化 config、secret-agent) が本番の起動経路で動くこと。`DATABASE_URL` の出どころは未確認。
- 待受は常に 127.0.0.1。外からは `actio-web` かトンネルを通す。`actio-web` の中継先を C++ に向けて、ログイン・購読・一覧の最終ページ・更新を実経路で確かめる。

DB。

- C++ はスキーマを作らない。本番の DB に、C++ 版が使う 55 の表がそろっているかは未確認。次の順で確かめる。
  1. Node 版をいまの版で 1 度起動し、起動時 migration を終わらせる。
  2. `psql "$DATABASE_URL" -f cpp/sql/check_schema.sql` を流す。読むだけの SQL で、足りない表・列・一意の索引、型の違い、C++ 版が知らない必須の列を 1 行ずつ返す。0 行なら足りている。
  3. `psql "$DATABASE_URL" -f cpp/sql/check_rows.sql` を流す。これも読むだけの SQL で、1 件で 1 MB を超えるタスクを返す。C++ 版はこの大きさのタスクを読めず、バックログかスプリントにあると、そのチームの計画の画面が開けない。出たら、切り替える前に Node 版で本文を短くするか分ける。C++ 版では作れないので、見るのは切り替え前だけでよい。
  4. 「表が無い」と出たら、バックアップを取ってから `cpp/sql/node_undeclared.sql` (Node の起動時 migration が作らない 8 表) と `cpp/sql/issue_extensions.sql` (3 表) を流す。どちらも `IF NOT EXISTS` で、ある表は変えない。
  5. もう一度 2 を流し、0 行になることを確かめる。ほかの種類の行が出たら、手で直さずに中身を見て決める。
- 切り戻し: 旧 catalog と配布物で Node に戻せること。C++ が書いた行を Node が読めることは、入れ替えの照合で確かめた (7.2)。

移していない起動時処理。

- 初回設定画面 (N5)、Cernere へのスキーマ同期と peer adapter (N6)、Vestigium への出力、`FRONTEND_URL` の必須確認。要るかどうかを決める。

切り替えのあと。

- トークンの利用者 (Cernere のログイン) を、早い時期に移した経路に通す (N2)。`ACTIO_TUNNEL_AUTH=cernere` や公開モードで人に使わせる前に要る。

## 9. 土台の状態

起動 (`cpp/src/main.cpp`)。

1. `platform::installSettings` で設定の全層を組み立てる (4.5)。
2. area を名前順に登録する。CMake が `cpp/areas/*/register.cpp` を見つけて組み込む。
3. 登録のあとに `DATABASE_URL` を読んで DB のプールを開く。
4. HTTP は 127.0.0.1 で待ち受ける。ハンドラのスレッドは 64 本。ほかのサービスを待つ要求は、合わせて 48 件、1 つのサービスに 32 件まで (`limitOutbound`。共通の `fetch` を差し替えるので、スレッドを作る前に掛ける)。超えた分は送らずに 503 で混雑を知らせ (`OutboundBusy`)、そのサービスの失敗としては記録しない。残りのスレッドが空くので、遅いサービスが 1 つあっても、ほかの要求はすぐ返る。読み取りを待つ画面が閉じられたら、0.2 秒以内に待ちをやめて枠を空ける。WebSocket のコマンドは短いもの 4 本、長いもの 2 本。定期処理は `ACTIO_BACKGROUND_JOBS=1` のときだけ、処理ごとに 1 本。
5. 停止の合図で `Services::stop` を呼ぶ。外部への要求を打ち切り、定期処理を新しく始めない。HTTP は新しい接続を受けず、処理中の要求に応答を返し終えてから閉じる (上限 5 秒)。サーバーと定期処理が止まったあと、`Services::finish` が応答後の仕事を待つ。

判定の部品 (lib/terpsichore)。

- 非公開の submodule で、取得できない環境がある。`lib/terpsichore/cpp/CMakeLists.txt` があれば link し、無ければ、それを使う経路を外してビルドする (`ACTIO_HAS_TERPSICHORE`)。
- 別の場所の部品で試すときは `ACTIO_TERPSICHORE_DIR` にそのパスを入れて、`scripts/cpp-cloud.sh` と `scripts/cpp-parity/run.mjs` を流す。
- 部品は Actio のヘッダを使わない。DB・HTTP・権限の確認は area の側に置く。判定の中身はこのリポジトリに書かない。
- いまの submodule の参照先には `cpp/` が無いので、標準のビルドは部品なしになる (2.3)。参照先は、Terpsichore の `main` に入ったコミットにだけ進める。

middleware の order (小さいほど外側)。Node の `src/app.ts` の順。

| order | 中身 | area |
|---:|---|---|
| 100 | request id (`X-Request-Id`) | platform |
| 200 | access log | platform |
| 250 | ローカルモードの境界。通さない要求はここで 403 | access |
| 300 | CORS | platform |
| 400 | セキュリティヘッダー | platform |
| 500 | スクラムマスターの境界 | sprint |
| 600 | `acting-for` の記録 | platform |

middleware は一致した経路にだけ掛かる。境界は、Access の証明を確かめた要求に印を付け、`Services` を知らない経路 (`concordia_routes.cpp`) は `isLocalOwnerRequest` でその印を見る。公開モード (`ACTIO_LOCAL_MODE=0`) では `allowed_hosts` を空にし、Node と同じくどの Host も受ける。

土台に残っていること。

1. Portus の変更待ちのもの。[Portus の PR 9 番](https://github.com/LUDIARS/Portus/pull/9) に出してある。`main` へのマージは K.M. が行う。入ったら `scripts/cpp-cloud.sh` の `portus_rev` を進め、用意してある Actio 側の変更を入れて、全部を流し直す。
   - `wss://` に繋ぐ (8.2)。証明書と接続先の名前を検証する。
   - 来た `X-Request-Id` を応答とログに使う (Z5)。
   - DB を再起動したあと、切れた待機中の接続を貸し出さない。いまは、残っていた接続の数だけ 503 を返す。
   - 状態コードだけを使う要求で、応答の本文が途中で切れても成否を正しく扱う。いまは、200 を受け取ったあとに切れた通知を次の回にもう一度送る。
   - 想定外の Host への HEAD に、本文を付けずに 421 を返す。
2. Hono との既定の違いのうち、標準でないメソッドの未登録経路は、境界の 403 より先に 404 になる。

## 10. 決まったことと、K.M. に決めてもらう点

### 決まったこと

- **判定ロジックの置き場所 (B1)。** C++ も Terpsichore リポジトリに置く。Actio は submodule から取り込む。公開範囲は今と変わらない。C++ は Terpsichore の PR に出し、その `main` へのマージは K.M. が行う。
- **トークンの利用者 (N2)。** 本番に Cernere でログインする利用者はいない。早い時期に移した経路をトークンの利用者に開くのは、切り替えのあとに回す。Cloudflare Access の持ち主は全経路を使える (#173)。
- **PR とマージ。** GitHub の PR を使う。確認の通った PR はまとめ役が `feat/cpp-backend` に入れる。`main` へのマージは K.M.。
- **Augur の契約の注入 (N8)。** クラウドで行った。使う npm のパッケージは `web-tree-sitter` と `tree-sitter-wasms` (7.1)。
- **Portus の変更。** Portus の PR に出す。その `main` へのマージは K.M. が行う。
- **切り替え。** 本番の切り替えは K.M. が声をかけるまでしない。

### 決めてもらう点

次の点は、仮の扱いで実装した。変えるなら、切り替えの前に決める。

**N1. Node の不具合に見える動作を写すか直すか。** 仮: そのまま写した (2.2)。直す所は各 `NOTES.md` に 1 か所ずつ書いてある。

**N3. モジュール SDK (動的な install、uninstall、example)。** C++ は npm パッケージを読み込めない。仮: 一覧・有効無効・example だけ持ち、`install-package` は Node の「読み込み失敗」と同じ 500 を返す。別の案は、経路ごと廃止する (frontend の変更が要る)。

**N4. DB 閲覧と `/api/settings/export` の値の表現。** 仮: 型ごとに Node と同じ表現へ変換した。整数・bigint・実数・numeric・真偽・json・jsonb・日時・uuid は Node と一致。配列と bytea は PostgreSQL の文字列のまま (いまのスキーマには無い)。

**N5. 初回設定画面 (`src/setup/`)。** 仮: 移していない。DB 接続先が無いときは起動エラーにし、設定は Excubitor と暗号化 config で行う。

**N6. Cernere へのスキーマ同期と peer service adapter。** どちらも起動時に 1 回動く連携。仮: 移していない。切り替え前に、要るかどうかを確かめて決める。adapter のパッケージの中身は未確認。

**N7. PM の同期を C++ に切り替える時期。** 仮: C++ の実装を入れ、`ACTIO_PM_NODE_PORT` があるうちは Node へ中継する。外すと C++ が同期する。

**N9. `actio-web` (Node の静的配信と中継)。** 仮: 範囲に入れていない。

**N10. セッションと利用者情報のキャッシュ。** 仮: C++ はプロセス内に持ち、Redis を使わない。TTL は Node と同じ 1 時間。併走中は Node とキャッシュを共有しない。

**N11. AWS SSM からの secret の読み取り。** 移していない。catalog の指定は `env`。本番で使っていなければ、このままにする。

**N12. 来た `X-Request-Id` を応答に返すか。** Portus の PR に出した (9 章)。入るまでは返さない (Z5)。
