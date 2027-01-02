# 進み具合 (`pm-progress`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#pm-progress`

受け取る値 (`#pm-progress?名前=値`): `project`

必須パーツ:

- `pm-progress`: このままで、いつ終わるかを知ります。

## 読む

### `pm-report.progress`

進み具合と、終わりの見込み。段は `read`。使うパーツ: `pm-progress`

今の口: `GET /api/pm/projects/:id/analytics/progress`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `completedTasks` | 整数 | 必ず |
| `completionRate` | 数 | 必ず |
| `forecast.assignees[].assignee` | 文字 | 必ず |
| `forecast.assignees[].daysToFinish` | 数 (空あり) | 無い時がある |
| `forecast.assignees[].remainingTasks` | 整数 | 必ず |
| `forecast.assignees[].velocityPerDay` | 数 | 必ず |
| `forecast.windowDays` | 整数 | 必ず |
| `projectedCompletionDate` | 文字 (空あり) | 無い時がある |
| `tasksByStatus.closed` | 整数 | 無い時がある |
| `tasksByStatus.in_progress` | 整数 | 無い時がある |
| `tasksByStatus.open` | 整数 | 無い時がある |
| `tasksByStatus.review` | 整数 | 無い時がある |
| `totalTasks` | 整数 | 必ず |

1 件も無い時: 「担当の付いたタスクはありません。」

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

completionRate は 0 から 1 の数。

## 移る先

`#pm-bugs`、`#pm-critical-path`、`#pm-progress`、`#pm-project`、`#pm-split`
