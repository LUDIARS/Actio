# 取り込んだタスク 1 つ (`pm-task`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#pm-task`

受け取る値 (`#pm-task?名前=値`): `project`、`task`

必須パーツ:

- `pm-task-view`: する事と納期を読みます。
- `pm-task-check`: 始める前に、書き足りない所を見つけます。

## 読む

### `pm-tasks.show`

タスク 1 つ。段は `read`。使うパーツ: `pm-task-view`

今の口: `GET /api/pm/tasks/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.task}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `assignees` | 文字の並び | 必ず |
| `description` | 文字 (空あり) | 無い時がある |
| `dueDate` | 文字 (空あり) | 無い時がある |
| `estimatedHours` | 数 (空あり) | 無い時がある |
| `externalId` | 文字 | 必ず |
| `externalUrl` | 文字 (空あり) | 無い時がある |
| `labels` | 文字の並び | 必ず |
| `milestoneName` | 文字 (空あり) | 無い時がある |
| `priority` | `low` `medium` `high` `critical` | 必ず |
| `status` | `open` `in_progress` `review` `closed` | 必ず |
| `title` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Task not found`: そのタスクは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `pm-tasks.validation`

前に確かめた、タスクの書き方の結果。段は `read`。使うパーツ: `pm-task-check`

今の口: `GET /api/pm/tasks/:id/validation`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.task}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `issues[].message` | 文字 | 必ず |
| `issues[].severity` | `error` `warning` `info` | 必ず |
| `score` | 整数 | 必ず |
| `suggestions` | 文字の並び | 必ず |
| `validatedAt` | ISO 8601 の時刻 | 必ず |

1 件も無い時: 「直す所はありません。」

断り:

- `Authentication required`: ログインしてください。
- `No validation found`: まだ確かめていません。「いま確かめる」を押してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

まだ確かめていない時は、No validation found で断る。

### `pm-tasks.commits`

タスクに関わる変更の記録。段は `read`。使うパーツ: `pm-task-evidence`

今の口: `GET /api/pm/tasks/:id/related-commits`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.task}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `affectedFiles` | 文字の並び | 必ず |
| `error` | 文字 (空あり) | 無い時がある |
| `relatedCommits[].author` | 文字 | 必ず |
| `relatedCommits[].date` | ISO 8601 の時刻 | 必ず |
| `relatedCommits[].hash` | 文字 | 必ず |
| `relatedCommits[].message` | 文字 | 必ず |

1 件も無い時: 「関わる変更は見つかりません。」

断り:

- `Authentication required`: ログインしてください。
- `Task not found`: そのタスクは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

GitHub を読むので、時間がかかる。

### `pm-tasks.tests`

タスクに当たるテスト。段は `read`。使うパーツ: `pm-task-evidence`

今の口: `GET /api/pm/tasks/:id/test-coverage`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.task}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `error` | 文字 (空あり) | 無い時がある |
| `testCoverage` | `found` `missing` `unknown` | 必ず |
| `testFiles` | 文字の並び | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Task not found`: そのタスクは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

GitHub を読むので、時間がかかる。

## 行う

### `pm-tasks.validate`

タスクの書き方を確かめ、結果を残す。段は `write`。使うパーツ: `pm-task-check`

今の口: `POST /api/pm/tasks/:id/validate`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.task}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `score` | 整数 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Task not found`: そのタスクは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 移る先

`#pm-project`
