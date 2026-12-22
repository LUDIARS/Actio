# 05 team — 決めた違いと未決事項

## Node と違う所

| 場所 | Node | C++ | 理由 |
|---|---|---|---|
| Cc・Memoria への送信のリダイレクト | `fetch` の既定で 3xx の転送先へ進む | 3xx は「届かない」として扱う | `portus::fetch` は転送に従わない。Cc と Memoria の経路は転送を返さない前提 (相手側のコードは未確認) |
| 変更列の送信の並び | 要求ごとに独立して送る | 応答後の処理の 1 本のスレッドで順に送る。待ちが 256 件に達したら、警告を残して捨てる | `Services::defer` の作り。Cc が無応答だと 1 件 10 秒待つので、同じ列に並ぶほかの担当の処理も待つ |

## 決めたこと

- `cpp/src/db/task_write.cpp` は `Services` を持たないので、更新の確定後に `observeTaskUpdate` を呼び、`register_team` が登録した処理が変更列へ送る。
- 外部タスクの更新 (03) は `taskStatusLedgerEvent(before, after, "system")` を自分で作って `recordLedgerEvent` に渡す。委託 (06) の `sprint-decision` は 06 が JSON を作って渡す。

## 照合の道具に頼んでいること

Node 版の写しは定期処理を止められず、`CONCORDIA_URL` の代役に同期やほかの担当の要求も届く。
`cpp/parity/team_ledger.mjs` の `calls` は、比べる要求だけを選ぶ関数。`scripts/cpp-parity/run.mjs` がこの項目に
対応するまで、この suite は「外部への要求」で差 1 になる。
