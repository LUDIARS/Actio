# sprint — Node 版との違いと未決事項

## 範囲

- 移した: スクラムマスター役の表示・割当・解除 (`role_routes.cpp`)、名乗った要求の境界 (`boundary.cpp`)、Concordia の遮断照会 (`breaker.cpp`)。
- まだ: フェーズの表示・確認内容・判断、スクラムマスターの代行、自律スプリントの経路、定期処理 `sprint-gates`・`autonomous-sprint`。`actio/sprint/gates.hpp` の `gateView` は宣言だけが確定していて、いまの実装は常に 503 を返す。

## Node と違う所

| 場所 | Node | C++ | 理由 |
|---|---|---|---|
| 400 の文言 | zod の文言 | 固定の文 | Z1 |
| NUL を含む文字列 | DB で失敗して 500 | 400 | Z2 |
| 境界 (order 500) | `/api/*` 全体。無い経路でも 403 | 登録済みの経路だけ。無い経路は 404 | 土台の middleware が一致した経路にだけ掛かる。書き込みが通ることは無い |
| 遮断照会の応答の読み方 | 本文を読まずに捨てる | 本文を最後まで読む | `portus::fetch` の作り。5 秒以内に本文が終わらない応答は、200 でも「確認不能」になる (安全側) |

## 共通の読み書き (`store/gate.hpp`)

- `transact` は Node の `GateDatabase.transaction` と同じ順でロックを取る (`lockPlanScopes`)。
- 1 クエリ 1,024 行の上限があるので、`Gate::all` は 1,000 行ずつ読む。並び順が行を一意に決める SQL だけを渡す。
