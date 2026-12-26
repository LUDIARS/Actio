# Actio バックエンドの C++ 移行

> **2026-12-23 の追記:** Node 版と TypeScript は [消した](node-removal.md)。この文書は移行の記録で、`src/`、`modules/`、`tests/`、`frontend/`、`scripts/cpp-parity/`、`cpp/parity/`、`ACTIO_PM_NODE_PORT` と書いた所は、もう無い。いまの構成は [README](../../README.md) と [`cpp/areas/README.md`](../../cpp/areas/README.md) を見る。

要件 ID `AT-PORTUS-BACKEND`。対象タスク `actio:7df004b5-cdcb-43a6-8682-7c4074e63a77`。

## 移行単位

現行の公開契約は `src/app.ts` のマウント表、各モジュールのルート、`src/ws/` のコマンドで定める。Cc の呼び出しと `frontend/` は同じ URL を使い続ける。各段階は独立した local PR とし、実運用の切り替えは最後にまとめる。

| 順序 | 変更 | 対応する回帰確認 |
|---|---|---|
| 1 | CMake 4.2 以上、VS 2026 x64、C++23 の実行ファイルと liveness を追加 | DB が使えない時も 200。service、version、UTC timestamp、status を検査 |
| 2 | 認証境界、PostgreSQL 接続、auth/me、projects/cc、teams | loopback と公開経路、Cloudflare Access、既存セッション、チーム所属の成否ごとにステータスと JSON を照合 |
| 3 | GET /api/tasks と詳細取得。権限フィルタを SQL に適用してからページを切る | 両 sort で同時刻・期限なし・最終ページ・壊れたカーソル、他チームの不可視タスクを確認 |
| 4 | 作成・更新、スプリント、計画、監査・通知 | 同一入力を隔離した同一初期状態の DB で実行し、応答、更新行、監査、イベントを照合 |
| 5 | 残りの API、予定・カレンダー、プラグイン、管理・設定、WebSocket | マウント表と利用側の method/path を突合。認可エラー、予定操作、購読、再接続、配信対象を含める |
| 6 | Excubitor の backend command と runtime を更新し、親セッションが反映 | Cc の登録・更新・全ページ取得とフロントのログイン・購読を実経路で確認 |

いまの移行状況、経路の一覧、共通部品、切り替え前の条件は [設計と現状](portus-migration-design.md) を正とする。以下の本文と段階 5 の表は 2026-12-22 より前の記録で、「未移行」「Node を使用する」「Node 側に残る」と書いた所の多くは、その後 C++ に移した。

## 実装境界

Portus の `HttpServer`、`RouteDef`、`Reply` を使う。大きな応答も所有権のある本文として返し、送信完了と書き込みタイムアウトの管理を Portus に任せる。外部入力は Lorica の byte_view で境界を表現し、checked_size と input_budget で長さと累積量を検査してから変換する。Actio のターゲットは find_package(Lorica CONFIG REQUIRED) と lorica_harden_target を使用する。契約述語は C++23 で記述する。

DB アクセスには libpq のパラメーター付きクエリを使う。接続と結果は RAII で解放し、トランザクションの開始から終了まで同じ接続を占有する。接続数上限 10、接続タイムアウト 10 秒、statement_timeout 7 秒は現行の postgresOptions に合わせる。資格情報は現行の Excubitor 注入経路から読み、欠落時は readiness を失敗させる。接続文字列を診断に含めない。スキーマとデータを共用し、切り戻し期間は旧版が読める形式で書く。

接続層の先行 PR は `actio:1b8e85b2-0b76-45d5-bf67-2597f0d0e73e` に対応する。DB を必要とするワーカーは `makeInjectedPostgresPool()` に、既存の起動処理で解決済みの `DATABASE_URL` をプロセス環境から渡す。接続はワーカーが `acquire` した時に作り、取得待ちと接続処理で同じ単調時計の期限を使う。TCP keepalive を 15 秒に設定し、待機中の接続は 30 秒を超えると次回取得時に廃棄する。libpq 内の名前解決が期限を超えても呼び出し側には期限時点で失敗を返し、名前解決が終わるまで接続枠を保持する。

結果は一行ずつ Portus の `DbResult` に渡し、SQL NULL と空文字を区別する。サーバーが応答を完了した SQL エラーは同じ接続でロールバックできる。通信断、クライアント側の期限切れ、応答の上限超過は接続を破棄する。コミットの応答を受け取れなかった場合は対象 ID で結果を確認する。HTTP の readiness と各 API への配線は後続 PR で行う。

### 接続層は Portus にある

PostgreSQL の接続層 (libpq の送受信、行のコピー、接続、プール、トランザクション補助) は Portus の任意ターゲット `portus::postgres` に移した (Aedilis の C++ 移行の段階 0。仕様は Portus の `spec/feature/postgres.md`)。Actio と Aedilis が同じ実装を使う。Actio に残すのは Actio 固有の部分だけとする。

| Actio に残すもの | 中身 |
|---|---|
| `cpp/src/db/postgres_policy.{hpp,cpp}` | `actio::db::PostgresPolicy` は `portus::PostgresPolicy` の別名。`postgresPolicy()` は `{10, 10s, 7000ms, 15s, 30s, 10s, ""}` を返す。接続上限 10、取得上限 10 秒、文の上限 7 秒、keepalive 15 秒、遊休 30 秒は従来どおり。1 本の接続の上限は取得上限と同じ 10 秒、`application_name` は送らない (どちらも移す前と同じ動作)。契約 C-29 の述語と値は変えない |
| `cpp/src/db/postgres_pool_factory.cpp` | `makePostgresPool(url)` は Actio の方針で `portus::PostgresPool` を作る。URL の検査 (`postgres://`・`postgresql://`、16 KiB 以下、NUL なし) と `std::invalid_argument` は Portus が行う。`makeInjectedPostgresPool()` は `DATABASE_URL` を読む (Portus は環境変数を読まない) |
| `cpp/src/db/task_write_lock.hpp` | タスク表の書き込みロック `lockTaskWrites` |

- 書き込みのトランザクションは `portus::run_postgres_transaction` (advisory lock なし) で、`BEGIN` → 処理 → `COMMIT` の順に送り、失敗したら `ROLLBACK` を試みてから元の例外を投げる。旧 `inWriteTransaction` との違いは 1 点だけで、`BEGIN` が `std::logic_error` 以外で失敗したときも `ROLLBACK` を試みる。その失敗は捨て、元の例外を投げる
- 移したことで変わる動作。接続の試行のスレッドは detach せず、プールが join する。プールの破棄は走っている接続の試行の終了を待つ (libpq 内の名前解決には期限が効かないため、その分だけ待つことがある)。SQLSTATE 付きの拒否は `std::runtime_error` から派生した `portus::DbRejected` になり、文言 `PostgreSQL statement rejected` は変わらない。不正な URL を拒否する文言は Portus のもの (`PostgreSQL connection URL must be a postgres:// or postgresql:// URI`) になる。どの文言にも接続文字列は含めない
- Augur の契約の実行時 `augur/contract_runtime.hpp` は Portus の公開ヘッダ (テンプレートの版 3) を読み、Actio の写しは消した。消す前の写しとバイト単位で同じなので API も観測の動作も変わらない。Actio の `augur.contracts.json` には `runtimeFile` が無いので、`augur contracts runtime sync` が写しを作り直すことはない。Actio と Portus の翻訳単位はどれも C++23 なので、ヘッダの機能検査マクロによる定義の食い違い (ODR) は起きない
- `actio_concordia_http` はトランザクション補助のために `portus::postgres` をリンクする。補助は `DbConnection` だけを通して SQL を送るので、偽の接続を使う回帰テストは libpq を呼ばない

段階 2 の直接接続候補は `actio:1b8e85b2-0b76-45d5-bf67-2597f0d0e73e` に対応する。候補の待受は IPv4 ループバックに限定し、`ACTIO_LOCAL_MODE=1` の時だけ直接接続を持ち主として扱う。接続元ソケット、Host、Origin、Fetch Metadata と転送を示すヘッダーを検査してから、共有 PostgreSQL に `actio-local` の FK アンカーを競合安全に作る。DB 接続は許可された最初の要求まで遅延し、同じ単調時計の期限を取得・問い合わせに渡す。候補は `GET /api/auth/me` で `localMode: true` と `access: "loopback"` を返し、`GET /api/teams` では全チームの `leader`、`GET /api/projects/cc` では有効なプロジェクトの一覧を返す。

Cloudflare Access と Cernere のトークン処理は、area `access` (`cpp/areas/access/`) に入った。この段階で移した経路は持ち主 (直接の接続と Cloudflare Access) だけを通し、トークンの利用者を通すのは切り替えのあとにする。候補の回帰確認 `actio_concordia_http_boundary` は接続を開始せず、持ち主判定、DB 取得前の拒否、DB 障害後の再試行、チームとプロジェクトの応答を検査する。

タスク一覧の契約は [一覧 API](task-list-api.md) に従う。旧版の nextCursor を新版が引き継げることと、その逆を確認する。limit=500 の約 640 KB の固定データで、通常の読み手と小分けに読む読み手の両方について、受信完了、本文のバイト数、末尾のタスク、次ページを検査する。HTTP 200 の記録だけでは完了の証跡にならない。

段階 3 の直接接続候補は `actio:1b8e85b2-0b76-45d5-bf67-2597f0d0e73e` に対応する。認証済みのローカル持ち主には `GET /api/tasks` と `GET /api/tasks/:id` を提供する。一覧は PostgreSQL の絞り込みと順序で最大 limit + 1 行を取得し、Portus のキーセット部品でページ化する。nextCursor は Node 版と共通の v1 JSON の base64url 表現とし、同じ並び順で引き継ぐ。チーム指定時は `team_refs` の存在を確認し、該当チームのタスクだけを取得する。

`view=current_sprint` は進行中スプリントの項目と未割付の未完了バックログを全文付きで返す。PostgreSQL 接続層の応答上限は一クエリ 1,024 行・16 MiB で、上限超過はエラーとして扱う。候補の `actio_task_read_boundary` は DB に接続せず、3 種類の旧版カーソル、一覧と詳細の投影、認証、スプリント表示、期限切れ応答を検査する。

回帰確認 `actio:30fd5033-c60c-41f2-9add-0695acbd3255`（不具合票 `actio:724ca4cc-d580-4786-96a7-64764e52bc62`）では、各ソートの順位と同順位の並べ方を SQL の `ORDER BY` で検証する。優先度順の次ページを取得した直後に `include=description` を指定して `sort` を省略した場合も、`updated_at DESC, id DESC` の既定順となる。

段階 4 の直接接続候補は `actio:1b8e85b2-0b76-45d5-bf67-2597f0d0e73e` に対応する。`POST /api/tasks` は `{task}` を 201 で返し、閲覧可能な同一 `source/source_ref` の再送は同じタスクを 200 で返す。`PATCH /api/tasks/:id` は持ち主が所有または担当するタスクを行ロック下で更新し、明示 null と省略を区別する。依存関係の更新はチームのクリティカルパスを再計算し、割当・完了・優先度・作業者の変更は既存の通知送信箱に積む。計算と通知は確定済みの更新に付随する処理とする。期限は ISO 日付または日時を受け付け、候補の PostgreSQL 17 で検証して UTC 表記へそろえる。

`POST /api/teams/:teamId/planning/sprints` と `PATCH /api/teams/:teamId/planning/sprints/:id` は `team_refs` にあるチームに対して `{sprint}` を返す。既存のチーム単位の計画ロックを使い、期間の重複、版の競合、計画外からの直接開始・終了、別チームのタスク割当を拒否する。計画変更、割当と監査行は同一トランザクションで確定する。`actio_task_write_boundary` は DB を差し替え、再送、権限、更新応答、通知、版競合と監査のロールバックを確認する。

段階 4 の受け入れ確認では、この回帰テストと既存の死活、PostgreSQL ポリシー、認証、ページ読みテストを審査環境で実行し、C-28〜C-36 の観測を集計する。隔離 PostgreSQL 上での Node 版との応答・更新行・通知の比較は切り替え前に行う。

Portus `a3cf046` の `HttpServerOptions::websocket_upgrade` により、HTTP と `/ws` の Upgrade を同一ポートで受ける。直接接続候補の認証・購読・配信は [WebSocket 移行仕様](portus-websocket.md) を参照。

## 段階 5 のルート突合

対象は `actio:1b8e85b2-0b76-45d5-bf67-2597f0d0e73e`。Node の `src/app.ts`、マウント先と `src/ws/commands/` を C++ の `cpp/src/main.cpp`、`cpp/src/http/concordia_routes.cpp` と照合した。利用側は Concordia の `src/taskflow/actio-*.ts`、`src/developer-tools/critical-path.ts`、`src/bounty/actio-adapter.ts`、Actio の `frontend/src/lib/api.ts` と計画画面などの個別 API クライアント。actio-web の `src/web-server/{server,proxy}.ts` は `/api`、`/ws`、`/.well-known` を同一の backend に渡す。

Cc のタスク一覧・詳細・作成・更新、`GET /api/teams`、`GET /api/projects/cc` は段階 2〜4 で直接接続候補に実装済み。計画画面が使う `GET /api/tasks?view=current_sprint`、`POST /api/teams/:teamId/planning/sprints`、`PATCH /api/teams/:teamId/planning/sprints/:id` も実装済み。公開・認証付きの経路は別途互換確認が必要。

表のパスは各欄の接頭辞からの相対パス。括弧内は同じ接頭辞のパス末尾を列挙する。

| 領域・接頭辞 | Node の method / path | 呼び出し元と移行状況 |
|---|---|---|
| チームの依存分析 `/api/teams` | GET `/:teamId/critical-path` | Cc のタスク依存参照と開発ツール。今回、直接接続候補に追加 |
| タスク基本操作 `/api/tasks` | GET `/plugins`、`/categories`、`/notifications`。POST `/categories`。DELETE `/categories/:name`、`/:id`。PATCH `/:id/lane` | フロントのタスク画面・カテゴリ管理・計画操作、通知管理。削除、カテゴリ、レーン変更は直接接続候補に移行済み。プラグイン・通知管理は未移行 |
| チーム情報 `/api/teams` | GET `/memberships/:userId`、`/:teamId/{members,settings,projects}`。PUT・DELETE `/:teamId/members/:userId`。PATCH `/:teamId/settings` | フロントのチーム管理・計画。直接接続候補に移行済み |
| AI メンバー `/api/teams` | PUT・DELETE `/:teamId/ai-members/:callName`。GET `/:teamId/members` の `kind`・`callName`。責任者が AI メンバーのタスクの作業者そろえ、AI メンバーを判断者にしない判定、AI 責任者あて通知の `skipped` 記録 | フロントの計画 (チーム設定・担当者選択)。`actio:79b00c78-e45e-4aaf-b251-7b9b9138796d` で Node に追加。未移行 (切り替え前に直接接続候補へ同じ判定を足す。候補の `PUT /:teamId/members/:userId` は `ai:` で始まる id を拒否していない) |
| Cc プロジェクト `/api/projects` | GET `/cc/:code/sprints` | Cc プロジェクトに紐づくスプリントの参照。未移行 |
| スプリント移管 `/api/teams/planning/sprint-transfers` | POST | 管理者とローカルモードの持ち主の運用経路。未移行 |
| 計画 `/api/teams/:teamId/planning` | GET 接頭辞直下、`/sprints/:id/history`。POST `/groups`。DELETE `/groups/:id`。PUT `/order` | フロントのスプリント計画・バックログ。履歴、グループ解除、並び替えは直接接続候補に移行済み。計画の一覧取得とグループ作成も移行済み |
| 仕様照会 `/api/teams/:teamId/planning/praeforma/projects` | GET 接頭辞直下、`/:pid/specs`、`/:pid/specs/:sid`、`/:pid/implementation`、`/:pid/implementation/service`。POST `/:pid/specs/:sid/backlog`、`/:pid/implementation/:kind/:id` | フロントの計画・仕様取り込みとサービス連携。未移行 |
| スプリント判定 `/api/teams/:teamId/planning` | GET `/sprints/:id/phase`、`/autonomous-sprint`、`/autonomous-sprint/dots`。PUT `/sprints/:id/phase/context`。POST `/sprints/:id/phase/decisions`、`/autonomous-sprint`、`/autonomous-sprint/:sprintId/{pause,reconcile,release}`、`/autonomous-sprint/dots/{control,claims}` | フロントの計画と Dots の実行制御。未移行 |
| スクラムマスター `/api/teams/:teamId/planning` | GET・PUT・DELETE `/scrum-master`。`X-Actio-Scrum-Master` を付けた `/sprints/:id/phase`、`/phase/context`、`/phase/decisions` と、同ヘッダー付き要求の書き込みを `/api/*` 全体で制限する middleware | フロントの計画と Terpsichore スキル ([仕様](scrum-master.md))。未移行 |
| Terpsichore `/api/teams/:teamId/planning/terpsichore` | GET・PUT `/plan`。POST `/assess`、`/advice`。GET・POST `/execution`。GET `/execution/{templates,preview,:id/manifest}` | フロントの計画と Cc への実行委託。未移行 |
| チャット `/api/teams`・`/api/chat/commands` | POST `/api/teams/chat/{local-team,local-project}`。 `/api/teams/:teamId/chat` 配下で GET `/{state,logs/:channel}`、PUT `/{connection,destination,discussion/:channel}`、POST `/{commands,intakes/:id/confirm,outbox/:id/retry}`。POST `/api/chat/commands/{access,discord/:team/interactions}` | フロントのチャット計画と外部コマンド。未移行 |
| PM `/api/pm` | GET・POST `/projects`。GET・PUT・DELETE `/projects/:id`。POST `/projects/:id/sync`、`/projects/:id/reminders/test`。GET `/projects/:id/{sync/status,tasks,conflicts,analytics/progress,analytics/critical-path,analytics/decomposition,analytics/gompertz,analytics/report}`。GET・PUT `/projects/:id/reminders`、`/tasks/:taskId`。GET `/tasks/:taskId/{history,validation,related-commits,test-coverage}`。POST `/tasks/:taskId/validate`、`/conflicts/:conflictId/{resolve,auto-merge}` | 直接接続候補の範囲と残件は下記の PM HTTP 移行を参照。同期実行・状態照会・削除は候補から Node に委譲 |
| 課題の共通基盤 | GET `/api/{links,comments}/:type/:id`。POST `/api/{links,comments}`。DELETE `/api/{links,comments}/:id`。PATCH `/api/comments/:id`。GET `/api/custom-fields/{definitions,:type/:id}`。PUT・DELETE `/api/custom-fields/:moduleId/:fieldId/:type/:id`。GET・HEAD `/api/public/issues` | 拡張 API は直接接続の持ち主向けに移行。公開イシューは [公開仕様](public-issues.md) の匿名経路を追加 |
| 認証とプロフィール | GET `/api/auth/{login-url,ws-token,users,users/list}`。POST `/api/auth/{exchange,logout}`。PUT `/api/auth/users/:id/role`。GET・PUT `/api/profile/me`。GET `/api/profile/{users/:id,me/roles,groups/:groupId/roles}`。PUT `/api/profile/me/roles/:groupId` | フロントの公開・ユーザー経路。トークンと個人情報は Cernere で扱う。未移行 |
| 管理・設定 | GET・PUT `/api/settings`、GET `/api/settings/export`。GET・PUT `/api/user-prefs`、GET・DELETE `/api/user-prefs/:key`。GET `/api/secrets/{status,keys,value/:key}`、POST `/api/secrets/refresh`、PUT・DELETE `/api/secrets/:key`。GET `/api/admin/{activity-logs,db/tables,db/tables/:tableName,modules,modules/manifests}`、POST `/api/admin/modules/:id/{enable,disable,uninstall}` | フロントの管理と SDK 管理。未移行 |
| グループ `/api/groups` | GET `/my`、`/:id`、`/users/search`。POST 接頭辞直下、`/:id/{join,leave,invite}`。PUT `/:id/members/:memberId/role`。GET・PUT `/:id/modules` | フロントのグループ画面。タスクで使う共通基盤として未移行 |
| 通知 `/api/m5`・`/api/webhooks` | GET・POST `/webhooks`、PUT・DELETE `/webhooks/:id`、POST `/webhooks/:id/{test,rotate-secret}`、GET `/webhooks/:id/logs`。GET・PUT `/notifications/preferences`、GET `/notifications/history`、POST `/notifications/:id/read`、DELETE `/notifications/:id`。GET・POST `/templates`、GET・PUT・DELETE `/templates/:id`、POST `/templates/preview` と `/test-send` | フロントの通知管理が `/api/m5` を使用。既存通知送信箱への書き込みは段階 4。HTTP の管理経路は未移行 |
| 外部タスク API `/api/external` | GET `/docs`、GET・POST `/clients`、POST `/clients/:id/regenerate`、PUT・DELETE `/clients/:id`。GET・POST `/tasks`、GET・PUT `/tasks/:id` | フロントのクライアント管理、外部 API キー経路。未移行 |
| 共通入口 | GET `/`、`/api/ready`、`/api/health`、`/api/setup/status`、`/.well-known/corpus-service.json`、`/api/example/hello`、`/api/example/hello/me`。POST `/api/setup/local-config` | actio-web のプロキシ対象に corpus を含む。設定保存は初回設定専用の入口。ヘルスチェックは `/api/health/live` のみ移行済み |
| WebSocket | GET `/ws` Upgrade。受信 `pong` と `module_request` | 直接接続候補に持ち主の認証、購読、再接続とグループ予定の 4 コマンドを移行済み。公開接続の `GET /api/auth/ws-token`、PM、グループ管理、admin の各コマンドは Node を使用する |

### 課題拡張の移送

対象タスクは `actio:20dc6124-1265-4ebe-afad-9efb0689f116`。保存 API は既存の直接接続の持ち主判定を使う。リンクとコメントのタスク対象は存在を確認し、イベント ID は参照値として扱う。コメントの更新と削除は作成者に限る。新規作成が PostgreSQL に確定してから `comments.created` をプロセス内の購読先に非同期で通知する。購読先の例外と配信キューの上限超過はログへ記録する。

カスタム項目はプロセス内の `IssueFields::replace` でモジュール単位に定義を更新する。初期値は `ACTIO_ISSUE_CUSTOM_FIELDS` に `{ "<moduleId>": { "<fieldId>": {...} } }` の JSON として注入できる。値の PUT は定義と対象、必須条件、型、選択肢を検査し、同じモジュール・項目・対象の行を更新する。定義を解除しても保存済みの値は参照・削除できる。

SQLite にある `issue_links`、`comments`、`custom_field_values` は、Node.js 24 で `node cpp/migrate-issue-extensions.mjs <sqlite-backup>` を実行すると件数と入力形式を確認できる。取り込み時は PostgreSQL の `users` と参照先のタスクを先に準備し、接続先の `DATABASE_URL` を注入して `--apply` を付ける。移送元のスナップショットは読み取り専用で開く。スキーマと行を単一トランザクションで適用し、既存の主キーまたは一意キーに当たる行は PostgreSQL の値を保持して集計する。移送が失敗した場合はトランザクションを戻す。切り替え前にテーブル別の件数、既存扱いになった行、参照先を照合する。

回帰確認は `actio_issue_extensions_boundary` と `node --test cpp/tests/issue_extension_import_node.mjs` で行う。

### 予定・カレンダーの切り替え判断

2026-11-26 の方針に従い、稼働中の予定・カレンダー機能を Actio に残す。C++ 版で互換性を確認した後に段階 6 へ進む。

| 経路 | 観測結果 | 移行方針 |
|---|---|---|
| `/api/events`、`/api/calendar`、`/api/myplans`、`/api/smart-scheduler`、`/api/holidays`、`/api/voting`、`/api/m1`、`/api/m3`、`/api/integrations`、placement・school | Node のマウント表では予定・学校 SDK を解除済み。フロントに旧クライアントが残る | 解除済みの旧経路は削除予定。画面が使う予定機能は稼働中の C++ 移行対象と照合する |
| GET `/api/timetable` | Node の共通時間割 | C++ 候補へ移行済み |
| POST `/api/groups/:id/schedules`、GET・POST `/api/groups/:id/events`、PUT・DELETE `/api/groups/:id/events/:eventId` | Node のグループ画面が使う | C++ 候補へ移行済み。Node が書く活動ログ (`logActivity` のファイル) は未移行 |
| `/api/external` 配下で GET・POST `/calendar/events`、GET・PUT・DELETE `/calendar/events/:id`、GET・POST `/schedules/{plans,myplans}`、DELETE `/schedules/{plans,myplans}/:id`、GET `/reminders/reminders` | 外部 API キーの利用者が使う | C++ 候補へ移行済み。リマインダーの `/preferences`・`/notifications`・`/webhooks` は突合表の対象外で未移行 |
| group WS の `create_schedule,create_event,update_event,delete_event` | フロントのグループ画面が使う | 直接接続候補に移行済み。グループ権限と予定操作後の配信は [WebSocket 移行仕様](portus-websocket.md) を参照 |
| `/api/school/facility-booking`、`/api/reservations`、`/api/cocoiru` | フロントに旧経路が残り、Node のマウント表では解除済み | 旧経路は削除予定。施設予約は Aedilis が担当する |

チームのクリティカルパスは認可済みの直接接続について `taskIds`、`totalDays`、`cycles`、`tasks` を返す。既存の書き込み後の再計算と同じグラフ処理を使い、読み取りでは保存済みの派生値を更新しない。取得行数は既存の PostgreSQL 接続層の制限に従う。書き込み後の再計算は、チームの全タスクを行として返さずにロックし、未完了のバックログだけを同じ上限で読む（完了済みのタスクが溜まっても上限に当たらない）。回帰テストは依存鎖、余裕日数、所要日数の出典、循環と自己参照、空のチーム、未登録チーム、転送経路の拒否を検査する。

`DELETE /api/tasks/:id` は直接接続の持ち主が所有するタスクを行ロック下で削除し、スプリントに割り当て済みなら 409 を返す。確定後は既存のチーム再計算を使う。PM の直接接続では接続トークンを SQL の投影で除外し、`hasToken` を含む既存の応答を返す。PM のクリティカルパスはチーム計画と所要日数・リスク・応答形式が異なるため、PM の計算を移植する。時間割は DB 接続を使わず、曜日と時限を既存の形で返す。回帰テストは `actio_stage5_http_boundary`、観測契約は C-38〜C-41。

段階 5 の続き (`actio:1b8e85b2-0b76-45d5-bf67-2597f0d0e73e`) では、フロントのカテゴリ管理とレーン変更を移す。カテゴリ API は持ち主の未完了タスクのラベルと既存の `task.categories.registered` をまとめ、重複を除いた `{items}` を返す。新規登録の `name` は文字列とし、並び順には PostgreSQL の照合順序を使う。登録解除後も未完了タスクに付いたラベルは一覧に残る。レーン API はタスクの所有者または担当者でチームに所属する持ち主に限り、行ロック下でレーン、期限、所要日数を更新する。backlog から daily への変更では期限を解除し、スプリント割当中は 400 を返す。回帰テストは `actio_task_organization_boundary`、観測契約は C-42〜C-43。

段階 5 の続き (`actio:1b8e85b2-0b76-45d5-bf67-2597f0d0e73e`) で、チーム管理の経路を移す。直接接続の持ち主は、Node の管理者経路と同じくチームに所属しなくても所属一覧の取得とメンバーの登録・削除ができる。チームの権限を要する経路 (`members`、`settings`、`projects`) では、`team_refs` に無いチームに 403 を返す。メンバー登録は `leader` か `member` だけを受け付け、チームの存在確認と upsert を一つの文で行う。設定の変更は行ロック下で保存済みの値に重ね、未知のキーと範囲外の値を 400 で拒否する。保存済みの未知キーは除き、既定値で補った 16 項目を Node のスキーマと同じ順で返す。`issues` は項目ごとの `code`・`path`・`message` を返すが、zod と同じ文言ではない。`cc_settings` は変更しない。回帰テストは `actio_team_admin_boundary`、観測契約は C-44〜C-45。

子会社チーム同期、計画一覧、スプリント移管の移行条件は `actio:ccd996e5-d555-470a-99f5-b693fbb5f3e2` に対応する。
同期処理を移す場合は、子会社 ID を指定した独立取得、`cc_settings.subsidiary_id` の保存、既存ロール境界を維持する。
計画一覧を移す際は、秒表現の不正値を期限超過判定から除外して HTTP 200 で計画を返す。
タスク書き込み経路の互換条件には、整数の Unix 秒と有効な日時文字列を秒精度で保存し、ミリ秒の数値を 400 で拒否することを含める。
移管を直接接続へ移す際は、両チームの計画ロック、dry-run、移管監査と逆操作を維持する。
詳細は [チームタスク仕様 §8.2](team-task/spec.md#82-チーム同期-cc--actio)。

段階 5 の続き (`actio:1b8e85b2-0b76-45d5-bf67-2597f0d0e73e`) で、計画画面のスプリント履歴、バックロググループの解除、バックログの並び替えを移す。3 経路とも、スプリント、グループ、本文より先に `team_refs` を確認し、無いチームには 403 を返す。履歴は監査順に 6 個の文字列項目を返し、件数は接続層の上限 1,024 行に従う。解除と並び替えは Node と同じチーム単位の計画ロックを取る。並び替えはタスク表の書き込みロックの後にバックログ行をロックし、件数と一致数を SQL で照合する。指定 ID がバックログ全件と一致しない時は 409 を返し、並びを位置として一つの文で upsert する。入力の拒否は 400 だが、zod と同じ文言ではない。回帰テストは `actio_backlog_plan_boundary`、観測契約は C-46〜C-48。

計画の一覧取得とグループ作成 (`actio:7a37f860-e0ec-4cc2-bc4c-3a0bceb1cefe`) は `GET /api/teams/:teamId/planning` と `POST /api/teams/:teamId/planning/groups` で提供する。既存のローカル持ち主認可と `team_refs` の確認を通過してから処理する。一覧はバックログ、グループ、候補、影響を付けたスプリントを返す。各行の指紋は Node の列順・値・JSON 表記で算出する SHA-256 で、タスク時刻は PostgreSQL が返す文字列のまま入れる。応答の時刻は、タイムゾーンを持たないタスク時刻を Node と同じく UTC として epoch 秒に直す。プロセスの TZ には左右されない。期限が無効な行は期限超過判定から外す。

候補はタイトルに NFKC 正規化と小文字化を施し、Node と同じ語の順序と共通比率で最大 20 件を返す。Unicode 処理には Windows のシステム ICU、その他の環境では ICU の `uc`・`i18n` を使う。作成は重複のない 2〜200 件を受け、同じチームのバックログにある最新の指紋をチーム計画ロックとタスク行ロックの下で照合する。古い指紋や存在しないタスクは 409、プロジェクトの混在は 400 とする。グループと配置は同一のトランザクションで保存し、元の並び順を保って 201 と新規 ID を返す。回帰テストは `actio_planning_read_group_boundary`、観測契約は C-78〜C-80。

段階 5 の続き (`actio:1b8e85b2-0b76-45d5-bf67-2597f0d0e73e`) で、グループの個別予定 (`GET`・`POST /api/groups/:id/events`、`PUT`・`DELETE /api/groups/:id/events/:eventId`) と時間割予定の追加 (`POST /api/groups/:id/schedules`) を移す。Node と同じく、持ち主 (`actio-local`) が `group_members` に所属するグループだけを扱い、持ち主の特例は設けない。所属の確認 (403 `Not a member`) を予定の確認 (404 `Event not found`) と本文の検査 (400) より先に行う。作成時は Node の既定値 (`description`・`endDate` の空は NULL、`allDay` は false 以外を true、`duration` は 1、`eventType` は `event`、時間割の `scheduleType` は `recurring`、`duration` の 0 は 1) を補い、`created_at` は UTC で保存する。応答は Drizzle の行と同じ項目名で返す。更新は送られた項目だけを一つの文で反映し、空の本文では保存済みの行をそのまま返す。Node が 500 や型の読み替えで扱う入力 (文字列でない `title`、NOT NULL 列への null、整数でない `period` など) は 400 で拒否する。一覧は日付、作成時刻、ID の順で、件数は接続層の上限 1,024 行に従う。回帰テストは `actio_group_events_boundary`、観測契約は C-49〜C-53。

段階 5 の続き (`actio:1b8e85b2-0b76-45d5-bf67-2597f0d0e73e`) で、外部 API の予定経路 (`/api/external` 配下の `calendar/events`、`schedules/plans`、`schedules/myplans`、`reminders/reminders`) を移す。認可は Node の `requireApiKey` と同じ順で判定する。`X-API-Client-ID` と `X-API-Client-Secret` のどちらかが無いか空なら、DB 接続を取る前に 401 `Authentication required` を返す。続いて未登録のクライアントに 401 `Invalid credentials`、無効化されたクライアントに secret の照合より先に 403 `API client is disabled`、secret の不一致に 401 `Invalid credentials` を返す。経路ごとのスコープ (`calendar`・`schedules`・`reminders`) が無い時は 403 `Insufficient scope` で `requiredScopes` と保存済みの `grantedScopes` を返す。受け入れたクライアントの `last_used_at` を UTC で更新し、その失敗では要求を拒否しない。以後の操作はクライアントの `user_id` に限り、ローカル持ち主の判定は使わない。DB の接続先が無い構成では、ヘッダーの検査の後に 503 を返す。

secret の照合は bcryptjs 3 の `$2a$`・`$2b$`・`$2y$` ハッシュと互換にする。OpenSSL に bcrypt が無いため、Blowfish の暗号化は OpenSSL を使い、鍵の拡張 (EksBlowfish) だけを Actio に置く。初期状態は円周率の 16 進の小数部で、生成時に Machin の公式で計算した値と全 1,042 語を照合した。鍵は UTF-8 の secret に NUL を付けて 72 バイトまでとし、ハッシュ全体を組み立て直して定数時間で比較する。このため、salt の末尾文字に使われないビットが立ったハッシュは bcryptjs と同じく一致しない。Node が保存するコストは 10 で、保存行で消費する CPU を抑えるためコスト 17 以上は不一致とする。

応答は Drizzle の行と同じ項目名で返す。`GET /calendar/events` だけは Node と同じく `userId`・`planId` を除いた 12 項目とする。予定の作成は Node の既定値 (`description`・`startTime`・`endTime` の空は NULL、`duration` の 0 と省略は 1、`eventType` は `personal`、`isPrivate` は false 以外を true) を補い、同じ利用者・曜日・時限の予定がある時は書き込まずに 409 `Slot already occupied` を返す。空きの確認と挿入は一つの文で行う。更新は他人の予定と存在しない予定に本文より先に 404 を返し、送られた項目と `updatedAt` だけを一つの文で反映する。Node と同じく更新時の曜日・時限の範囲は検査しない。プランの作成は曜日 0〜6 の空でない配列と開始時限 0〜10 を必須とし、マイプランは特別パターンに優先度 10、それ以外に 0 を付ける。プランとマイプランの削除は、生成された手動予定と本体を一つの文で消す。マイプランの一覧は特別パターン、優先度の降順の順に返す。リマインダーは `status=pending` の時に未完了だけを予定時刻の昇順、それ以外は全件を降順で返す。Node が 500 や型の読み替えで扱う入力 (壊れた JSON、文字列でない項目、配列でない `days`、オブジェクトでない `weeklySchedule`、真偽値でない `isPrivate` など) は 400 で拒否する。一覧は接続層の上限 1,024 行に従う。回帰テストは `actio_external_api_boundary`、観測契約は C-54〜C-64。

PM 同期実行・状態照会・削除の併走経路は `actio:510ace27-9bcc-4ec3-bffc-80a362018ca9` に対応する。ループバックの持ち主を確認した C++ 候補が、既存の `POST /api/pm/projects/:id/sync`、`GET /api/pm/projects/:id/sync/status`、`DELETE /api/pm/projects/:id` を単一の Node インスタンスに委譲する。同期の本体、永続化、削除、活動ログを同じ Node プロセスで実行し、そのプロセスの REST・WS・定期処理と同期ロックを共有する。Node が返す同期結果、状態、404、同期中の 409 を引き継ぐ。

併走環境では Excubitor の Actio サービス定義が割り当てた Node の直接ポートを候補の `ACTIO_PM_NODE_PORT` に渡し、Node 側をローカルモードにする。接続先は IPv4 ループバックに固定する。起動時の通信はなく、要求時に固定の HTTP メソッド、エンコードしたプロジェクト ID と JSON の受け入れ指定を送る。クライアントのヘッダー、本文、認証情報は転送しない。接続先が未設定または利用できないときは 503 を返す。同期要求は最大 120 秒、状態照会と削除は最大 8 秒待つ。応答上限は 1 MiB とし、リダイレクトや通信失敗後の再送は行わない。タイムアウト後は Node 側で処理が続く可能性がある。

この経路は単一の Node 実行者を前提とする。既存 Node の削除は同期中かを検査した後、削除が終わるまでロックを保持しない。削除開始後の同期との競合解消と、Node を停止できる構成は切り替え前の残件とする。回帰テスト `actio_pm_operations_boundary` は認可、転送内容、Node が返す競合と成功応答、接続障害時の処理を検査する。観測契約は C-77。

## PM HTTP 移行

対象は `actio:17f0a983-1419-4248-ad65-24cbae8d93fc`。直接接続候補にプロジェクトの作成・更新、PM タスクの一覧・詳細・履歴・内容検証、未解決コンフリクトの一覧と手動解決、リマインダー設定と対象確認、分析の分解候補を追加する。

プロジェクト更新では行ロック下で保存済みトークンを引き継ぐ。トークンを渡した場合と保存済みの平文を引き継ぐ場合は、既存の `ACTIO_CONFIG_KEY` と Node と同じ scrypt、AES-256-GCM、`enc:v1` の Base64 形式で保存する。応答には公開用の接続設定と `hasToken` を含める。手動コンフリクト解決は対象行をロックし、解決済みへの遷移、タスク更新、外部値のスナップショット、分析キャッシュの無効化を一括で確定する。

プロジェクト削除、同期の実行・状態照会、タスク更新と review 遷移時の外部証跡、関連コミットとテスト照会、LLM マージ、進捗・ゴンペルツ・総合レポート、プロジェクト作成の活動ログは、area `pm` (`cpp/areas/pm/`) に移した。同期のロックはプロセス内なので、同期を走らせるのは 1 プロセスだけにする。`ACTIO_PM_NODE_PORT` があるあいだは、同期・状態照会・削除を従来どおり Node へ中継する。回帰確認は `actio_stage5_http_boundary`、観測契約は C-68〜C-76。

## Windows でのビルド確認

Revisor の登録コマンド `npm test` は Vitest 成功後に CMake で候補版をビルドし、CTest の `actio_health_response` で死活応答を検査する。審査ホストには CMake 4.2 以上、VS 2026、OpenSSL 3 と Portus・Lorica のソースを用意する。配置の上書きには `PORTUS_SOURCE_DIR` と `LORICA_SOURCE_DIR`、導入済み Lorica には `Lorica_DIR` を使う。

DB 接続層のビルドには、`portus::postgres` と公開ヘッダ `augur/contract_runtime.hpp` を持つ Portus (`92c4185` 以降の main。審査の C++ 静的解析は Structor で取り込んだ同じ版のヘッダ `pt-92c41857252d` を使う) と、PostgreSQL の開発用ヘッダーと libpq が必要になる。CMake は `PORTUS_WITH_POSTGRES=ON` で Portus を取り込むので、libpq が見つからなければ構成で失敗する。`PORTUS_SOURCE_DIR` にどちらかのヘッダが無い場合も構成で失敗する。Windows で CMake が既定のインストール先を検出できない場合は `PostgreSQL_ROOT` を指定する。CTest の `actio_postgres_boundary` は外部 DB に接続せず、Actio の方針の値 (C-29)、空の URL の拒否、期限切れの取得を `actio::makePostgresPool` 越しに確認する。SQL NULL と空文字の取り扱いなど接続層そのものの検査は Portus の `portus_postgres_tests` に移した。

2026-11-25、Portus 9a73450 の cpp を CMake 4.4.4、Visual Studio 18 2026、MSVC 19.52、OpenSSL 3.2.1 で構成した。Release x64 の portus.lib の生成と portus_hello.exe のリンクを確認した。サンプルを実行する検証は反映担当に引き継ぐ。

## 切り替えと切り戻し

移行中は 17880 で現行 backend を維持する。親セッションは候補版を別の loopback ポートと隔離 DB で検証する。本番への書き込みを二重送信しない。互換確認が済んだルートは旧実装を凍結し、旧版の配布物と catalog を切り戻し用に保管する。

親セッションは Cc の新規書き込みを一時停止し、実行中の書き込みの確定を確認してから Excubitor で旧 backend を止め、同じ 17880 で候補版を起動する。liveness、readiness、一覧最終ページ、更新、WebSocket を確認して受け付けを再開する。読取の欠落、認可差異、更新の不整合があれば旧 catalog と配布物に戻す。結果不明の更新は対象 ID の照会で確定してから再開する。切り戻し期間の終了後に src/modules の旧ルートと Hono 依存を削除する。
