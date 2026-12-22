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

## 契約

C-120〜C-122。Node の `src/auth/acting-for.ts` と `src/app.ts` の `onError` には契約が無い。
