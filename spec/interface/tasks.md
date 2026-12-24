---
title: タスクの API
type: interface
service: actio
domain: task-core
status: implemented
updated: 2026-12-25
---

# タスクの API

タスク、分類、つながり、コメント、追加の項目の口。だれがどのタスクを見られるかは [task-visibility.md](../feature/task-visibility.md) が正本。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## task.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面とほかのサービスが、条件に合うタスクを一ページずつ読む |
| 口 | `GET /api/tasks` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser`、`Concordia`、`Memoria` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/task_routes.cpp:73` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `scope` (query) | 文字列 | 任意 | `owned` (既定)、`assigned`。ほかの値は、見られる全部。`team_id` か `groupId` があると効かない |
| `team_id`、`groupId`、`project`、`sprint_id`、`pluginId`、`assignee` | 文字列 | 任意 | 完全一致。`team_id` はそのチームの人だけ |
| `status` | 文字列 | 任意 | `open`、`in_progress`、`blocked`、`done`、`cancelled` をコンマで並べる。`todo`、`doing` も受ける |
| `kind` | 文字列 | 任意 | `task`、`issue`、`goal`、`all` |
| `lane` | 文字列 | 任意 | `daily` か `backlog` |
| `executor_type` | 文字列 | 任意 | `human` か `ai` |
| `q`、`category` | 文字列 | 任意 | `q` は題名の一部、`category` は一つの分類 |
| `updated_since`、`due_after` | 日時 | 任意 | ISO 8601。違うと 400 |
| `dueBefore` | 日時 | 任意 | ISO 8601。**違うと、断りなく条件を捨てる** |
| `sort` | 文字列 | 任意 | `personal`、`priority`。省くと更新の新しい順 |
| `limit` | 整数 | 任意 | 1〜500。**省くと 100** |
| `cursor` | 文字列 | 任意 | 前のページの `nextCursor`。同じ `sort` で使う |
| `include` | 文字列 | 任意 | `description` だけ |
| `format` | 文字列 | 任意 | `memoria` にすると、項目の名前を Memoria に合わせて `items` で返す |
| `view` | 文字列 | 任意 | `current_sprint`。`team_id` が要る。ページに分けない |

**応答とエラー**

`tasks` の配列と `nextCursor` (最後は null)。項目は `task.read` から `requirements`、`completionEvidence`、`publicSummary` を除き、`include` が無ければ `description` も除く。`format=memoria` では `items:{ id, title, details, status, kind, creator_type, due_at, category, created_at, updated_at }[]`。`view=current_sprint` では `tasks` と `current_sprint`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `limit must be an integer between 1 and 500`、`status must be …`、`cursor is invalid …` など | 0 | 値域に合わない。query が 16 KiB を超える場合も |
| 403 | `Forbidden` | 0 | 入っていないチームの `team_id` |
| 503 | `Task list temporarily unavailable` | 1 | データベースが使えない |

一覧に出す項目とページ分けの理由は [タスク一覧の API](../feature/task-list-api.md) にある。

**Memoria は `limit` も `include` も渡さず、`nextCursor` も読まない。** そのため、受け取るのは新しい 100 件だけで、本文も入らない ([食い違い 1](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 条件に合うものが 100 件を超える | 1 ページと `nextCursor`。続きを読むと、重なりなく最後まで届く |
| `limit=0` | 400 |
| 入っていないチーム | 403 |
| 読む途中で更新が入る | 更新の新しい順では、同じタスクが二度出ることがある |

## task.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面とほかのサービスが、一つのタスクの全部の項目を読む |
| 口 | `GET /api/tasks/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者のうち、[見られる人](../feature/task-visibility.md) (持ち主、担当者、そのチームのメンバー、`admin`) |
| 副作用 | なし |
| 使う相手 | `browser`、`Concordia`、`Memoria` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/task_routes.cpp:85` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | タスクの ID |

**応答とエラー**

`task`。項目は `id`、`title`、`description`、`requirements`、`status`、`kind`、`priority`、`category`、`ownerId`、`assigneeId`、`groupId`、`projectId`、`teamId`、`lane`、`sprintId`、`carriedFromSprintId`、`source`、`sourceRef`、`creatorType`、`executorType`、`aiExecutor`、`deadline`、`deadlineSource`、`durationDays`、`storyPoints`、`estimatedMinutes`、`estimateSource`、`actualMinutes`、`blockedBy`、`isCriticalPath`、`slackDays`、`criticalPathError`、`criticalPathComputedAt`、`completionScore`、`completionEvidence`、`completedBy`、`completedAt`、`publicHidden`、`publicSummary`、`pluginId`、`pluginRef`、`pluginPayload`、`createdAt`、`updatedAt`。日時は UTC の ISO 8601。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 403 | `Forbidden` | 0 | 見られない |
| 404 | `Task not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分のタスク | 200 |
| 人の個人のタスク | 403 |
| 無い ID | 404 |

## task.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面とほかのサービスが、タスクを作る。同じ出所のタスクは一つしか作らない |
| 口 | `POST /api/tasks` |
| 版 | 1 |
| 認証と認可 | user。`teamId` を渡すときは、そのチームの人 |
| 副作用 | タスクの行を作る。チームの経路の計算をやり直し、知らせを積む |
| 使う相手 | `browser`、`Concordia`、`Memoria` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/task_routes.cpp:89` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `title` | 文字列 | 作るとき必須 | 空でない |
| `description` (`details`)、`requirements` | 文字列か null | 任意 | - |
| `status` | 文字列 | 任意 | `task.list` と同じ語 |
| `priority` | 文字列 | 任意 | `low`、`medium`、`high`、`critical` |
| `kind` | 文字列 | 任意 | `goal`、`issue`。ほかは `task` になる |
| `projectId` (`project_id`)、`groupId`、`category` | 文字列か null | 任意 | `projectId` は Concordia の符号 |
| `teamId` (`team_id`)、`assigneeId` | 文字列か null | 任意 | チームのタスクは担当者が必須で、そのチームの人 |
| `lane` | 文字列 | 任意 | `daily` か `backlog`。`daily` は期限を持てない |
| `deadline` (`due_at`) | 秒の整数、ISO 8601 か null | 任意 | 1〜9999 年 |
| `durationDays` (`duration_days`)、`storyPoints` (`story_points`) | 整数か null | 任意 | 1 以上 |
| `estimatedMinutes` | 整数か null | 任意 | 0 以上 |
| `blockedBy` (`blocked_by`) | 文字列の配列 | 任意 | 同じチームのタスク。自分は不可 |
| `source` と `sourceRef` (`source_ref`) | 文字列か null | 任意 | 二つ一緒に渡す。`source` は決まった 10 語。`sourceRef` は 1〜512 字で、絶対パスと URL は不可 |
| `executorType` (`executor_type`) | 文字列 | 任意 | `human` か `ai` |
| `aiExecutor` (`ai_executor`) | 文字列か null | 任意 | 1〜128 字。`ai` のときだけ |
| `creatorType` (`creator_type`) | 文字列 | 任意 | `ai`。ほかは `human` になる |
| `publicHidden` (`public_hidden`) | 真偽 | 任意 | - |
| `publicSummary` (`public_summary`) | 文字列か null | 任意 | 1,000 字まで |
| `pluginId`、`pluginRef` | 文字列か null | 作るときだけ | - |
| `pluginPayload` | JSON | 任意 | - |

**応答とエラー**

新しいときは 201、同じ `source` と `sourceRef` が既にあれば 200。どちらも `task` (`task.read` と同じ項目)。**200 のときは、渡した内容で書き換えない。**

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `title is required`、`source and source_ref must be provided together`、`assignee_id must be a team member` など | 0 | 値域か、項目どうしの決まりに合わない |
| 403 | `Forbidden` | 0 | 入っていないチーム |
| 409 | `source/source_ref already exists` | 0 | 同じ出所のタスクが、自分には見えない所にある |

出し直しても安全なのは、出所を付けたときだけである。ほかのサービスから作るときは必ず付ける。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `source` と `sourceRef` を付けて二度出す | 一度目は 201、二度目は 200。タスクは一つ |
| 出所を付けずに二度出す | 二つできる。応答を受け取れなかったときは、出し直さずに一覧で確かめる |
| `sprintId` を渡す | 400。スプリントへの割付は [`planning.sprint.change`](./planning.md#planningsprintchange) |

## task.update

| 項目 | 内容 |
|---|---|
| 目的 | 画面とほかのサービスが、タスクの一部を書き換える。二つの method は同じ動き |
| 口 | `PUT /api/tasks/{id}`、`PATCH /api/tasks/{id}` |
| 版 | 1 |
| 認証と認可 | 持ち主か担当者。チームのタスクは `admin` も |
| 副作用 | 渡した項目だけを書き換える。`done` で `completedAt` が入り、ほかの状態で消える |
| 使う相手 | `browser`、`Concordia`、`Memoria` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/task_routes.cpp:90` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | タスクの ID |
| `task.create` の項目 | 同じ | 任意 | 同じ。`source` が `praeforma-review` のタスクは、出所と `pluginPayload` を変えられない |

**応答とエラー**

`task`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `task.create` と同じ | 0 | 値域か、項目どうしの決まりに合わない |
| 403 | `Forbidden` | 0 | 書き換えられない |
| 404 | `Task not found` | 0 | 無い |
| 409 | `Remove the task from its sprint before changing team or lane` | 0 | スプリントに入っている |
| 409 | `source/source_ref already exists` | 0 | 出所が重なる |

版を確かめる項目が無い。Concordia は、書いた後に読み直して確かめている。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `status:"done"` | 200。`completedAt` が入る |
| 同じ要求を二度出す | 二度目も 200。結果は同じ |
| 二人が同時に別の項目を直す | 両方が残る。同じ項目は後の方が残る |

## task.delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面とほかのサービスが、タスクを消す |
| 口 | `DELETE /api/tasks/{id}` |
| 版 | 1 |
| 認証と認可 | 持ち主だけ。`admin` も消せない |
| 副作用 | タスクの行を消し、チームの経路の計算をやり直す。戻せない |
| 使う相手 | `browser`、`Memoria` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/task_routes.cpp:86` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | タスクの ID |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 403 | `Forbidden` | 0 | 人のタスク |
| 404 | `Task not found` | 0 | 無い |
| 409 | `Remove the task from its sprint before deleting it` | 0 | スプリントに入っている |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分のタスク | 200 |
| 二度目 | 404 |
| スプリントのタスク | 409。消えない |

## task.lane.change

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、チームのタスクを、日々の作業とバックログの間で移す |
| 口 | `PATCH /api/tasks/{id}/lane` |
| 版 | 1 |
| 認証と認可 | 持ち主か担当者で、そのチームの人。または `admin` |
| 副作用 | `lane` を書き換える。`daily` に戻すと期限が消える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/task_routes.cpp:92` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | タスクの ID |
| `lane` | 文字列 | 必須 | `daily` か `backlog` |
| `deadline` | `task.create` と同じ | `backlog` へはどちらか必須 | - |
| `durationDays` (`duration_days`) | 整数か null | `backlog` へはどちらか必須 | 1 以上 |

**応答とエラー**

`task`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Lane transitions are only available for team tasks`、`daily to backlog requires deadline or duration_days`、`backlog tasks in a sprint cannot move to daily` | 0 | 決まりに合わない |
| 403 | `Forbidden` | 0 | 移せない |
| 404 | `Task not found` | 0 | 無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 期限を付けて `backlog` へ | 200 |
| 期限も日数も無しで `backlog` へ | 400 |

## task.category.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面とほかのサービスが、自分の分類の名前を並べる |
| 口 | `GET /api/tasks/categories` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser`、`Concordia`、`Memoria` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/task_routes.cpp:74` |

**要求**

なし

**応答とエラー**

`items:文字列[]`。登録した名前と、終わっていない自分のタスクの分類を合わせたもの。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 登録がある | 200。重なりなし |
| 何も無い | 空の一覧 |

## task.category.register

| 項目 | 内容 |
|---|---|
| 目的 | 画面とほかのサービスが、分類の名前を登録する |
| 口 | `POST /api/tasks/categories` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | 名前を一つ足す |
| 使う相手 | `browser`、`Memoria` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/task_routes.cpp:77` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `name` | 文字列 | 必須 | 前後の空白を取って、空でない |

**応答とエラー**

201。`items` (足した後の全部)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `name required`、`Invalid category name` | 0 | 空か、使えない文字 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 新しい名前 | 201 |
| 同じ名前を二度 | 二度目も 201。名前は一つ |

## task.category.unregister

| 項目 | 内容 |
|---|---|
| 目的 | 画面とほかのサービスが、登録した名前を消す |
| 口 | `DELETE /api/tasks/categories/{name}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | 登録を消す。タスクの分類は変えない |
| 使う相手 | `browser`、`Memoria` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/task_routes.cpp:81` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `name` (path) | 文字列 | 必須 | 分類の名前 |

**応答とエラー**

`items` (消した後の全部)。使っているタスクがあれば、その名前は残る。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `Invalid category name` | 0 | 使えない文字 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 登録した名前 | 200 |
| 無い名前 | 200。何も変わらない |

## task.plugin.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、タスクの種類を足すモジュールを並べる |
| 口 | `GET /api/tasks/plugins` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/platform/info_routes.cpp:97` |

**要求**

なし

**応答とエラー**

`plugins:[]`。今はいつも空。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ログイン中 | 200 と空の一覧 |
| 匿名 | 401 |

## task.notification.list

| 項目 | 内容 |
|---|---|
| 目的 | 管理者が、Concordia などへ送る知らせの控えを見る |
| 口 | `GET /api/tasks/notifications` |
| 版 | 1 |
| 認証と認可 | `admin` |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/team/task_routes.cpp:27` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `status` (query) | 文字列 | 任意 | `pending`、`sent`、`failed`、`skipped`。既定は `failed` |

**応答とエラー**

`notifications:{ id, taskId, teamId, event, channel, dedupeKey, payload, status, attempts, lastError, createdAt, sentAt }[]`。新しい順に 200 件まで。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `status must be one of pending, sent, failed, skipped` | 0 | 値域に合わない |
| 401 | `Authentication required` | 0 | 匿名 |
| 403 | `Forbidden` | 0 | `admin` でない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 省く | 失敗したものだけ |
| `status=abc` | 400 |

## link.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、タスクや予定のつながりを両方向で読む |
| 口 | `GET /api/links/{type}/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者のうち、[見られる人](../feature/task-visibility.md) (持ち主、担当者、そのチームのメンバー、`admin`) |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/issue_routes.cpp:43` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `type` (path) | 文字列 | 必須 | `event` か `task` |
| `id` (path) | 文字列 | 必須 | 予定かタスクの ID |

**応答とエラー**

`outgoing` と `incoming`。項目は `id`、`fromType`、`fromId`、`toType`、`toId`、`linkType`、`createdBy`、`createdAt`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `invalid type` | 0 | `event` でも `task` でもない |
| 403 | `Forbidden` | 0 | 見られないタスク |
| 404 | `target not found` | 0 | 無いタスク |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| つながりがある | 200。両方向 |
| 見られないタスク | 403 |

## link.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、二つのタスクや予定をつなぐ |
| 口 | `POST /api/links` |
| 版 | 1 |
| 認証と認可 | 両方のタスクを見られる人 |
| 副作用 | つながりを作る。`blocks` と `blocked_by` は逆向きも一緒に作る |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/issue_routes.cpp:46` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `fromType`、`toType` | 文字列 | 必須 | `event` か `task` |
| `fromId`、`toId` | 文字列 | 必須 | 同じ物どうしは不可 |
| `linkType` | 文字列 | 必須 | `blocks`、`blocked_by`、`relates_to`、`duplicates` |

**応答とエラー**

200。`ok:true` と `id`。既にあれば `ok:true` と `deduped:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `invalid body`、`self-link not allowed` | 0 | 値域に合わない |
| 403 | `Forbidden` | 0 | 見られないタスク |
| 404 | `target not found` | 0 | 無いタスク |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 新しいつながり | 200 と `id` |
| 同じ要求を二度出す | 二度目は `deduped:true`。一つのまま |

## link.delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、つながりを消す |
| 口 | `DELETE /api/links/{id}` |
| 版 | 1 |
| 認証と認可 | 両方のタスクを見られる人 |
| 副作用 | つながりを一つ消す。**逆向きの行は残る** |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/issue_routes.cpp:50` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | つながりの ID |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `not found` | 0 | 無いか、見られない。区別しない |

作るときは両向きを作り、消すときは片方しか消さない ([食い違い 7](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| あるつながり | 200 |
| 二度目 | 404 |

## comment.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、タスクや予定のコメントを並べる |
| 口 | `GET /api/comments/{type}/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者のうち、[見られる人](../feature/task-visibility.md) (持ち主、担当者、そのチームのメンバー、`admin`) |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/issue_routes.cpp:44` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `type` (path) | 文字列 | 必須 | `event` か `task` |
| `id` (path) | 文字列 | 必須 | 予定かタスクの ID |

**応答とエラー**

`comments:{ id, targetType, targetId, authorId, body, replyTo, createdAt, updatedAt }[]`。古い順。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `invalid type` | 0 | `event` でも `task` でもない |
| 403 | `Forbidden` | 0 | 見られないタスク |
| 404 | `target not found` | 0 | 無いタスク |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| コメントがある | 200 |
| 見られないタスク | 403 |

## comment.create

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、コメントを書く |
| 口 | `POST /api/comments` |
| 版 | 1 |
| 認証と認可 | そのタスクを見られる人 |
| 副作用 | コメントの行を作る。購読している相手に知らせる |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/issue_routes.cpp:53` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `targetType` | 文字列 | 必須 | `event` か `task` |
| `targetId` | 文字列 | 必須 | - |
| `body` | 文字列 | 必須 | 1〜10,000 字 |
| `replyTo` | 文字列 | 任意 | 返事の元の ID。実在は確かめていない |

**応答とエラー**

200。`ok:true`、`id`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `invalid body` | 0 | 値域に合わない |
| 403 | `Forbidden` | 0 | 見られないタスク |
| 404 | `target not found` | 0 | 無いタスク |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 10,000 字 | 200 |
| 10,001 字 | 400 |
| 同じ要求を二度出す | 二つできる |

## comment.update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分のコメントを直す |
| 口 | `PATCH /api/comments/{id}` |
| 版 | 1 |
| 認証と認可 | 書いた本人だけ |
| 副作用 | 文を書き換える |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/issue_routes.cpp:54` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | コメントの ID |
| `body` | 文字列 | 必須 | 1〜10,000 字 |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `invalid body` | 0 | 値域に合わない |
| 404 | `not found or not author` | 0 | 無いか、人のコメント |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分のコメント | 200 |
| 人のコメント | 404 |

## comment.delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分のコメントを消す |
| 口 | `DELETE /api/comments/{id}` |
| 版 | 1 |
| 認証と認可 | 書いた本人だけ |
| 副作用 | コメントの行を消す |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/issue_routes.cpp:58` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | コメントの ID |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 404 | `not found or not author` | 0 | 無いか、人のコメント |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 自分のコメント | 200 |
| 二度目 | 404 |

## custom-field.definition.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、足せる項目の宣言を読む |
| 口 | `GET /api/custom-fields/definitions` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/issue_routes.cpp:61` |

**要求**

なし

**応答とエラー**

`fields:{ key, moduleId, id, label, type, target, required, options }[]`。モジュールが宣言する。今は空。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ログイン中 | 200 |
| 匿名 | 401 |

## custom-field.value.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、タスクや予定に付いた項目の値を読む |
| 口 | `GET /api/custom-fields/{type}/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者のうち、[見られる人](../feature/task-visibility.md) (持ち主、担当者、そのチームのメンバー、`admin`) |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/issue_routes.cpp:45` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `type` (path) | 文字列 | 必須 | `event` か `task` |
| `id` (path) | 文字列 | 必須 | 予定かタスクの ID |

**応答とエラー**

`values:{ id, moduleId, fieldId, targetType, targetId, value, updatedAt }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `invalid type` | 0 | `event` でも `task` でもない |
| 403 | `Forbidden` | 0 | 見られないタスク |
| 404 | `target not found` | 0 | 無いタスク |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 値がある | 200 |
| 見られないタスク | 403 |

## custom-field.value.put

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、項目の値を入れる |
| 口 | `PUT /api/custom-fields/{moduleId}/{fieldId}/{type}/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者のうち、[見られる人](../feature/task-visibility.md) (持ち主、担当者、そのチームのメンバー、`admin`) |
| 副作用 | 値の行を作るか書き換える |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/issue_routes.cpp:64` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `moduleId`、`fieldId` (path) | 文字列 | 必須 | 宣言のある項目 |
| `type` (path) | 文字列 | 必須 | `event` か `task` |
| `id` (path) | 文字列 | 必須 | 予定かタスクの ID |
| `value` | 宣言の型 | 必須 | `text`、`number`、`boolean`、`date`、`select`、`multi_select`、`json`。null は `required` でないときだけ |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `body must contain 'value'`、`unknown custom field …`、`custom field … is required` など | 0 | 宣言に合わない |
| 403 | `Forbidden` | 0 | 見られないタスク |
| 404 | `target not found` | 0 | 無いタスク |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 宣言に合う値 | 200 |
| 宣言の無い項目 | 400 |

## custom-field.value.delete

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、項目の値を消す |
| 口 | `DELETE /api/custom-fields/{moduleId}/{fieldId}/{type}/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者のうち、[見られる人](../feature/task-visibility.md) (持ち主、担当者、そのチームのメンバー、`admin`) |
| 副作用 | 値の行を消す |
| 使う相手 | なし (見つからない) |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/issue_routes.cpp:65` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `moduleId`、`fieldId` (path) | 文字列 | 必須 | 宣言のある項目 |
| `type` (path) | 文字列 | 必須 | `event` か `task` |
| `id` (path) | 文字列 | 必須 | 予定かタスクの ID |

**応答とエラー**

`ok:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `invalid type` | 0 | `event` でも `task` でもない |
| 403 | `Forbidden` | 0 | 見られないタスク |
| 404 | `target not found`、`not found` | 0 | 無いタスクか、値が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 値がある | 200 |
| 二度目 | 404 |
