# プロジェクト管理 (`pm-projects`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

GitHub か Notion のタスクを取り込んだプロジェクトです。

開く所: `#pm-projects`、メニューにある

必須パーツ:

- `pm-project-list`: 開くプロジェクトを選びます。

## 読む

### `pm-projects.list`

外とつないだプロジェクト。段は `read`。使うパーツ: `pm-project-list`

今の口: `GET /api/pm/projects`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `projects[].id` | 文字 | 必ず |
| `projects[].lastSyncedAt` | ISO 8601 の時刻 (空あり) | 無い時がある |
| `projects[].name` | 文字 | 必ず |
| `projects[].source` | `github` `notion` | 必ず |
| `projects[].syncIntervalMinutes` | 整数 | 必ず |

1 件も無い時: 「プロジェクトはまだありません。GitHub か Notion とつないで始めます。」

断り:

- `Authentication required`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

答えには sourceConfig、lastSyncResult、reminderSettings もある。画面では使わない。

## 移る先

`#pm-progress`、`#pm-project`、`/pm?new=1`
