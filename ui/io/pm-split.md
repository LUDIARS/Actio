# 分けた方がよいタスク (`pm-split`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#pm-split`

受け取る値 (`#pm-split?名前=値`): `project`

必須パーツ:

- `pm-split`: 大きすぎるタスクを、始める前に分けます。

## 読む

### `pm-report.split`

分けた方がよいタスク。段は `read`。使うパーツ: `pm-split`

今の口: `GET /api/pm/projects/:id/analytics/decomposition`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `recommendations[].dependencyCount` | 整数 | 必ず |
| `recommendations[].estimatedHours` | 数 (空あり) | 無い時がある |
| `recommendations[].onCriticalPath` | 真偽 | 必ず |
| `recommendations[].reason` | 文字 | 必ず |
| `recommendations[].taskId` | 文字 | 必ず |
| `recommendations[].title` | 文字 | 必ず |

1 件も無い時: 「分けた方がよいタスクはありません。」

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 移る先

`#pm-bugs`、`#pm-critical-path`、`#pm-progress`、`#pm-project`、`#pm-split`、`#pm-task`
