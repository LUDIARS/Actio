# platform — Node と違う所、未決事項

担当 02。経路と受け入れ条件は [設計書](../../../spec/feature/portus-migration-design.md) 6 章。

## 全体の応答 (`envelope.cpp`)

| 項目 | Node | C++ | 理由 |
|---|---|---|---|
| 来た `X-Request-Id` | 応答にそのまま返す | 応答には Portus が作った UUID が付く | Portus が `x-request-id` を自分の値で書き、ほかの値を捨てる (`server.cpp` の `serialize`)。ハンドラには `request.state` の `requestId` で渡している。Portus に引き継ぎの口が要る。**未決** |
| ローカルモードの境界の 403 | ヘッダーも access log も付かない | どちらも付く | 境界 (`Identity::resolve`) がハンドラの直前で動くため (設計書 9 章)。status と本文は同じ |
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
その担当が `/api/tasks/{rest:*}` のような経路を足して合わせる。

## 設定と secret (`settings_source.cpp`)

`Services::setting` が読む順: Excubitor の接続先 (`ACTIO_PORT`・`ACTIO_URL`・`ACTIO_FRONTEND_URL` が決める 3 キー) > 注入された環境変数 >
`EXCUBITOR_SERVICE_CONFIG_JSON` > 暗号化 config > secret-agent から受け取った secret。未設定は空文字。

- **起動の最初に読む口:** `actio/platform/settings.hpp` の `loadSettings()`。順番は Node の `secretManager.init` と同じ。
  `main.cpp` が最初に呼び、結果を `services->setting` に入れてから `ACTIO_LOCAL_MODE`・`ACTIO_PORT` などを読む。platform は
  それを見つけて使い、層を 2 度開かない。土台が `main.cpp` をつなぐまでは、platform の登録のときに開く。その間、`main.cpp` が
  先に読む値 (`ACTIO_LOCAL_MODE`・`ACTIO_PORT`・`ACTIO_PM_NODE_PORT`・`ACTIO_ISSUE_CUSTOM_FIELDS`・`EXCUBITOR_SERVICE_VERSION`) と
  `readLocalMode` が確かめる `ACTIO_PUBLIC_URL`・`FRONTEND_URL` には、保存した設定が効かない。
  保存した側の `ACTIO_LOCAL_MODE` が実際のモードと食い違うときは起動を止める。
- **登録の順番:** area は名前順に登録される。`platform` より前の area (`access`・`chat`・`collab`) が登録中に `setting` を読むと、
  環境変数しか見えない。値は要求を受けてから読む。
- **SSM は移していない。** `SECRETS_PROVIDER=ssm`、または未指定で `SSM_PATH_PREFIX` があるときは起動エラーにする。catalog は `env`。**未決**
- **開発機での CTest:** `actio_areas_boundary` と `actio_route_list` は本物の環境変数で登録する。既定の場所に暗号化 config があり、
  `ACTIO_CONFIG_KEY` が無い PC では起動エラーと同じ理由で失敗する。Windows で流すときは `LOCALAPPDATA` を空の場所に向ける。
  `main.cpp` がつながったら `installSettings` の「まだ開いていなければ開く」を外せるので、この制限も無くなる。
- 空文字を注入した `CORS_ORIGIN` は、Node では空の origin、C++ では未設定と同じ (`setting` が区別しない)。

## 経路

| 項目 | Node | C++ | 理由 |
|---|---|---|---|
| `/api/ready`・`/api/health` の `db_error` | drizzle の文 | Portus の文 | 文は実装ごとに違う。値は含まない |
| 同 `last_connection_drop` | あれば出す | 出さない | Node のプロセス内の記録 (設計書) |
| 同 `redis_status` | Redis の状態 | 常に `not_configured` | 設計書 N10 |
| `/api/setup/*` の 429 | request id・CORS・セキュリティヘッダー・ログの外 | 内側 | 境界を通った要求だけを数えるため、ハンドラの前で数える。preflight は数えない |
| `/api/settings` と `/api/user-prefs` の PUT | 1 件ずつ保存 | 1 つのトランザクション | 途中で失敗したときに一部だけ残らない |
| `/api/settings/export` | 全行を一度に読む | カーソルで 256 行ずつ | 1 クエリ 1,024 行の上限。期限は 60 秒。大きな DB での時間は確かめていない |
| DB 閲覧と export の `detail` | drizzle の文 | Portus の文 | `limit`・`offset` の誤りだけは同じ文にした |
| モジュールの切り替えに `null`・文字列でない `scopeId` | `null` は 500、数値は文字列として保存 | 400 | 設計書 7.3 の Z2 |
| `install-package` の失敗の文 | Node の読み込みエラー | 読み込めないことを示す文 | 設計書 N3。status は同じ 500 |
| 有効・無効の判定 | プロセス内に覚える | 毎回 DB を読む | もう一方の backend が変えた値も効く |

値の表現 (設計書 N4) は、使い捨ての DB で整数・bigint・実数・numeric・真偽・json・jsonb・日時・uuid を Node と比べて一致した。
配列と bytea の列はいまのスキーマに無く、PostgreSQL の文字列のまま返す (Node は配列と Buffer)。

写した Node の動作 (設計書 N1)。1 か所ずつ直せる。

- `PUT /api/settings` の壊れた JSON は 400 ではなく 500 `設定の保存に失敗しました` (`orFailure`)。
- `PUT /api/settings` の操作ログの名前は `Unknown` (`updateSettings`)。
- 配列を渡した `settings`・`preferences` は、添字をキーにして保存する (`entriesOf`)。
- `limit`・`offset` が負や数値以外なら 400 ではなく 500 (`showTable`)。
- `GET /` の `version` は固定の `1.0.0` (`serviceInfo`)。

モジュール管理の管理者の確認は、`UserDirectory::find` が代役 (`<id>@unknown.local`) を返したときを「Cernere に届かない」と読む (`verifiedRole`)。
Node はここだけキャッシュを通さず問い合わせる。担当 01 が問い合わせの部品を出したら差し替える。**未決**

`module_installations` の行は、Node では起動時、C++ では管理者が一覧を最初に開いたときに書く (area の登録時にはまだ DB が開いていない)。

## 移していない起動時処理

- 初回設定画面 (`src/setup/`、設計書 N5)、Cernere へのスキーマ同期と peer adapter (N6)。
- 必須の設定の確認 (`FRONTEND_URL`、公開モードの `JWT_SECRET`、トンネルのログインの `CERNERE_URL`)。`JWT_SECRET` と `CERNERE_URL` は 01 の範囲。
- 接続断の見張り (`connection-drop-guard`)。Node の Promise に固有。

## 照合

- `platform.mjs`・`platform_config.mjs` は持ち主として比べる。
- 管理者としての照合 (`platform_admin.mjs`・`platform_vault.mjs`) は 01 のトークン検証が要るので、まだ入れていない。
  手元で、トークンの中身を信じるだけの仮の `Identity` を足した候補を使い、59 要求と 9 要求で差 0 を確かめた。01 の後に足す。

## 契約

C-120〜C-124。secret や DB の値を受け取る関数 (`maskSecret`、`openLocalConfig`、`columnJson`) は、観測に値が入るので契約にしない。
