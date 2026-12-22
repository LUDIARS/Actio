# 05 team — 決めた違いと未決事項

## Node と違う所

| 場所 | Node | C++ | 理由 |
|---|---|---|---|
| Cc・Memoria への送信のリダイレクト | `fetch` の既定で 3xx の転送先へ進む | 3xx は「届かない」として扱う | `portus::fetch` は転送に従わない。Cc と Memoria の経路は転送を返さない前提 (相手側のコードは未確認) |
| 変更列の送信の並び | 要求ごとに独立して送る | 応答後の処理の 1 本のスレッドで順に送る。待ちが 256 件に達したら、警告を残して捨てる | `Services::defer` の作り。Cc が無応答だと 1 件 10 秒待つので、同じ列に並ぶほかの担当の処理も待つ |
| `GET /api/teams/:teamId/members` の並び | 並びを決めていない (表の並び) | 利用者 ID の順 | 移行済みの動作。変えていない |
| `PUT /api/tasks/:id` を使える人 | トークンの利用者も、自分が作った・担当するタスクを更新できる | 持ち主だけ。トークンの利用者は 401 `Authentication required` | 移行済みの PATCH と同じ `patchTask` を呼ぶ。トークン利用者への対応は設計書の N2 |

## ほかの担当に頼むこと

- 01: `concordia_routes.cpp` の `putMember` は、`ai:` の id かどうかより先に `role` を調べる。Node は id が先。どちらも 400 だが、`role` も誤っているときの文が違う。`parseWriteBody` の前に `team::isAiMember(user)` (`actio/team/ai_member.hpp`) を見て `team::ai_member_route_error` を返せば揃う。
- 04: リマインダーは `actio/team/notifications.hpp` の `enqueueNotificationsSafely` に渡す。AI だけに宛てた通知の扱い、二重の防止、本文の形はこの関数が持つ。

## 決めたこと

- `cpp/src/db/task_write.cpp` は `Services` を持たないので、更新の確定後に `observeTaskUpdate` を呼び、`register_team` が登録した処理が変更列へ送る。通知のリンクの付け根 `FRONTEND_URL` も、同じ登録を通して `Services::setting` から読む。
- 外部タスクの更新 (03) は `taskStatusLedgerEvent(before, after, "system")` を自分で作って `recordLedgerEvent` に渡す。委託 (06) の `sprint-decision` は 06 が JSON を作って渡す。

## 照合の道具に頼んでいること

Node 版の写しは定期処理を止められず、`CONCORDIA_URL` の代役に同期やほかの担当の要求も届く。
`cpp/parity/team_*.mjs` の `calls` は、比べる要求だけを選ぶ関数。`scripts/cpp-parity/run.mjs` がこの項目に
対応するまで、これらの suite は「外部への要求」で差 1 になる。
