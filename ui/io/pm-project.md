# プロジェクト 1 つ (`pm-project`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#pm-project`

受け取る値 (`#pm-project?名前=値`): `project`

必須パーツ:

- `pm-sync`: 外のタスクと合っているかを見て、合わせます。
- `pm-conflict-count`: 決めないと合わせられない物があるかを知ります。
- `pm-task-list`: 取り込んだタスクを探します。

## 読む

### `pm-projects.show`

プロジェクト 1 つ。段は `read`。使うパーツ: `pm-sync`

今の口: `GET /api/pm/projects/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `name` | 文字 | 必ず |
| `source` | `github` `notion` | 必ず |
| `syncIntervalMinutes` | 整数 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `pm-projects.sync-state`

外のタスクと合わせる動きの様子。段は `read`。使うパーツ: `pm-sync`

今の口: `GET /api/pm/projects/:id/sync/status`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `lastResult` | 組 (空あり) | 必ず |
| `lastResult.closed` | 整数 | 無い時がある |
| `lastResult.conflicts` | 整数 | 無い時がある |
| `lastResult.created` | 整数 | 無い時がある |
| `lastResult.errors` | 文字の並び | 無い時がある |
| `lastResult.unchanged` | 整数 | 無い時がある |
| `lastResult.updated` | 整数 | 無い時がある |
| `lastSyncedAt` | ISO 8601 の時刻 (空あり) | 無い時がある |
| `status` | `idle` `syncing` `error` | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `PM operation service unavailable`: 外のタスクと合わせる仕組みが動いていません。

### `pm-conflicts.list`

Actio と外の両方で変わり、どちらを採るか決まっていない物。段は `read`。使うパーツ: `pm-conflict-count`

今の口: `GET /api/pm/projects/:id/conflicts`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `conflicts` | 並び | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `pm-tasks.list`

プロジェクトのタスク。段は `read`。使うパーツ: `pm-task-list`

今の口: `GET /api/pm/projects/:id/tasks`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `tasks[].assignees` | 文字の並び | 必ず |
| `tasks[].dueDate` | 文字 (空あり) | 無い時がある |
| `tasks[].id` | 文字 | 必ず |
| `tasks[].milestoneName` | 文字 (空あり) | 無い時がある |
| `tasks[].priority` | `low` `medium` `high` `critical` | 必ず |
| `tasks[].status` | `open` `in_progress` `review` `closed` | 必ず |
| `tasks[].title` | 文字 | 必ず |

1 件も無い時: 「この条件のタスクはありません。」

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `pm-reminders.show`

納期の知らせの決まり。段は `read`。使うパーツ: `pm-reminders`

今の口: `GET /api/pm/projects/:id/reminders`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `dailyCheckEnabled` | 真偽 | 必ず |
| `dailyCheckTime` | 文字 | 必ず |
| `deadlineWarningDays` | 整数 | 必ず |
| `overdueCheckEnabled` | 真偽 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 行う

### `pm-projects.sync`

外のタスクと、いま合わせる。段は `write`。使うパーツ: `pm-sync`

今の口: `POST /api/pm/projects/:id/sync`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `result.closed` | 整数 | 必ず |
| `result.conflicts` | 整数 | 必ず |
| `result.created` | 整数 | 必ず |
| `result.updated` | 整数 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `PM operation service unavailable`: 外のタスクと合わせる仕組みが動いていません。
- `Invalid PM operation response`: 合わせる動きの答えを読めませんでした。少し待って、もう一度試してください。

もう合わせている途中なら「プロジェクト … は同期中です」の文を返す (文の中に ID が入るので、断りの語の一覧には書けない)。

### `pm-projects.remove`

プロジェクトを消す。段は `human`。行う前に確かめる。使うパーツ: `pm-sync`

今の口: `DELETE /api/pm/projects/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `同期中のため削除できません`: 合わせている途中なので消せません。終わってから試してください。
- `PM operation service unavailable`: 外のタスクと合わせる仕組みが動いていません。

### `pm-reminders.save`

納期の知らせの決まりを保存する。段は `write`。使うパーツ: `pm-reminders`

今の口: `PUT /api/pm/projects/:id/reminders`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `deadlineWarningDays` | 整数 | 必須 | 入力欄「納期の何日前から知らせるか」 |
| `dailyCheckTime` | 文字、5 文字まで | 必須 | 入力欄「毎日知らせる時刻」 |
| `overdueCheckEnabled` | 真偽 | 必須 | 入力欄「納期を過ぎた物も知らせる」、`{$input.overdueCheckEnabled}` |
| `dailyCheckEnabled` | 真偽 | 必須 | 入力欄「毎日知らせる」、`{$input.dailyCheckEnabled}` |
| `id` | 文字 | 必須 | `{$props.project}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid request`: 送った中身が正しくありません。入れた値を確かめてください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。

### `pm-reminders.try`

いま知らせると何が入るかを見る。だれにも送らない。段は `write`。使うパーツ: `pm-reminders`

今の口: `POST /api/pm/projects/:id/reminders/test`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `overdueCount` | 整数 | 必ず |
| `overdueTasks` | 並び | 必ず |
| `overdueTasks[].dueDate` | 文字 | 必ず |
| `overdueTasks[].id` | 文字 | 必ず |
| `overdueTasks[].title` | 文字 | 必ず |
| `warningCount` | 整数 | 必ず |
| `warningTasks` | 並び | 必ず |
| `warningTasks[].dueDate` | 文字 | 必ず |
| `warningTasks[].id` | 文字 | 必ず |
| `warningTasks[].title` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 移る先

`#pm-conflicts`、`#pm-progress`、`#pm-projects`、`#pm-task`
