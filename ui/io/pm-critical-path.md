# 遅れると全体が遅れるタスク (`pm-critical-path`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#pm-critical-path`

受け取る値 (`#pm-critical-path?名前=値`): `project`

必須パーツ:

- `pm-critical-path`: 先に手を付けるタスクを見つけます。

## 読む

### `pm-report.critical-path`

遅れると全体が遅れるタスクのつながり。段は `read`。使うパーツ: `pm-critical-path`

今の口: `GET /api/pm/projects/:id/analytics/critical-path`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `path[].assignee` | 文字 (空あり) | 無い時がある |
| `path[].estimatedDays` | 数 | 必ず |
| `path[].status` | `open` `in_progress` `review` `closed` | 必ず |
| `path[].taskId` | 文字 | 必ず |
| `path[].title` | 文字 | 必ず |
| `projectedCompletionDate` | 文字 (空あり) | 無い時がある |
| `riskLevel` | `low` `medium` `high` `critical` | 必ず |
| `totalEstimatedDays` | 数 | 必ず |

1 件も無い時: 「つながりのあるタスクはありません。」

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 移る先

`#pm-bugs`、`#pm-critical-path`、`#pm-progress`、`#pm-project`、`#pm-split`、`#pm-task`
