---
title: 計画の API
type: interface
service: actio
domain: sprint
status: implemented
updated: 2026-12-25
---

# 計画の API

バックログ、スプリント、フェーズ、自律スプリント、Concordia との着手の確認の口。フェーズと自律スプリントは、`lib/terpsichore` を含めてビルドしたときだけある。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## planning.read

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、バックログ、グループ、スプリントを一度に読む |
| 口 | `GET /api/teams/{teamId}/planning` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/sprint_plan_routes.cpp:33` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

**応答とエラー**

`tasks` (計画に使う項目と `fingerprint`、`groupId`、`position`)、`groups:{ id, name, reason }[]`、`suggestions` (まとめられそうな二つの組)、`sprints` (`id`、`teamId`、`name`、`goal`、`startsOn`、`endsOn`、`originalEndsOn`、`cadenceDays`、`bufferEndsOn`、`status`、`capacityMinutes`、`revision`、`impact`)。**ここの日時は秒の整数で、`task.read` の ISO 8601 と違う。** 一つの時点の写しである。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| メンバー | 200 |
| 入っていない人 | 403 |
| 読んでいる間に更新が入る | 更新の前の形でそろう |

## planning.critical-path

| 項目 | 内容 |
|---|---|
| 目的 | 画面と Concordia が、チームの最も長い経路を読む |
| 口 | `GET /api/teams/{teamId}/critical-path` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser`、`Concordia` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/sprint_plan_routes.cpp:30` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

**応答とエラー**

`taskIds`、`totalDays`、`cycles`、`tasks:{ id, slackDays, earliestStart, earliestFinish, durationDays, durationSource, isCriticalPath }[]`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 依存がある | 200 |
| 依存が輪になっている | 200。`cycles` に入る |

## planning.group.create

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、タスクをまとめる |
| 口 | `POST /api/teams/{teamId}/planning/groups` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | グループを作り、選んだタスクを入れる |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/sprint_plan_routes.cpp:37` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `name`、`reason` | 文字列 | 必須 | 空でない。長さの上限あり |
| `tasks` | `{ id, fingerprint }` の配列 | 必須 | 2〜200 件。同じプロジェクト。重なり不可 |

**応答とエラー**

201。`id`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `name, reason and 2 to 200 task snapshots are required`、`タスクが重複しています`、`同じプロジェクトのタスクを選んでください` | 0 | 値域に合わない |
| 409 | `対象タスクが変更されています。再読み込みしてください` | 0 | 読んだ後にタスクが変わった。読み直す |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読んだままの `fingerprint` | 201 |
| 間にタスクが変わった | 409。何も作らない |

## planning.group.delete

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、まとめを解く |
| 口 | `DELETE /api/teams/{teamId}/planning/groups/{id}` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | グループを消す。タスクは残る |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/sprint_plan_routes.cpp:42` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `id` (path) | 文字列 | 必須 | グループの ID |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `グループが見つかりません` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| あるグループ | 200 |
| 二度目 | 404 |

## planning.order

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、バックログの並びを変える |
| 口 | `PUT /api/teams/{teamId}/planning/order` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | 並びを書き換える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/sprint_plan_routes.cpp:45` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `taskIds` | 文字列の配列 | 必須 | バックログの全部。5,000 件まで。重なり不可 |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `taskIds must …`、`タスクが重複しています` | 0 | 値域に合わない |
| 409 | `バックログが変更されています。再読み込みしてください` | 0 | 件数か中身が今と違う。読み直す |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 全部を渡す | 200 |
| 一つ足りない | 409。並びは変わらない |

## planning.sprint.create

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、スプリントを作る |
| 口 | `POST /api/teams/{teamId}/planning/sprints` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | スプリントの行を作る。状態は `planning` |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/sprint_plan_routes.cpp:48` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `name` | 文字列 | 必須 | 1〜200 字 |
| `goal` | 文字列 | 任意 | 5,000 字まで |
| `startsOn`、`endsOn`、`bufferEndsOn` | 文字列 | 必須 | YYYY-MM-DD。この順 |
| `cadenceDays` | 整数 | 必須 | 1〜366 |
| `capacityMinutes` | 整数か null | 任意 | 1 以上 |

**応答とエラー**

201。`sprint`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `開始日・締め切り・バッファ上限の順で指定してください`、`Unrecognized key: …` など | 0 | 値域に合わない |
| 409 | `「<名前>」と期間が重なります。…` | 0 | ほかのスプリントと重なる |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 重ならない期間 | 201 |
| 重なる期間 | 409 |

## planning.sprint.change

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、スプリントの目標、期間、タスクの割付を変える |
| 口 | `PATCH /api/teams/{teamId}/planning/sprints/{id}` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | スプリントかタスクの割付を変え、変更の記録を残す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/sprint_plan_routes.cpp:49` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `id` (path) | 文字列 | 必須 | スプリントの ID |
| `action` | 文字列 | 必須 | `update_goal`、`extend`、`reschedule`、`assign`、`remove`。`start` と `close` は必ず 409 |
| `revision` | 整数 | 必須 | 読んだときの版 |
| `reason` | 文字列 | 必須 | 1〜2,000 字 |
| `goal` | 文字列 | `update_goal` | 1〜5,000 字 |
| `endsOn` | 文字列 | `extend` | 今より後で、バッファの上限まで |
| `planning.sprint.create` の期間の項目 | 同じ | `reschedule` | 開始済みなら `startsOn` は変えられない |
| `taskId` | 文字列 | `assign`、`remove` | 同じチームのバックログ |

**応答とエラー**

`sprint` (新しい `revision`)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | 値域や決まりの文 | 0 | 合わない |
| 404 | `スプリントが見つかりません` | 0 | 無い |
| 409 | `計画が変更されています。再読み込みしてください` | 0 | `revision` が古い。読み直す |
| 409 | `終了したスプリントは変更できません`、`バッファ上限を超えます。…`、`割付済みのタスクです。…`、`フェーズ画面で…` | 0 | 今の状態ではできない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読んだままの `revision` | 200。`revision` が 1 増える |
| 古い `revision` | 409。変わらない |
| 同じ要求を二度出す | 二度目は 409 |

## planning.sprint.history

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、スプリントの変更の記録を読む |
| 口 | `GET /api/teams/{teamId}/planning/sprints/{id}/history` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/sprint_plan_routes.cpp:50` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `id` (path) | 文字列 | 必須 | スプリントの ID |

**応答とエラー**

`changes:{ kind, actorId, reason, beforeJson, afterJson, createdAt }[]`。`beforeJson` と `afterJson` は JSON の文字列。古い順。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `スプリントが見つかりません` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 変更がある | 200 |
| ほかのチームのスプリント | 404 |

## planning.sprint.transfer

| 項目 | 内容 |
|---|---|
| 目的 | 管理者が、あるチームのスプリントとタスクを、ほかのチームへ移す。まず試し、次に実行する |
| 口 | `POST /api/teams/planning/sprint-transfers` |
| 版 | 1 |
| 認証と認可 | この PC の持ち主か `admin` |
| 副作用 | `apply:true` のときだけ、スプリント、タスク、グループ、フェーズの記録のチームを変え、控えを残す |
| 使う相手 | なし (見つからない) |
| `waitMs` | 10000。二つのチームの行を止めて移す。今の期限は 20 秒。計った値が 10 秒を超えるなら `チェーン` へ変える |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/team/planning_routes.cpp:29` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `fromTeamId`、`toTeamId` | 文字列 | 必須 | 1〜200 字。別のチーム |
| `apply` | 真偽 | 任意 | 既定は `false` で、変えずに結果だけ返す |
| `reverseTransferId` | UUID | 任意 | 戻すときの控えの ID |

**応答とエラー**

`fromTeamId`、`toTeamId`、`dryRun`、`transferId` (移したときだけ)、`sprintIds`、`taskIds`、`groupIds`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Invalid sprint transfer` と `issues` | 0 | 値域に合わない |
| 400 | `移管元と移管先は別のチームを指定してください`、`移管記録と逆方向のチームを指定してください` | 0 | 向きが違う |
| 403 | `Forbidden` | 0 | 権限が無い |
| 404 | `チームが見つかりません (…)`、`移管の記録が見つかりません` | 0 | 無い |
| 409 | 期間の重なり、自律スプリント、グループの共有などの文 | 0 | 先にほどく |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `apply` を省く | 200、`dryRun:true`。何も変わらない |
| `apply:true` | 200 と `transferId` |
| もう戻した控えで戻す | 200。空の結果で、何も変わらない |

## planning.scrum-master.read

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、フェーズの操作を任せた相手を見る |
| 口 | `GET /api/teams/{teamId}/planning/scrum-master` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/sprint/scrum_master/role_routes.cpp:49` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

**応答とエラー**

`assignment:{ holder, delegate, assignedBy, assignedAt }` か null。`delegate` は `local-session` か `api-client`。`canManage`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 任せている | 200 |
| 任せていない | `assignment:null` |

## planning.scrum-master.assign

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、フェーズの操作を AI のセッションか API クライアントに任せる |
| 口 | `PUT /api/teams/{teamId}/planning/scrum-master` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | 任せる相手を書き換え、記録を残す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 4 KiB まで |
| コード | `cpp/areas/sprint/scrum_master/role_routes.cpp:50` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `clientId` | 文字列か null | 必須 | scope `scrum-master` の有効な鍵。null はこの PC の AI のセッション |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Unrecognized key: …`、`入力内容を確認してください…` | 0 | 値域に合わない |
| 403 | `操作できる有効なスクラムマスター用 API クライアントを指定してください` | 0 | 鍵が使えない |
| 409 | `自律モードのチームには割り当てられません。…` | 0 | 自律スプリントの間 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| null を渡す | 200 |
| 自律スプリントの間 | 409 |

## planning.scrum-master.remove

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、任せるのをやめる |
| 口 | `DELETE /api/teams/{teamId}/planning/scrum-master` |
| 版 | 1 |
| 認証と認可 | チームの leader、または `admin` |
| 副作用 | 割当を消し、記録を残す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/sprint/scrum_master/role_routes.cpp:51` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `スクラムマスターは割り当てられていません` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 任せている | 200 |
| 二度目 | 404 |

## planning.phase.read

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面と任せた相手が、フェーズの状態と判断の材料を読む |
| 口 | `GET /api/teams/{teamId}/planning/sprints/{id}/phase` |
| 版 | 1 |
| 認証と認可 | チームの人。または、見出し `X-Actio-Scrum-Master` を付けた、任せた相手 (scope `scrum-master` の鍵か、この PC の AI のセッション) |
| 副作用 | なし |
| 使う相手 | `browser`、API クライアント (scope `scrum-master`) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/sprint/terpsichore/phase_routes.cpp:127` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `id` (path) | 文字列 | 必須 | スプリントの ID |

**応答とエラー**

フェーズの状態、版、`sourceFingerprint`、材料の写し、自律スプリントの有無、`allowedToDecide`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 403 | `Forbidden`、任せた相手の断りの文 | 0 | 権限が無い |
| 404 | `スプリントが見つかりません` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| leader | 200、`allowedToDecide:true` |
| member | 200、`allowedToDecide:false` |

## planning.phase.context

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面と任せた相手が、振り返りの文と次のスプリントを書く |
| 口 | `PUT /api/teams/{teamId}/planning/sprints/{id}/phase/context` |
| 版 | 1 |
| 認証と認可 | 人のログインの leader、または任せた相手 |
| 副作用 | 材料を書き換え、版を 1 増やす |
| 使う相手 | `browser`、API クライアント (scope `scrum-master`) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 128 KiB まで |
| コード | `cpp/areas/sprint/terpsichore/phase_routes.cpp:128` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `id` (path) | 文字列 | 必須 | スプリントの ID |
| `expectedRevision` | 整数 | 必須 | 読んだときの版 |
| `sourceFingerprint` | 文字列 | 必須 | 16 進 64 字 |
| `reason` | 文字列 | 必須 | 1〜4,000 字 |
| `retrospective` | 文字列 | 必須 | 20,000 字まで |
| `nextSprintId` | 文字列か null | 必須 | 計画中の別のスプリント |

**応答とエラー**

`planning.phase.read` と同じ。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください: <項目>`、`計画中の次スプリントを選んでください` | 0 | 値域に合わない |
| 403 | 人のログインの断り、任せた相手の断り | 0 | 権限が無い |
| 409 | `対象が変更されています。再読み込みしてください`、`終了したスプリントは変更できません` | 0 | 読み直す |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読んだままの版 | 200 |
| 古い版 | 409。変わらない |

## planning.phase.decide

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面と任せた相手が、フェーズの承認、差し戻し、保留を決める |
| 口 | `POST /api/teams/{teamId}/planning/sprints/{id}/phase/decisions` |
| 版 | 1 |
| 認証と認可 | 人のログインの leader、または任せた相手 |
| 副作用 | フェーズ、スプリントの状態、判断の記録が変わる。同じ `eventId` は一度だけ効く |
| 使う相手 | `browser`、API クライアント (scope `scrum-master`) |
| `waitMs` | 10000。任せた相手が開始を承認するときだけ、Concordia の遮断の確認を 1 回 (上限 5 秒) 待つ |
| 同時に進める数 | 全体の上限に従う。本文は 128 KiB まで |
| コード | `cpp/areas/sprint/terpsichore/phase_routes.cpp:130` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `id` (path) | 文字列 | 必須 | スプリントの ID |
| `expectedRevision`、`sourceFingerprint`、`reason` | `planning.phase.context` と同じ | 必須 | 同じ |
| `eventId` | 文字列 | 必須 | 1〜200 字。呼ぶ側が決める |
| `action` | 文字列 | 必須 | 決まったフェーズの操作 (`approve`、`hold` など) |
| `taskIds` | 文字列の配列 | 任意 | 5,000 件まで |

**応答とエラー**

`planning.phase.read` と同じ。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください: <項目>` | 0 | 値域に合わない |
| 403 | 人のログインの断り、任せた相手の断り | 0 | 権限が無い |
| 409 | `Concordia が開始を遮断しました` | 1 | Concordia が止めている。解けてから |
| 409 | 古い版、保留、`eventId` の使い回しの文 | 0 | 読み直す |
| 503 | `Concordia の許可を確認できないため保留しました` | 1 | Concordia に届かない。始めずに記録だけ残す |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 同じ `eventId` で二度出す | 二度目も同じ答え。効くのは一度 |
| 任せた相手が、Concordia の遮断中に開始を承認する | 409。始まらない |
| Concordia が答えない | 5 秒で 503。始まらない |

## planning.autonomous.read

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、自律スプリントの様子を見る |
| 口 | `GET /api/teams/{teamId}/planning/autonomous-sprint` |
| 版 | 1 |
| 認証と認可 | チームの member か leader、または `admin` |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 8 KiB まで |
| コード | `cpp/areas/sprint/terpsichore/autonomous/routes.cpp:96` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

**応答とエラー**

`run` (無ければ null)、`canManage`。`run` は `id`、`teamId`、`sprintId`、`status`、`revision`、`cycle`、`stalledAfterMinutes`、`nextSprintId`、`claimId`、`taskId`、`claimedAt`、`warning`、`phase`、`progress`、`retrospective`、`tasks`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 登録がある | 200 |
| 登録が無い | `run:null` |

## planning.autonomous.enroll

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、計画中のスプリントを自律スプリントにする |
| 口 | `POST /api/teams/{teamId}/planning/autonomous-sprint` |
| 版 | 1 |
| 認証と認可 | Cernere でログインした leader か `admin`。この PC の持ち主は不可 |
| 副作用 | 自律スプリントを登録し、手動のフェーズの判断を閉じる |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 8 KiB まで |
| コード | `cpp/areas/sprint/terpsichore/autonomous/routes.cpp:97` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `sprintId` | 文字列 | 必須 | 保留していない計画中のスプリント |
| `clientId` | 文字列 | 必須 | scope `autonomous-sprint` の有効な鍵 |
| `stalledAfterMinutes` | 整数 | 任意 | 1〜10080。既定 1440 |

**応答とエラー**

201。`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください: <項目>` | 0 | 値域に合わない |
| 403 | `Cernere の人間ログインで操作してください`、鍵の断り | 0 | 権限が無い |
| 409 | `このチームには自律スプリントが登録済みです`、`保留されていない計画中のスプリントを選んでください` など | 0 | 今の状態ではできない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 計画中のスプリント | 201 |
| 二度目 | 409。登録は一つのまま |

## planning.autonomous.manage

| 項目 | 内容 |
|---|---|
| 目的 | 計画の画面が、自律スプリントを止める、着手許可を照合して外す、手動へ戻す |
| 口 | `POST /api/teams/{teamId}/planning/autonomous-sprint/{sprintId}/pause`、`POST /api/teams/{teamId}/planning/autonomous-sprint/{sprintId}/reconcile`、`POST /api/teams/{teamId}/planning/autonomous-sprint/{sprintId}/release` |
| 版 | 1 |
| 認証と認可 | Cernere でログインした leader か `admin`。この PC の持ち主は不可 |
| 副作用 | 自律スプリントの状態を変え、記録を残す。`release` は登録を消す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 8 KiB まで |
| コード | `cpp/areas/sprint/terpsichore/autonomous/routes.cpp:99` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `sprintId` (path) | 文字列 | 必須 | 登録したスプリント |
| `expectedRevision` | 整数 | 必須 | 読んだときの版 |
| `reason` | 文字列 | 必須 | 1〜2,000 字 |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください: <項目>` | 0 | 値域に合わない |
| 403 | `planning.autonomous.enroll` と同じ | 0 | 権限が無い |
| 404 | 登録が無い文 | 0 | 無い |
| 409 | 古い版、`保留中の着手許可を確認してください`、`保留し、着手許可を照合してから手動運用に戻してください` など | 0 | 順番は pause、reconcile、release |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 動いているときに `pause` | 200 |
| 止めずに `release` | 409 |

## planning.dots.read

| 項目 | 内容 |
|---|---|
| 目的 | dots が、管制する自律スプリントとタスクの状態を読む |
| 口 | `GET /api/teams/{teamId}/planning/autonomous-sprint/dots` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `autonomous-sprint`。登録のときに選んだ鍵だけ。ほかの鍵には 404 |
| 副作用 | なし |
| 使う相手 | `dots` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 8 KiB まで |
| コード | `cpp/areas/sprint/terpsichore/autonomous/routes.cpp:101` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |

**応答とエラー**

`run`。`planning.autonomous.read` と同じ項目に、`tasks:{ id, projectId, status, executorType }[]` の中身が入る。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵の問題 |
| 404 | 登録が無い文 | 0 | 無いか、別の鍵 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 登録した鍵 | 200 |
| 別の鍵 | 404 |

## planning.dots.control

| 項目 | 内容 |
|---|---|
| 目的 | dots が、方針を変える、止める、再開する、介入を記録する、着手許可を照合する |
| 口 | `POST /api/teams/{teamId}/planning/autonomous-sprint/dots/control` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `autonomous-sprint`。登録のときに選んだ鍵だけ。ほかの鍵には 404 |
| 副作用 | 自律スプリントの状態を変え、記録を残す |
| 使う相手 | `dots` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う。本文は 8 KiB まで |
| コード | `cpp/areas/sprint/terpsichore/autonomous/routes.cpp:102` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `action` | 文字列 | 必須 | `policy`、`pause`、`resume`、`intervene`、`reconcile` |
| `expectedRevision` | 整数 | 必須 | 読んだときの版 |
| `reason` | 文字列 | 必須 | 1〜2,000 字 |
| `stalledAfterMinutes` | 整数 | `policy` で必須 | 1〜10080 |
| `nextSprintId` | 文字列か null | `policy` で必須 | 今より後の計画中のスプリント |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください: <項目>` | 0 | 値域に合わない |
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵の問題 |
| 404 | 登録が無い文 | 0 | 無いか、別の鍵 |
| 409 | 古い版、`対象変更を確認し、着手許可を照合してから再開してください` など | 0 | 読み直す |

データベースだけで終わる。Concordia への委託は起こさない。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 読んだままの版で `pause` | 200。版が 1 増える |
| 古い版 | 409 |

## planning.dots.claim

| 項目 | 内容 |
|---|---|
| 目的 | dots が、一つのタスクに着手してよいかを確かめ、着手許可を受け取る |
| 口 | `POST /api/teams/{teamId}/planning/autonomous-sprint/dots/claims` |
| 版 | 1 |
| 認証と認可 | API クライアントの鍵と scope `autonomous-sprint`。登録のときに選んだ鍵だけ。ほかの鍵には 404 |
| 副作用 | 着手許可を一つ記録する。確かめられないときは警告だけを残す |
| 使う相手 | `dots` |
| `waitMs` | 10000。Concordia の遮断の確認を 1 回 (上限 5 秒) と、その前後のデータベース |
| 同時に進める数 | 全体の上限に従う。本文は 8 KiB まで |
| コード | `cpp/areas/sprint/terpsichore/autonomous/routes.cpp:103` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `teamId` (path) | 文字列 | 必須 | チームの ID |
| `expectedRevision` | 整数 | 必須 | 読んだときの版 |
| `taskId` | 文字列 | 必須 | 登録したスプリントの、着手できる AI のタスク |

**応答とエラー**

201。`claimId`、`taskId`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `入力内容を確認してください: <項目>` | 0 | 値域に合わない |
| 401・403 | [共通の表](./README.md#外部サービスの資格) | 0 | 鍵の問題 |
| 404 | 登録が無い文 | 0 | 無いか、別の鍵 |
| 409 | `Concordia が新規着手を遮断しました` | 1 | 解けてから |
| 409 | 古い版、`進行中で着手許可が未発行のループを選んでください`、`照会中に対象タスクが変更されました` など | 0 | 読み直す |
| 503 | `Concordia の許可を確認できないため保留しました` | 1 | Concordia に届かない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| Concordia が許す | 201 |
| Concordia が答えない | 5 秒で 503。許可は出ない |
| 確かめている間にタスクが変わる | 409。許可は出ない |
| 応答を受け取れない | `planning.dots.read` の `claimId` で確かめる。同じ版で出し直すと 409 |
