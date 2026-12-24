---
title: 外部のタスク管理との連携 API
type: interface
service: actio
domain: project-management
status: draft
updated: 2026-12-25
---

# 外部のタスク管理との連携 API

GitHub と Notion の課題を写し、直し、書き戻す口。ログイン済みの利用者は、だれでもどのプロジェクトも使える ([task-visibility.md](../feature/task-visibility.md) の 5 節)。`ACTIO_PM_NODE_PORT` があるときだけ、同期、同期の状態、削除を Node の版へ中継する。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## pm.project.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面と Concordia が、連携しているプロジェクトを並べる |
| 口 | `GET /api/pm/projects` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser`、`Concordia` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:37` |

**要求**

なし

**応答とエラー**

`projects` の配列。項目は `id`、`name`、`source`、`sourceConfig` (鍵の代わりに `hasToken`)、`syncIntervalMinutes`、`lastSyncedAt`、`lastSyncResult`、`reminderSettings`、`ownerId`、`createdAt`、`updatedAt`。鍵は返さない。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 登録がある | 200。鍵は `hasToken` だけ |
| 匿名 | 401 |

## pm.project.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、連携するプロジェクトを登録する |
| 口 | `POST /api/pm/projects` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | プロジェクトの行を作る。鍵は暗号にして保存する |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/routes.cpp:96` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `name` | 文字列 | 必須 | 1〜200 字 |
| `source` | 文字列 | 必須 | `github` か `notion` |
| `sourceConfig` | オブジェクト | 必須 | GitHub は `owner`、`repo`、`token`。Notion は `databaseId`、`token`。ほかの項目は不可 |
| `syncIntervalMinutes` | 整数 | 任意 | 1〜1440。既定 15 |

**応答とエラー**

201。プロジェクト。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Invalid request`、`sourceConfig が不正です: …`、`sourceConfig.token は必須です` | 0 | 値域に合わない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい設定 | 201。外部へはまだつながない |
| 同じ要求を二度出す | 二つできる |

## pm.project.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、一つのプロジェクトを読む |
| 口 | `GET /api/pm/projects/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:39` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

プロジェクト。`pm.project.list` と同じ項目。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Project not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ある ID | 200 |
| 無い ID | 404 |

## pm.project.update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、名前、設定、間隔を変える |
| 口 | `PUT /api/pm/projects/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | 渡した項目だけを書き換える。`token` を省くと前の鍵を残す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:40` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |
| `name`、`sourceConfig`、`syncIntervalMinutes` | `pm.project.create` と同じ | 任意 | 同じ。`source` は変えられない |

**応答とエラー**

プロジェクト。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `pm.project.create` と同じ | 0 | 値域に合わない |
| 404 | `Project not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `name` だけ | 200。鍵は残る |
| `token` を空にする | 400 |

## pm.project.delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、プロジェクトと写したタスクを消す |
| 口 | `DELETE /api/pm/projects/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | プロジェクトと写しを消す。外部の課題は変えない |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/routes.cpp:71` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

`deleted` (消した ID)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Project not found` | 0 | 無い |
| 409 | `同期中のため削除できません` | 1 | 同期が終わってから |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 同期していない | 200 |
| 同期中 | 409。消えない |

## pm.task.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、写したタスクを並べる |
| 口 | `GET /api/pm/projects/{id}/tasks` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:43` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

`tasks` の配列。項目は `id`、`projectId`、`externalId`、`externalUrl`、`title`、`description`、`status`、`priority`、`assignees`、`labels`、`dueDate`、`milestoneExternalId`、`milestoneName`、`estimatedHours`、`blockedBy`、`descriptionHash`、`dirtyFlag`、`localUpdatedAt`、`externalUpdatedAt`、`lastSyncedAt`、`createdAt`、`updatedAt`。

件数の上限が無く、`description` の全文も入る ([食い違い 5](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 写しがある | 200。全部を返す |
| 無い ID | 200 と空の一覧 |

## pm.conflict.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、まだ片づいていない、手元と外部の食い違いを並べる |
| 口 | `GET /api/pm/projects/{id}/conflicts` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:44` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

`conflicts:{ id, taskId, projectId, localVersion, externalVersion, baseVersion, resolution, resolvedData, status, createdAt, resolvedAt }[]`。`status` が `pending` のものだけ。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 食い違いがある | 200 |
| 無い ID | 200 と空の一覧 |

## pm.conflict.resolve

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、人の選んだ内容で食い違いを片づける |
| 口 | `POST /api/pm/conflicts/{id}/resolve` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | タスクを書き換え、食い違いを解決済みにする。外部と違えば、次の同期で書き戻す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:45` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 食い違いの ID |
| `resolution` | 文字列 | 必須 | `force_external`、`keep_local`、`manual` |
| `resolvedData` | オブジェクト | `manual` で必須 | 変える項目だけ |

**応答とエラー**

`message`、`conflictId`、`resolution`、`resolvedData`、`dirty`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Invalid request`、`manual では resolvedData が必要です`、`resolvedData が不正です` | 0 | 値域に合わない |
| 404 | `Conflict not found` | 0 | 無い |
| 409 | `このコンフリクトは解決済みです` | 0 | もう片づいた |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `keep_local` | 200、`dirty:true` |
| 二度目 | 409 |

## pm.conflict.auto-merge

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、項目ごとの突き合わせで決まらない所を LLM に案を出させ、片づける |
| 口 | `POST /api/pm/conflicts/{conflictId}/auto-merge` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | タスクを書き換え、食い違いを解決済みにする。失敗したら `manual` として残す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| `timeoutMs` | 90000。`compare` 5 秒、`propose` 60 秒、`apply` 10 秒に、余裕の 15 秒 |
| `retainMs` | 3600000 |
| `durable` | `true` |
| `cancel` | `cooperative`。`apply` を始めたら最後まで進める |
| 同時に進める数 | 食い違いごとに 1。サービス全体で 4 |
| コード | `cpp/areas/pm/routes.cpp:110` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `conflictId` (path) | 文字列 | 必須 | 食い違いの ID |

### チェーンの形

```text
pm.conflict.auto-merge
├─ compare                    項目ごとに突き合わせる
├─ propose   after compare    決まらない項目の案を LLM に出させる
└─ apply     after propose    案を確かめて、タスクに書く
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 (上限) |
|---|---|---|---|---|---|---|
| `compare` | - | 必須 | `decided:文字列[], open:文字列[]` (項目の名前) | なし | 自分 | 0.1 秒 (5 秒) |
| `propose` | `compare` | 必須。`open` が空なら `skipped` | `resolvedData` | `provider-unavailable` (再試行可)、`provider-invalid-answer` (再試行可)。残る副作用は無い | LLM の提供元 (子のチェーンではない) | 計っていない (60 秒) |
| `apply` | `propose` | 必須 | `resolution, dirty` | `conflict-resolved` (再試行不可)。`effect` は `none` | 自分 | 0.1 秒 (10 秒) |

- 深さは 2、単位の数は 4。
- `propose` の結果は案である。`apply` が終わるまで、確定した内容として扱わない。

### 応答とエラー

`message`、`conflictId`、`resolution`、`resolvedData`、`dirty`。`pending` の間は `data` を入れない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Conflict not found` | 0 | 無い |
| 409 | `このコンフリクトは解決済みです` | 0 | もう片づいた |
| 503 | `LLM マージの提供元が未設定です。手動で解決してください` | 0 | 設定が無い。受け付けない |
| `CHAIN_BUSY` | - | 1 | 同時に進める数の上限。時間を置いて、同じ要求を出し直す |

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 項目ごとに決まる | 規定時間内に `succeeded`。`propose` は `skipped` |
| LLM に 20 秒かかる | 1 秒で `pending`。終わりが push で届く |
| LLM が失敗する | `propose` と根が `failed`。食い違いは残り、手で片づけられる |
| 待っている間に人が片づける | `apply` が `conflict-resolved` で `failed`。人の結果が残る |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 同じ `POST`。終わるまで答えない。期限 90 秒 |
| 今の相手 | 画面だけ。設定の画面の中の操作 |
| 変わること | 1 秒で最初の結果が見える。503 が `propose` の失敗として届く |
| 並べて動かす間 | 画面を替えるまで今の口を残す。消すときは、持ち主の了承を得る |

## pm.reminder.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、期限の知らせの設定を読む |
| 口 | `GET /api/pm/projects/{id}/reminders` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:48` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

`deadlineWarningDays`、`dailyCheckEnabled`、`dailyCheckTime`、`overdueCheckEnabled`。保存が無ければ 3、`true`、09:00、`true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Project not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 保存が無い | 既定の値 |
| 無い ID | 404 |

## pm.reminder.update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、期限の知らせの設定を変える |
| 口 | `PUT /api/pm/projects/{id}/reminders` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | 設定を書き換える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:49` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |
| `deadlineWarningDays` | 整数 | 必須 | 0〜30 |
| `dailyCheckEnabled`、`overdueCheckEnabled` | 真偽 | 必須 | - |
| `dailyCheckTime` | 文字列 | 必須 | HH:MM |

**応答とエラー**

変えた後の設定。四つを全部渡す。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Invalid request` | 0 | 値域に合わない |
| 404 | `Project not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 四つを渡す | 200 |
| 一つ省く | 400。変わらない |

## pm.reminder.preview

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、今の設定で何が知らされるかを確かめる。何も送らない |
| 口 | `POST /api/pm/projects/{id}/reminders/test` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:52` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

`message`、`settings`、`warningCount`、`overdueCount`、`warningTasks`、`overdueTasks`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Project not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 期限の近いタスクがある | 200 と一覧 |
| 無い ID | 404 |

## pm.analytics.critical-path

| 項目 | 内容 |
|---|---|
| 目的 | 画面と Concordia が、最も長い経路を見る |
| 口 | `GET /api/pm/projects/{id}/analytics/critical-path` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser`、`Concordia` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:53` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

`path:{ taskId, title, estimatedDays, status, assignee }[]`、`totalEstimatedDays`、`projectedCompletionDate`、`riskLevel`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 写しがある | 200 |
| 無い ID | 200 と空の数字。`report` は 404 |

## pm.analytics.decomposition

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、分けたほうがよいタスクを見る |
| 口 | `GET /api/pm/projects/{id}/analytics/decomposition` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:54` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

`recommendations:{ taskId, title, reason, estimatedHours, dependencyCount, onCriticalPath }[]`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 写しがある | 200 |
| 無い ID | 200 と空の数字。`report` は 404 |

## pm.analytics.progress

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、進み具合と見込みを見る |
| 口 | `GET /api/pm/projects/{id}/analytics/progress` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/routes.cpp:116` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

`projectId`、`totalTasks`、`completedTasks`、`completionRate`、`projectedCompletionDate`、`tasksByStatus`、`tasksByPriority`、`forecast:{ windowDays, projectedCompletionDate, assignees }`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 写しがある | 200 |
| 無い ID | 200 と空の数字。`report` は 404 |

## pm.analytics.gompertz

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、不具合の収束の見込みを見る |
| 口 | `GET /api/pm/projects/{id}/analytics/gompertz` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/routes.cpp:119` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

`projectId`、`generatedAt`、`totalBugsFound`、`totalBugsFixed`、`estimatedTotalBugs`、`convergenceDate`、`confidenceLevel`、`dataPoints:{ date, cumulativeFound, cumulativeFixed, predicted }[]`。記録が 3 日分に足りないと `message` が付く。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 写しがある | 200 |
| 無い ID | 200 と空の数字。`report` は 404 |

## pm.analytics.report

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、四つの分析をまとめて見る |
| 口 | `GET /api/pm/projects/{id}/analytics/report` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/routes.cpp:122` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

`projectId`、`generatedAt`、`progress`、`criticalPath`、`decomposition`、`gompertz`。それぞれ上の口と同じ形。前の結果の控えがあれば、同期の間隔の分だけそれを返す。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Project not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 写しがある | 200 |
| 無い ID | 404 |

## pm.task.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、写した一つのタスクを読む |
| 口 | `GET /api/pm/tasks/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:55` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 写したタスクの ID |

**応答とエラー**

タスク。`pm.task.list` と同じ項目。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Task not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ある ID | 200 |
| 無い ID | 404 |

## pm.task.update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、写したタスクを手元で直す。外部へは次の同期で書く |
| 口 | `PUT /api/pm/tasks/{taskId}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | タスクを書き換え、`dirtyFlag` を立てる。履歴を残す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/routes.cpp:97` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `taskId` (path) | 文字列 | 必須 | 写したタスクの ID |
| `title` | 文字列 | 任意 | - |
| `description`、`dueDate` | 文字列か null | 任意 | - |
| `status` | 文字列 | 任意 | `open`、`in_progress`、`review`、`closed` |
| `priority` | 文字列 | 任意 | `low`、`medium`、`high`、`critical` |
| `assignees`、`labels`、`blockedBy` | 文字列の配列 | 任意 | それぞれ 100 件、200 件、200 件まで。各 200 字まで |
| `estimatedHours` | 数か null | 任意 | 0〜10,000 |

**応答とエラー**

タスク。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Invalid request` と `issues` | 0 | 値域に合わない |
| 404 | `Task not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `title` を変える | 200。`dirtyFlag` が立つ |
| 知らない項目 | 400 |

## pm.task.history

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、写したタスクの変わり方を見る |
| 口 | `GET /api/pm/tasks/{id}/history` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:56` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 写したタスクの ID |

**応答とエラー**

`history:{ id, taskId, changeType, changedFields, snapshotData, detectedAt }[]`。新しい順。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 変わった | 200 |
| 無い ID | 200 と空の一覧 |

## pm.task.validation.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、いちばん新しい点検の結果を読む |
| 口 | `GET /api/pm/tasks/{id}/validation` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:57` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 写したタスクの ID |

**応答とエラー**

`id`、`taskId`、`score`、`issues:{ type, message, severity }[]`、`suggestions`、`relatedCommits`、`testFiles`、`validatedAt`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `No validation found` | 0 | まだ点検していない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 点検した | 200 |
| 点検していない | 404 |

## pm.task.validate

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、タスクの書き方を決まった規則で点検する |
| 口 | `POST /api/pm/tasks/{id}/validate` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | 点検の結果を一行残す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/pm_routes.cpp:58` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 写したタスクの ID |

**応答とエラー**

`taskId`、`validatedAt`、`score`、`issues`、`suggestions`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Task not found` | 0 | 無い |

データベースと計算だけで終わる。LLM も GitHub も呼ばない。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 説明の無いタスク | 200。`issues` に入る |
| 無い ID | 404 |

## pm.task.related-commits

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、タスクに関わる commit と、変えたファイルを見る |
| 口 | `GET /api/pm/tasks/{taskId}/related-commits` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| `timeoutMs` | 120000。20 秒、60 秒、30 秒に、余裕の 10 秒 |
| `retainMs` | 3600000 |
| `durable` | `false`。読むだけなので、消えたら新しい `chain` でやり直せる |
| `cancel` | `cooperative` |
| 同時に進める数 | タスクごとに 1。サービス全体で 4 |
| コード | `cpp/areas/pm/routes.cpp:98` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `taskId` (path) | 文字列 | 必須 | 写したタスクの ID |

### チェーンの形

```text
pm.task.related-commits
├─ search                    課題に触れた commit を探す (20 件まで)
├─ commits   after search    commit ごとに、変えたファイルを読む
└─ tests     after commits   リポジトリのファイルの一覧と突き合わせる
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 (上限) |
|---|---|---|---|---|---|---|
| `search` | - | 必須 | `commits:{ hash, message, … }[]` | `source-unsupported` (再試行不可)、`source-unavailable` (再試行可)、`source-rate-limited` (再試行可) | GitHub | 計っていない (20 秒) |
| `commits` | `search` | 必須 | `affectedFiles:文字列[], read:整数` | `source-unavailable` (再試行可) | GitHub。20 件まで、4 件ずつ並べて読む | 計っていない (60 秒) |
| `tests` | `commits` | 任意 | `testFiles:文字列[], testCoverage` | `source-unavailable` (再試行可) | GitHub (2 回) | 計っていない (30 秒) |

- 深さは 2、単位の数は 4。commit ごとには単位を作らず、読めた数を `read` に入れる。
- どの単位も残る副作用は無い。
- `tests` が失敗しても、関連する commit は使える。

### 応答とエラー

`taskId`、`relatedCommits`、`affectedFiles`。 `pending` の間は `data` を入れない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Task not found` | 0 | 無い |
| `CHAIN_BUSY` | - | 1 | 同時に進める数の上限。時間を置いて、同じ要求を出し直す |

今の二つの口は、同じ読み取りをそれぞれ最初から行う。チェーンでは同じ木を使い、同じタスクの進行中の `chain` があればそれを返す。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| commit が 1 件 | 規定時間内か、`pending` の後に `succeeded` |
| commit が 20 件 | 1 秒で `pending`。`search`、`commits`、`tests` の順に push で届く |
| GitHub が途中で失敗する | `commits` と根が `failed`。`search` の結果は残る |
| Notion のプロジェクト | `search` が `source-unsupported` で `failed` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 同じ `GET`。終わるまで答えない。口の期限は 120 秒だが、1 件 30 秒を最大 23 回続けて待つので、最悪は 690 秒になる |
| 今の相手 | 画面だけ |
| 変わること | 失敗が 200 と `error` ではなく、単位の `failed` で届く |
| 並べて動かす間 | 画面を替えるまで今の口を残す |

## pm.task.test-coverage

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、変えたファイルに対応するテストがあるかを見る |
| 口 | `GET /api/pm/tasks/{taskId}/test-coverage` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| `timeoutMs` | 120000。20 秒、60 秒、30 秒に、余裕の 10 秒 |
| `retainMs` | 3600000 |
| `durable` | `false`。読むだけなので、消えたら新しい `chain` でやり直せる |
| `cancel` | `cooperative` |
| 同時に進める数 | タスクごとに 1。サービス全体で 4 |
| コード | `cpp/areas/pm/routes.cpp:104` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `taskId` (path) | 文字列 | 必須 | 写したタスクの ID |

### チェーンの形

```text
pm.task.test-coverage
├─ search                    課題に触れた commit を探す (20 件まで)
├─ commits   after search    commit ごとに、変えたファイルを読む
└─ tests     after commits   リポジトリのファイルの一覧と突き合わせる
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 (上限) |
|---|---|---|---|---|---|---|
| `search` | - | 必須 | `commits:{ hash, message, … }[]` | `source-unsupported` (再試行不可)、`source-unavailable` (再試行可)、`source-rate-limited` (再試行可) | GitHub | 計っていない (20 秒) |
| `commits` | `search` | 必須 | `affectedFiles:文字列[], read:整数` | `source-unavailable` (再試行可) | GitHub。20 件まで、4 件ずつ並べて読む | 計っていない (60 秒) |
| `tests` | `commits` | 任意 | `testFiles:文字列[], testCoverage` | `source-unavailable` (再試行可) | GitHub (2 回) | 計っていない (30 秒) |

- 深さは 2、単位の数は 4。commit ごとには単位を作らず、読めた数を `read` に入れる。
- どの単位も残る副作用は無い。
- `tests` が失敗しても、関連する commit は使える。

### 応答とエラー

`taskId`、`testFiles`、`testCoverage` (`found`、`missing`、`unknown`)。 `pending` の間は `data` を入れない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Task not found` | 0 | 無い |
| `CHAIN_BUSY` | - | 1 | 同時に進める数の上限。時間を置いて、同じ要求を出し直す |

今の二つの口は、同じ読み取りをそれぞれ最初から行う。チェーンでは同じ木を使い、同じタスクの進行中の `chain` があればそれを返す。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| commit が 1 件 | 規定時間内か、`pending` の後に `succeeded` |
| commit が 20 件 | 1 秒で `pending`。`search`、`commits`、`tests` の順に push で届く |
| GitHub が途中で失敗する | `commits` と根が `failed`。`search` の結果は残る |
| Notion のプロジェクト | `search` が `source-unsupported` で `failed` |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 同じ `GET`。終わるまで答えない。口の期限は 120 秒だが、1 件 30 秒を最大 23 回続けて待つので、最悪は 690 秒になる |
| 今の相手 | 画面だけ |
| 変わること | 失敗が 200 と `error` ではなく、単位の `failed` で届く |
| 並べて動かす間 | 画面を替えるまで今の口を残す |

## pm.project.sync

### 基本

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、外部のタスク管理と手元を、今すぐそろえる |
| 口 | `POST /api/pm/projects/{id}/sync`、`/ws pm.sync` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | 手元のタスクを作り、書き換え、外部の課題へ手元の変更を書く。食い違いを記録する。担当者へ知らせを積む |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| `timeoutMs` | 900000。`external-read` 300 秒、`reconcile` 30 秒、`writeback` 540 秒、`record` 10 秒に、余裕の 20 秒 |
| `retainMs` | 3600000 |
| `durable` | `true` |
| `cancel` | `cooperative`。`writeback` は、送っている 1 件を終えてから止まる |
| 同時に進める数 | プロジェクトごとに 1。サービス全体で 2 |
| コード | `cpp/areas/pm/routes.cpp:63` |

### 要求

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path か payload) | 文字列 | 必須 | プロジェクトの ID |

### チェーンの形

```text
pm.project.sync
├─ external-read                     外部の課題を全部読む
├─ milestones                        期限の区切りを読む (GitHub だけ)
├─ reconcile   after external-read   突き合わせて、手元に書く
├─ writeback   after reconcile       手元の変更を外部へ書く
└─ record      after writeback       結果を残し、知らせを積む
```

| 単位 | `after` | 必須 | 結果 | 失敗の理由 | 実行する所 | 目安の時間 (上限) |
|---|---|---|---|---|---|---|
| `external-read` | - | 必須 | `items:整数, pages:整数` | `source-unavailable` (再試行可)、`source-unauthorized` (再試行不可)、`source-rate-limited` (再試行可)、`unit-limit` (100 ページを超えた) | GitHub か Notion | 計っていない (300 秒) |
| `milestones` | - | 任意。GitHub のほかは `skipped` | `items:整数` | `source-unavailable` (再試行可) | GitHub | 計っていない (60 秒) |
| `reconcile` | `external-read` | 必須 | `created, updated, closed, unchanged, conflicts:整数` | `store-unavailable` (再試行可)。`effect` は `none` | 自分 | 計っていない (30 秒) |
| `writeback` | `reconcile` | 任意 | `sent:整数, failed:整数, errors:{ externalId, message }[]` (100 件まで) | `source-unavailable` (再試行可)。`effect` は `partial` | GitHub か Notion。1 件ずつ | 計っていない (540 秒) |
| `record` | `writeback` | 必須 | `lastSyncedAt` | `store-unavailable` (再試行可) | 自分 | 計っていない (10 秒) |

- 深さは 2、単位の数は 6。課題ごとには単位を作らず、数で返す。
- `external-read` が失敗したら、`milestones` を止める。
- `writeback` は、1 件の失敗で止めない。時間が足りなければ残りを次の同期に回し、`failed` に数える。
- `reconcile` が終われば、手元の内容は使ってよい。

### 応答とエラー

`result:{ created, updated, closed, unchanged, conflicts, errors, attemptedAt, finishedAt }`、`lastSyncedAt`。`pending` の間は `data` を入れない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Project not found` | 0 | 無い |
| 409 | `プロジェクト <id> は同期中です` | 1 | 前の同期が終わってから。チェーンでは `CHAIN_BUSY` |
| 502・503 | 中継先の失敗の文 | 1 | `ACTIO_PM_NODE_PORT` があるときだけ |

今は全体の期限が無い。口に書いた 120 秒は、データベースを待つ期限にしか効かず、外部へは 1 要求 30 秒を、ページと書き戻しの数だけ続けて待つ ([食い違い 2](./README.md#今の実装との食い違い))。

### 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 変わりが無い小さいプロジェクト | 規定時間内に `succeeded` |
| 課題が 500 件 | 1 秒で `pending`。`external-read`、`reconcile`、`writeback`、`record` の順に push で届く |
| 書き戻しが 3 件のうち 1 件失敗する | `writeback` は `succeeded`、`failed:1`。残りは書けている。失敗した分は次の同期でまた書く |
| 外部が答えない | `external-read` と根が `failed`、`effect:none`。手元は変わらない |
| 途中でサービスが再起動する | 根は `interrupted`。`effect` は、`writeback` の前なら `committed` か `none`、途中なら `unknown`。次の同期でそろう |

### 切り替え

| 項目 | 内容 |
|---|---|
| 今の口 | 同じ `POST` と、WebSocket の `pm.sync`。終わるまで答えない |
| 今の相手 | 画面だけ。定期の同期は、口を通らずサービスの中で動く |
| 変わること | 1 秒で受付が返る。外部の失敗が、200 と `errors` ではなく単位の `failed` で届く。全体の期限が付く |
| 並べて動かす間 | 画面を替えるまで今の口を残す。消すときは、持ち主の了承を得る |

## pm.project.sync-status

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、同期が動いているかと、前の結果を見る |
| 口 | `GET /api/pm/projects/{id}/sync/status` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/pm/routes.cpp:68` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | プロジェクトの ID |

**応答とエラー**

`projectId`、`lastSyncedAt`、`status` (`idle`、`syncing`、`error`)、`lastResult`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `Project not found` | 0 | 無い |

チェーンへ変えた後も、前の結果を読む口として残す。`status` は業務の状態で、チェーンの単位の状態ではない。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 同期中 | `syncing` |
| 前の同期に失敗が残る | `error` |
