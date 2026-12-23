# Actio 開発ルール

## Actio はタスク・予定・カレンダーを扱う (2026-11-26 決定)

2026-05-20 に決めた Schedula への再分離を取りやめ、予定・カレンダーの管理を Actio に残す。
既存の稼働経路を Portus (C++) へ移し、タスク系と合わせて互換性を確認してから段階 6 で切り替える。
マウント解除と利用終了を確認した経路は削除予定として記録する。
対象経路と切り替え条件は [C++ 移行仕様](spec/feature/portus-backend.md) に従う。
施設予約は Aedilis の担当とする。

## 認証 (Cernere Composite)

フロントエンドの認証は `@ludiars/cernere-composite` パッケージに委譲する。

- **Popup モード**: `loginWithPopup()` で Cernere ログイン UI をポップアップ表示
- **Redirect モード**: `loginWithRedirect()` で Cernere にリダイレクト → `/auth/callback` で復帰
- 認証成功後、Cernere から受け取った auth_code を `/api/auth/exchange` でトークンに交換
- トークンは `localStorage` に保存し、Actio バックエンドの `/api/auth/me` でユーザー同期

バックエンドの JWT 検証は `@ludiars/cernere-id-cache` が担当する。

## モジュール SDK (プラグインアーキテクチャ)

Actio は `@ludiars/schedula-sdk` による **プラグイン駆動のモジュール構造** に
移行中。各モジュールは manifest (`defineModule()`) で宣言し、REST routes /
WS commands / DB tables / Cernere ユーザーデータカラム を統合登録する。

### 構成

- `packages/sdk/` — SDK 本体 (types, defineModule, testing mocks)
- `src/plugins/` — ホスト側のローダー / レジストリ / admin API
  - `loader.ts` — `installModule()`, `isEnabled()`, `setModuleEnabled()`
  - `registry.ts` — インメモリレジストリ + enabled cache
  - `context.ts` — ModuleContext 構築 (DB/users/ws/secrets/audit 等の bridge)
  - `admin-routes.ts` — `/api/admin/modules` (一覧/enable/disable)
  - `repository.ts` — `moduleInstallationRepo` / `moduleStateRepo`
- `modules-ext/example/` — PoC 用モジュール (`/api/example/hello`)

### モジュール有効/無効のスコープ

| スコープ | 用途 | 実装 |
|---------|------|------|
| global | システム管理者による機能停止 | `module_states.scope_type = "global"` |
| group | グループ単位 (`enabledModules` の後継) | `scope_type = "group"` |
| user | 個人オプトアウト | `scope_type = "user"` |

### 新モジュール作成

```typescript
import { defineModule } from "@ludiars/schedula-sdk";

export default defineModule({
  id: "my-module",
  name: "My Module",
  schedulaApiVersion: "^1.0.0",
  scope: "per-group",
  basePath: "/api/my-module",
  routes: (app, ctx) => {
    app.get("/hello", (c) => c.json({ ok: true }));
  },
  wsCommands: {
    action: async (userId, payload, ctx) => { /* ... */ },
  },
  userData: {  // Cernere project_schema に登録される予定 (Phase 2)
    pref: { type: "json", description: "..." },
  },
});
```

`src/app.ts` の `installModule()` で登録。将来的には外部 npm パッケージから
動的ロードに移行する (Phase 2)。

### 個人データポリシーとの関係

モジュールは `ctx.users.get(id)` で Cernere からユーザー情報取得、
`ctx.userData` で user-scoped 個人設定を Cernere proxy で読み書きする
(個人データ保管禁止ルールを継承)。モジュール自前のテーブルには `user_id` のみ
保持し、識別情報は display 時に解決する。

## 個人データの保管禁止

**Actio DB に個人データ (name, email, role, 認証トークン等) を保管してはいけません。**
Cernere を単一情報源 (single source of truth) とし、Actio 側は `id` を FK
アンカーとしてのみ保持する。

### なぜ？

- Cernere はユーザーデータの opt-out をサポートする方針。各サービスが
  個人データを持つと opt-out 時の整合性が取れない
- 個人情報は単一情報源 (Cernere) に集約することで GDPR 等への対応が容易
- 認証関連トークン (JWT, OAuth refresh token 等) も Cernere が責任を持つ

### やること

1. ユーザー情報の取得は `src/auth/user-info.ts` の `getUserInfo(userId)` /
   `getUserInfos(userIds)` を使用する (Redis cache + Cernere fetch)
2. 新規スキーマ追加時、ユーザー個人データ用カラムを作らない
3. 既存 legacy カラム (`users.name` / `email` / `role` / `password_hash` /
   `google_*` / `last_login_at`) は **読み書き禁止**。残置されているのは
   AIFormat の `DROP COLUMN 禁止` ルールのため
4. `userRepo.findById(id)` は FK 存在確認用途のみに使用 (個人データの
   取得には使わない)
5. Cernere 未接続時は `getUserInfo` がプレースホルダ
   (`user-${id.slice(0,8)}` / `${id}@unknown.local`) を返す。UI 劣化を許容

### 例

```typescript
// ✅ 正しい: Cernere から取得 (cache 経由)
import { getUserInfo } from "../auth/user-info.js";
const user = await getUserInfo(userId);
logActivity(userId, user.name, "アクション", "...");

// ❌ 間違い: DB から個人データを読む
const user = await userRepo.findById(userId);
logActivity(userId, user.name, "アクション", "...");  // user.name は legacy
```

### Actio 固有フィールドは保持OK

`major` (学科)、`calendar_access_id` (Calendar 連携 nonce) など Actio
ドメインに密接で Cernere に存在しないフィールドは引き続き Actio DB
に保存してよい。

## 環境変数・シークレット管理

通常起動はExcubitorのVault注入と暗号化ローカルconfigを使う。仕様は `spec/feature/runtime-modernization.md`。
Exは `node dist/src/bootstrap.js` を直接起動し、Actioは `.env` を読まない。開発コマンドもExによる環境注入を前提にする。
`SECRETS_PROVIDER=env` を明示する。`ACTIO_SECRET_KEYS` を指定した場合だけ、既存のVault secret-agentで不足分を補完する。
secretはExのVaultへ登録・紐付けし、非secret設定は `excubitor.catalog.yaml` の `env:`、ポート・URLはtopologyに置く。
Ex内の優先順位は topology < catalog env < 暗号化runtime config < Vault。Actio内は注入値 > 暗号化ローカルconfig > 取得secretの順。

- `npm run config:seal`: 標準入力のJSONから暗号化configを保存
- 鍵 `ACTIO_CONFIG_KEY` はEx等から注入し、平文設定やソースに置かない (Excubitor の runtime-config に入れると `EXCUBITOR_SERVICE_CONFIG_JSON` で届き、起動時に展開される)
- `npm start`: `dist/src/bootstrap.js`。設定完了後にアプリ/DBをimportする
- DB既定はPostgreSQL。SQLiteは明示選択時のみ。`db:init` は選択したDBを初期化する
- ローカル配備でDB接続先が未設定なら、本体の代わりに初回設定画面 (`src/setup/`) が同じポートで開く。保存できるのはこのPCからの直接アクセスだけで、DB/Redis接続先のみ (secretは不可)
- 旧ブラウザsetup APIのcredential保存は410。配備は本体フォルダからEx経由で行う

## Docker Compose

DB / Redis は共有インフラ (`../infra`) を使用する。アプリ単体での運用も可能。
Redis はキャッシュ専用で任意。未設定・停止・無応答でも Actio は止まらずキャッシュ無しで動き、Redis が戻れば自動で再接続する (`src/db/redis-policy.ts`)。セッション等の正本は Redis に置かない。パスワードは `REDIS_URL` に埋め込まず `REDIS_PASSWORD` で別に渡す (どちらも共有 Vault)。
Composeは単体運用向けの互換構成として保持する。通常のEx起動や設定生成には使わない。残存設定と `.env` の扱いはREADMEの「スタンドアロン (Docker)」を参照する。

| ファイル | 用途 |
|---------|------|
| `docker-compose.yaml` | アプリのみ (Backend + Frontend)。DB/Redis は共有インフラ前提 |
| `docker-compose.standalone.yaml` | DB + Redis を追加するオーバーレイ (単体運用用) |

| コマンド | 用途 |
|---------|------|
| `npm run env:up` | 共有インフラ前提でアプリのみ起動 |
| `npm run env:up:standalone` | DB/Redis 込みで単体起動 |

## CI テスト必須ルール

**コードを変更したら、Revisor local PR を提出する前に必ず CI と同じテストを全て実行し、全て通ることを確認してください。** テストが失敗する場合は、通るまで修正してから提出してください。

### CI で実行されるチェック

全チェックは `scripts/ci-check.sh` に一元管理されています。GitHub Actions (`.github/workflows/test.yml`) とローカル pre-push hook (`.claude/settings.json`) の両方がこのスクリプトを呼び出します。

1. **バックエンドビルド (型チェック):** `npm run build`
2. **バックエンドテスト:** `npm test`
3. **フロントエンド Lint:** `cd frontend && npm run lint` (エラーが 0 であること。warning は許容)
4. **フロントエンドビルド:** `cd frontend && npm run build`

### やること

1. 変更が完了したら `bash scripts/ci-check.sh` を実行する (上記 4 つのチェックが順番に走る)
2. 失敗があれば修正して再実行する
3. 全て通過してから、worktree のブランチで commit し、Concordia (Cc) 経由で Revisor の local PR として提出する: `POST {CONCORDIA_URL}/v1/prs/local/direct` に `{repo_path, branch, session_id?, pr_content?}` (Cc のセッションなら `session_id` を付ける。審査結果がそのセッションへ届く)。Cc の指示書 D21・D28 により、Actio → Revisor の受け渡しは Cc を通す (Cc が提出を記録し、Gen5 の審査中 `cc:gen5-review-started` に載せる)。Revisor の CLI (`pr submit`) で直接出すのは、Cc が止まっていて利用者が明示的に許したときだけ。審査 (登録テスト・情報漏洩・Anatomia・セキュリティ) に通れば自動でマージされ、GitHub への公開は Revisor の GitHub App が行う。`gh pr create` / `gh pr merge` など GitHub フローは使わず、main 以外のブランチを GitHub へ直接送らない
4. テストが通らない状態のコードを Revisor local PR として提出してはいけない
5. **例外 (C++ 移行、2026-12-22 K.M. 決定):** `spec/feature/portus-migration-design.md` の作業だけは、クラウドのセッションから GitHub の PR で出す。担当は `cpp/*` ブランチから統合ブランチ `feat/cpp-backend` へ PR を出し、`main` へのマージは K.M. が行う。C++ の確認は `scripts/cpp-cloud.sh` と `scripts/cpp-parity/run.mjs` で行い、結果を PR に書く。ほかの変更は上の手順のまま
6. CI チェックの内容を変更する場合は `scripts/ci-check.sh` を編集する (GitHub CI とローカルの両方に反映される)

## データベースアクセス

**ルートハンドラから `db` を直接操作してはいけません。** 必ず `src/db/repository.ts` のリポジトリ層を経由してください。

### なぜ？

- 本プロジェクトは SQLite / PostgreSQL / MySQL をサポートしており、`.all()` `.run()` `.get()` 等の SQLite 固有メソッドは PostgreSQL で動かない
- リポジトリ層は `await db.select().from(...)` 等の Drizzle ORM 汎用 API のみを使用し、方言差異を吸収する
- ルートハンドラをシンプルに保ち、テスタビリティを確保する

### やること

1. 新しいテーブルや操作が必要な場合、まず `src/db/repository.ts` にリポジトリ関数を追加する
2. ルートハンドラからはリポジトリ関数を呼び出す
3. リポジトリ内では必ず `await` を付けて Drizzle クエリを実行する（`.all()` `.run()` `.get()` は使用禁止）

### 例

```typescript
// ✅ 正しい: リポジトリ経由
import { departmentRepo } from "../../src/db/repository.js";

m1.get("/departments", async (c) => {
  const departments = await departmentRepo.findAll();
  return c.json({ departments });
});

// ❌ 間違い: 直接 db アクセス
import { db, curriculumSchema } from "../../src/db/connection.js";

m1.get("/departments", async (c) => {
  const rows = db.select().from(curriculumSchema.departments).all(); // SQLite 固有！
  return c.json({ departments: rows });
});
```

### 既存リポジトリ

- `eventRepo` — コア「予定 (Event)」 (events テーブル)
- `taskRepo` — コア「タスク (Task)」 (tasks テーブル)
- `userRepo` / `sessionRepo` — 認証関連
- `departmentRepo` / `instructorRepo` / `curriculumRepo` / `availableSlotRepo` — M1 カリキュラム関連
- `personalEventRepo` / `planRepo` / `myPlanRepo` — カレンダー・プラン関連
- `groupRepo` / `groupMemberRepo` / `groupScheduleRepo` — グループ関連
- `scheduleEntryRepo` / `roomRepo` — スケジュール・教室関連
- `schedulingTaskRepo` / `schedulingResultRepo` — スマートスケジューラ関連
- `holidayRepo` — 休日・休業期間管理
- `groupEventRepo` — グループ個別予定 (日付ベース)
- `pmProjectRepo` / `pmTaskRepo` / `pmTaskSnapshotRepo` / `pmMilestoneRepo` — PM プロジェクト管理関連
- `pmTaskValidationRepo` / `pmConflictRepo` / `pmAnalyticsCacheRepo` — PM 検証・コンフリクト・分析関連

## TypeScript コーディングルール

**`any` 型を使用してはいけません。** 必ず適切な型注釈を付けてください。

### なぜ？

- `any` は型チェックを無効化し、実行時エラーの原因になる
- `noImplicitAny` が有効なため、`any` を使うとビルドエラーになる
- 型安全性を保つことで、リファクタリングやコードレビューの品質が向上する

### やること

1. 関数の引数・戻り値には明示的な型を付ける
2. コールバック関数のパラメータにも型注釈を付ける（例: `.map((r: Room) => ...)`）
3. `any` の代わりに `unknown` や具体的な型、ジェネリクスを使用する
4. リポジトリの戻り値型は Drizzle の推論型（`typeof schema.table.$inferSelect`）を活用する

### 例

```typescript
// ✅ 正しい: 明示的な型
const rooms = await roomRepo.findAll();
const roomMap = new Map(rooms.map((r: { id: string; name: string }) => [r.id, r.name]));

// ❌ 間違い: any 型
const roomMap = new Map(rooms.map((r: any) => [r.id, r.name]));
```

## アーキテクチャ

Actio は **プラグインベースの「予定 (Event)」 & 「タスク (Task)」管理プラットフォーム**。
JIRA のように、コアの 2 概念を中心に各種プラグインが機能を拡充する。

### コア概念

- **予定 (Event)** = 時間拘束のある未来の事象
  - `startTime` / `endTime` で固定的な時間枠を表現
  - 要件は持たない (例: MTG、講義、予約)
  - DB: `events` テーブル / API: `/api/events` / モジュール: `modules/event/`

- **タスク (Task)** = 解決すべき現在の事象
  - 要件 (`requirements`) を持ち、`deadline` で期限を設定可能
  - 時間拘束はなく、解決時刻は各自の自由意思 (例: ToDo、Issue)
  - DB: `tasks` テーブル / API: `/api/tasks` / モジュール: `modules/task/`

### プラグインシステム

各機能モジュールは Event / Task のプラグインとして登録され、コア API と統合される。

```typescript
// Event プラグイン例
import { registerEventPlugin } from "../../src/event-plugins.js";
registerEventPlugin({
  id: "calendar",
  name: "カレンダー",
  description: "Google Calendar 連携",
  apiBasePath: "/api/calendar",
  managed: "external",  // 独自テーブル管理 (pluginRef で events と紐付け)
});

// Task プラグイン例
import { registerTaskPlugin } from "../../src/task-plugins.js";
registerTaskPlugin({
  id: "pm",
  name: "PM",
  description: "GitHub / Notion 連携",
  apiBasePath: "/api/pm",
  managed: "external",
});
```

`managed`:
- `"core"`: events / tasks テーブルに直接書き込む (POST /api/events に pluginId を指定)
- `"external"`: 独自テーブルを保持し、`pluginRef` で events / tasks と紐付け

### コア機能 (基本実装)

- **ユーザ** (`src/auth/`) — 認証・ユーザ管理
- **グループ** (`modules/group/`) — グループ管理 (`/api/groups`)
- **予定 (Event)** (`modules/event/`) — コア「予定」(`/api/events`)
- **タスク (Task)** (`modules/task/`) — コア「タスク」(`/api/tasks`)
- **マイプラン** (`modules/myplan/`) — 週間ルーティーン (`/api/myplans`)
- **自動配置スケジューラ** (`modules/smart-scheduler/`) — DP自動配置 (`/api/smart-scheduler`)
- **カレンダー** (`modules/calendar/`) — Google Calendar連携 + 手動予定 (`/api/calendar`)

### M1: 学校カリキュラム管理モジュール

`modules/schedule/` + `modules/school/` — 学校・教育機関向けカリキュラム管理

- 学科・講師・カリキュラムの CRUD
- カリキュラムに期間 (validFrom / validUntil) を設定可能
- **マイグレーション機能:**
  - `POST /api/school/m1/migration/departments-to-groups` — 登録学科をグループに自動登録
  - `POST /api/school/m1/migration/schedule-to-plans` — カリキュラム配置データをプラン形式に自動変換
  - `GET /api/school/m1/migration/status` — マイグレーション状態確認

旧 M2 (データ統合) と旧 M3 (オートスケジューラ) は M1 に統合済み。

- **施設予約** (`modules/school/facility-booking/`) — M1 サブモジュール
  - 教室・会議室の予約管理 (`/api/school/m1/facility-booking`)
  - 予約作成時にカレンダー予定 (personalEvent) を即時登録
  - 予約キャンセル時にカレンダー予定を連動削除
  - 予約プラグインとして登録 (`GET /api/reservations/plugins`)

### 予約プラグインシステム

`src/reservation-plugins.ts` — 予約モジュールのプラグインフレームワーク

- `ReservationPlugin` インターフェース: 共通 CRUD 操作 (list/create/cancel)
- `ReservationCalendarEvent` 共通スキーマ: 全プラグインのデータはカレンダー予定に集約
- `GET /api/reservations/plugins` — 登録済みプラグイン一覧
- フロントエンド `/reservations` はランチャー画面 (プラグイン選択)
- 登録済みプラグイン: 施設予約 (`facility`), 日程調整 (`voting`)

### 休日管理モジュール

`modules/holiday/` — 休日・休業期間管理 (`/api/holidays`)

- 日本の祝日自動取得 (ルールベース計算)
- 休日のDB同期 (日本の祝日を一括登録)
- グループ固有の休日・審査会期間管理
- スケジュール配置時の休日考慮ユーティリティ
- グループの個別予定 (日付ベースの行事・休日・審査会期間) — `GET/POST/PUT/DELETE /api/groups/:id/events`

### M2: PM (プロジェクト管理) モジュール

`modules/pm/` — GitHub/Notion タスク同期・分析 (`/api/pm`)

- プロジェクト作成 (GitHub Issues / Notion Database 接続)
- 双方向タスク同期 (Pull: 外部→Actio, Push: Actio→外部)
- 差分検知 & コンフリクト解決 (フィールドマージ / 外部優先)
- タスク内容検証 (充実度スコア・改善提案)
- リマインダー (納期警告・超過通知)
- クリティカルパス分析・タスク分解推奨
- ゴンペルツ曲線 (バグ収束予測)

### 旧 M3: MACHINA (別リポジトリに移行済み)

Slack/Discord Chat-to-Task 機能は **Discutere** リポジトリに分離しました。
Actio 側には DB テーブル (`machina_*`) とフロントエンドページが残存していますが、
バックエンドモジュールは削除済みです。新規実装は Discutere を参照してください。

### その他モジュール

- **通知** (`modules/notification/`) — M5 (`/api/webhooks`)
- **日程調整Voting** (`modules/voting/`) — M6 (`/api/voting`)

## モジュール修正ルール

**モジュール (`modules/`) のバックエンドを修正する際は、対応するフロントエンド (`frontend/`) も必ず合わせて修正すること。**

### なぜ？

- バックエンドの API レスポンス形式やエンドポイントを変更した場合、フロントエンドが壊れる
- 新機能追加時にフロントエンド側の UI を忘れると、ユーザが機能にアクセスできない
- バックエンドとフロントエンドの整合性を常に保つことで、動作確認・レビューがスムーズになる

### やること

1. バックエンドの API を追加・変更・削除した場合、`frontend/src/lib/api.ts` の対応する API 呼び出しも更新する
2. 新しいエンドポイントを追加した場合、対応するフロントエンドページ (`frontend/src/pages/`) に UI を追加する
3. レスポンス形式を変更した場合、フロントエンド側の型定義とデータ処理も合わせて修正する
4. バックエンドのバリデーションルールを変更した場合、フロントエンドのフォームバリデーションも同期する

### 対応関係

| バックエンドモジュール | フロントエンドページ | API定義 |
|----------------------|--------------------|---------|
| `modules/schedule/` + `modules/school/` | `frontend/src/pages/DataManagementPage.tsx`, `SchemaManagementPage.tsx` | `api.ts` の `m1` |
| `modules/calendar/` | `frontend/src/pages/CalendarPage.tsx` | `api.ts` の `calendar` |
| `modules/group/` | `frontend/src/pages/GroupsPage.tsx` | `api.ts` の `groups` |
| `modules/myplan/` | `frontend/src/pages/MyPlanPage.tsx` | `api.ts` の `myplan` |
| `modules/smart-scheduler/` | `frontend/src/pages/SmartSchedulerPage.tsx` | `api.ts` の `smartScheduler` |
| `modules/school/facility-booking/` | `frontend/src/pages/ReservationsPage.tsx` (ランチャー), `FacilityBookingPage.tsx` | `api.ts` の `facilityBooking`, `reservationPluginsApi` |
| `modules/notification/` | `frontend/src/pages/NotificationsPage.tsx` | `api.ts` の `m5` |
| `modules/voting/` | `frontend/src/pages/VotingPage.tsx` | `api.ts` の `m6Voting` |
| `modules/holiday/` | `frontend/src/pages/GroupsPage.tsx` (個別予定), `SmartSchedulerPage.tsx` (休日オプション) | `api.ts` の `holidayApi`, `groupApi` |
| `modules/pm/` | `frontend/src/pages/PMDashboardPage.tsx`, `PMProjectPage.tsx`, `PMAnalyticsPage.tsx` | `api.ts` の `pmApi` |
| `src/auth/` | `frontend/src/pages/LoginPage.tsx`, `UserManagementPage.tsx` | `api.ts` の `auth` |

## プロジェクト構造

- `src/` — バックエンド (Hono + TypeScript)
- `frontend/` — フロントエンド (React 19 + Vite)
- `modules/` — 機能モジュール
- `src/db/schema.ts` — メインスキーマ
- `src/db/curriculum-schema.ts` — M1 カリキュラムスキーマ
- `src/db/repository.ts` — リポジトリ抽象化層
- `src/db/dialects/` — DB方言別の接続実装
