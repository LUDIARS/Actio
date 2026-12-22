# 05 team — 決めた違いと未決事項

## Node と違う所

| 場所 | Node | C++ | 理由 |
|---|---|---|---|
| 期限の珍しい書き方 | `Date.parse` が読める `Dec 31, 2026`、`2026-12-31  18:00` (空白が続く) なども受ける | 400 `Invalid deadline` | 年月日と時刻を数字で書く形だけを読む (`js_date.hpp`)。読める形では Node と同じ時刻になる |
| Cc・Memoria への送信のリダイレクト | `fetch` の既定で 3xx の転送先へ進む | 3xx は「届かない」として扱う | `portus::fetch` は転送に従わない。Cc と Memoria の経路は転送を返さない前提 (相手側のコードは未確認) |
| 変更列の送信の並び | 要求ごとに独立して送る | 応答後の処理の 1 本のスレッドで順に送る。待ちが 256 件に達したら、警告を残して捨てる | `Services::defer` の作り。Cc が無応答だと 1 件 10 秒待つので、同じ列に並ぶほかの担当の処理も待つ |
| `GET /api/teams/:teamId/members` の並び | 並びを決めていない (表の並び) | 利用者 ID の順 | 移行済みの動作。変えていない |
| `PUT /api/tasks/:id` を使える人 | トークンの利用者も、自分が作った・担当するタスクを更新できる | 持ち主だけ。トークンの利用者は 401 `Authentication required` | 移行済みの PATCH と同じ `patchTask` を呼ぶ。トークン利用者への対応は設計書の N2 |
| `POST /api/teams/planning/sprint-transfers` の入力の誤り | `issues` は zod の配列 | `code`・`path`・`message` だけの配列 | Z1。status と `error` は同じ |
| 期限前の通知を積む順 | 決めていない (索引の順) | 期限の近い順 | 同じ周期で配送する順が決まる |
| 同期の `CONCORDIA_URL` 未設定の警告 | チームとプロジェクトで 1 行ずつ | まとめて 1 行 | 動作は同じ (何もしない) |

## 写した Node の動作で、不具合に見えるもの

| 場所 | 動作 |
|---|---|
| `notifications/tick.ts` の `notifyBeforeMinutes` | 期限の近いタスクを持つチームの設定が 1 つでも壊れていると例外になり、その周期は検出も配送も止まる。直るまで毎分くり返す。C++ では `task_notify.cpp` の `notifyBeforeMinutes` を直せば変えられる |
| `team/cc-sync.ts` | 応答から消えたチームの行はそのまま残る (プロジェクトは `removed_at` が付く) |

## ほかの担当に頼むこと

- 01: `concordia_routes.cpp` の `putMember` は、`ai:` の id かどうかより先に `role` を調べる。Node は id が先。どちらも 400 だが、`role` も誤っているときの文が違う。`parseWriteBody` の前に `team::isAiMember(user)` (`actio/team/ai_member.hpp`) を見て `team::ai_member_route_error` を返せば揃う。
- 04: リマインダーは `actio/team/notifications.hpp` の `enqueueNotificationsSafely` に渡す。AI だけに宛てた通知の扱い、二重の防止、本文の形はこの関数が持つ。

## 決めたこと

- `cpp/src/db/task_write.cpp` は `Services` を持たないので、更新の確定後に `observeTaskUpdate` を呼び、`register_team` が登録した処理が変更列へ送る。通知のリンクの付け根 `FRONTEND_URL` も、同じ登録を通して `Services::setting` から読む。
- 外部タスクの更新 (03) は `taskStatusLedgerEvent(before, after, "system")` を自分で作って `recordLedgerEvent` に渡す。委託 (06) の `sprint-decision` は 06 が JSON を作って渡す。
- 期限の文字列は `cpp/src/db/js_date.hpp` が Node の `Date.parse` と同じ時刻に読む。日付だけなら UTC、オフセットの無い時刻はプロセスの TZ (`TZ`、無ければ PC の設定)。DB のセッションの TZ は使わない。タスクの期限は `taskDeadline` (秒まで、数値は Unix 秒)、外部タスク (03) は `jsDate` (ミリ秒まで、数値はミリ秒)。
- スプリント移管と集計の権限 (持ち主か管理者、ループバックか管理者) は、01 の `localOwnerOrAdmin`・`loopbackOrAdmin` と同じ条件を `planning_routes.cpp` に直接書いた。#152 が入ったら関数に置き換える。
- `team/cc-project-backfill-plan.ts` は移していない。使うのは 1 回だけ流す `scripts/cc-project-backfill.ts` で、バックエンドの経路や定期処理ではない。

## 切り替えのときに気を付けること

- Node と C++ の定期処理を同時に動かすと、送信箱の同じ行を両方が送る (二重の通知)。検出は `dedupe_key` で 1 件になる。チームとプロジェクトの同期は同じ内容の upsert なので害は小さいが、Cc への要求は 2 倍になる。
- 相手が無応答だと、1 件・1 範囲ごとに 10 秒待つ。停止の合図が来たら、待っている送信を打ち切って残りを送らずに終わる。どちらも `pending` のまま試行回数を増やさないので、次に起動した側が送る。打ち切る直前に相手へ届いていた 1 件は、もう一度届くことがある (Node も送信中に止めると同じ)。
