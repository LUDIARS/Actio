# platform — Node と違う所、未決事項

担当 02。経路と受け入れ条件は [設計書](../../../spec/feature/portus-migration-design.md) 6 章。

## 全体の応答 (`envelope.cpp`)

| 項目 | Node | C++ | 理由 |
|---|---|---|---|
| ローカルモードの境界の 403 | access log に残らない | 残る | 境界 (order 250) が access log の内側にあるため (設計書 9 章)。status、本文、ヘッダーは同じ |
| 1 MiB を超える本文 | 上限なし | 413 `{"error":"Request body is too large"}` | Portus の既定の上限。文は移行済み経路の `parseWriteBody` と同じ |
| `Transfer-Encoding: chunked` | 受ける | 411 | Portus が受けない |
| 標準でないメソッドの未登録経路 | 境界の 403 が先 | 404 | 経路表の外の応答には接続元が渡らない。GET・POST・PUT・PATCH・DELETE・OPTIONS・HEAD は境界が先 |
| 500 の `message` (production 以外) | 例外の文 | C++ の例外の文 | 文は実装ごとに違う。production では付かない |
| DB の時間切れ・切断 | 500 | 503 `Database unavailable` | 設計書 7.3 の Z4 |
| access log の `path` | 復号したパス | 受け取ったままのパス | ログだけの違い |

Node の動作のうち、写したもの。

- `RouteOptions::maxBodyBytes` を付けた経路で上限を超えると、413 ではなく 500 `{"error":"Internal server error"}` (production 以外は `"message":""`)。
  Node の `bodyLimit` が投げる例外を `app.onError` が `SyntaxError` 以外として扱うため。自分の `onError` を持つルーター
  (計画・チャットなど) はここが違うので、その担当が `RouteDef::body_too_large` を自分で決める。`addEnvelope` の最後の 1 か所で直せる。
- 失敗が JSON の構文エラーなら、要求の本文でなくても 400 `invalid_json`。
- `OPTIONS` は経路の有無によらず 204。セキュリティヘッダーは付かない。

存在しない経路は `/{rest:*}` の経路が受ける。境界、CORS、ログを Hono と同じ順で通すため。`routes.mjs` には「C++ だけにある」と出る。
ルーター全体に `use("*")` を掛けている所 (`/api/tasks/*` の 401 など) は、存在しない経路でも 404 より先に拒否する。
`/api/tasks` は `areas/team`、`/api/pm` は `areas/pm` が `{rest:*}` の経路を足して合わせている。

## 設定と secret (`settings_source.cpp`)

`Services::setting` が読む順: Excubitor の接続先 (`ACTIO_PORT`・`ACTIO_URL`・`ACTIO_FRONTEND_URL` が決める 3 キー) > 注入された環境変数 >
`EXCUBITOR_SERVICE_CONFIG_JSON` > 暗号化 config > secret-agent から受け取った secret。未設定は空文字。

- `main.cpp` が最初に `installSettings` を呼ぶので、モード、ポート、DB もこの順で読む。`EXCUBITOR_SERVICE_VERSION` だけは環境変数から直接読む。
- **登録の順番:** `main` を通らない道具とテストでは、`platform` の登録で同じ層が入る。`platform` より前の area (`access`・`chat`・`collab`)
  が登録中に `setting` を読むと、環境変数しか見えない。値は要求を受けてから読む。
- **SSM は移していない。** `SECRETS_PROVIDER=ssm`、または未指定で `SSM_PATH_PREFIX` があるときは起動エラーにする。catalog は `env`。**未決**
- **開発機での CTest:** `actio_areas_boundary` と `actio_route_list` は本物の環境変数で登録する。既定の場所に暗号化 config があり、
  `ACTIO_CONFIG_KEY` が無い PC では起動エラーと同じ理由で失敗する。Windows で流すときは `LOCALAPPDATA` を空の場所に向ける。
- 空文字を注入した `CORS_ORIGIN` は、Node では空の origin、C++ では未設定と同じ (`setting` が区別しない)。

## 経路

| 項目 | Node | C++ | 理由 |
|---|---|---|---|
| `/api/ready`・`/api/health` の `db_error` | drizzle の文 | 出さない。理由はサービスのログに、つながらなくなったときの 1 回だけ書く | 認証なしで読める応答に内部の情報を載せない (RULE_SRE §2.1) |
| 同 `ok` | 無い | 常に `true`。DB の状態は status と 200・503 で分かる | 死活の応答の共通の形 (RULE_SRE §2.1) |
| 同 `last_connection_drop` | あれば出す | 出さない | Node のプロセス内の記録 (設計書) |
| 同 `redis_status` | Redis の状態 | 常に `not_configured` | 設計書 N10 |
| `/api/setup/*` の 429 | request id・CORS・セキュリティヘッダー・ログの外 | 内側 | 境界を通った要求だけを数えるため、ハンドラの前で数える。preflight は数えない |
| `/api/settings` と `/api/user-prefs` の PUT | 1 件ずつ保存 | 1 つのトランザクション | 途中で失敗したときに一部だけ残らない |
| `/api/settings/export` | 全行を一度に読む | カーソルで 16 行ずつ | 1 クエリ 1,024 行の上限。期限は 60 秒。大きな DB での時間は確かめていない |
| DB 閲覧と export の `detail` | drizzle の文 | Portus の文 | `limit`・`offset` の誤りだけは同じ文にした |
| `PUT /api/settings` の壊れた JSON | 500 | 400 `invalid_json` | ほかの経路と同じ |
| モジュールの切り替えに `null`・文字列でない `scopeId`、`group` か `user` で `scopeId` を省く | `null` は 500、数値は文字列として保存、省くとその種類のどれか一行を変える | 400 | 設計書 7.3 の Z2 |
| 有効・無効の判定 | プロセス内に覚える | 毎回 DB を読む | もう一方の backend が変えた値も効く |

値の表現 (設計書 N4) は、使い捨ての DB で整数・bigint・実数・numeric・真偽・json・jsonb・日時・uuid を Node と比べて一致した。
配列と bytea の列はいまのスキーマに無く、PostgreSQL の文字列のまま返す (Node は配列と Buffer)。

写した Node の動作 (設計書 N1)。1 か所ずつ直せる。

- `PUT /api/settings` の操作ログの名前は `Unknown` (`updateSettings`)。
- 配列を渡した `settings`・`preferences` は、添字をキーにして保存する (`entriesOf`)。
- `limit`・`offset` が負や数値以外なら 400 ではなく 500 (`showTable`)。
- `GET /` の `version` は固定の `1.0.0` (`serviceInfo`)。

モジュール管理の管理者の確認は、Node と同じく Cernere に毎回問い合わせる (`verifiedRole`、担当 01 の `fetchProfile`)。`UserDirectory` は使わない。

`module_installations` の行は、Node では起動時、C++ では管理者が一覧を最初に開いたときに書く (area の登録時にはまだ DB が開いていない)。

## 移していない起動時処理

- 初回設定画面 (`src/setup/`、設計書 N5)、Cernere へのスキーマ同期と peer adapter (N6)。
- 必須の設定の確認は移した。`FRONTEND_URL` と `DB_DIALECT` は `main.cpp`、`JWT_SECRET` と `CERNERE_URL` は 01 の `deployment.cpp`。
- 接続断の見張り (`connection-drop-guard`)。Node の Promise に固有。

## 照合

- `platform.mjs`・`platform_config.mjs` は持ち主として比べる。
- `platform_admin.mjs`・`platform_vault.mjs` は、管理者・一般の利用者のトークンと、トークンなしで比べる (担当 01 のトークン検証が要る)。

## 契約

C-120〜C-124。secret や DB の値を受け取る関数 (`maskSecret`、`openLocalConfig`、`columnJson`) は、観測に値が入るので契約にしない。

## ログ

`actio/log.hpp` の `logInfo`・`logWarn`・`logError` だけを使う。標準出力か標準エラーに出し、同じ行を `<VESTIGIUM_LOGS_DIR>/actio/YYYY-MM-DD.jsonl`
に書く。Concordia は、このファイルの `error` をタスクにする。レベルは Node 版の `console.*` に合わせた。ファイルに書くのは `actio_backend` だけで、
`actio_admin` とテストは標準出力だけに出す。`actio_web` は、Node 版と同じく Vestigium に書かない。
