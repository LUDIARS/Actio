# 不具合の見込み (`pm-bugs`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#pm-bugs`

受け取る値 (`#pm-bugs?名前=値`): `project`

必須パーツ:

- `pm-bugs`: 不具合がまだどれくらい残っていそうかを知ります。

## 読む

### `pm-report.bugs`

不具合が見つかり切る見込み。段は `read`。使うパーツ: `pm-bugs`

今の口: `GET /api/pm/projects/:id/analytics/gompertz`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `confidenceLevel` | 数 | 必ず |
| `convergenceDate` | 文字 (空あり) | 無い時がある |
| `dataPoints[].cumulativeFixed` | 整数 | 必ず |
| `dataPoints[].cumulativeFound` | 整数 | 必ず |
| `dataPoints[].date` | 文字 | 必ず |
| `dataPoints[].predicted` | 数 | 必ず |
| `estimatedTotalBugs` | 数 | 必ず |
| `message` | 文字 (空あり) | 無い時がある |
| `totalBugsFixed` | 整数 | 必ず |
| `totalBugsFound` | 整数 | 必ず |

1 件も無い時: 「まだ数がありません。」

断り:

- `Authentication required`: ログインしてください。
- `Project not found`: そのプロジェクトは見つかりません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

confidenceLevel は 0 から 1 の数。数が足りない時は、message に訳が入る。

## 移る先

`#pm-bugs`、`#pm-critical-path`、`#pm-progress`、`#pm-project`、`#pm-split`
