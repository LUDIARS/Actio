# バックログに足す (`backlog-new`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#backlog-new`

受け取る値 (`#backlog-new?名前=値`): `team`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `backlog-add`: 担当、締め切り、見積りのそろったタスクだけを積みます。

## 読む

### `teams.list`

自分が入っているチームと、そこでの役割。段は `read`。使うパーツ: `team-pick`

今の口: `GET /api/teams`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `teams` | 並び | 必ず |
| `teams[].id` | 文字 | 必ず |
| `teams[].name` | 文字 (空あり) | 無い時がある |
| `teams[].role` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `team-members.list`

チームのメンバー (人と AI)段は `read`。使うパーツ: `backlog-add`

今の口: `GET /api/teams/:teamId/members`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `members` | 並び | 必ず |
| `members[].callName` | 文字 (空あり) | 無い時がある |
| `members[].kind` | `ai` `human` | 必ず |
| `members[].userId` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

人の名前は返らない。

### `team-projects.list`

チームのプロジェクト。段は `read`。使うパーツ: `backlog-add`

今の口: `GET /api/teams/:teamId/projects`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `projects` | 並び | 必ず |
| `projects[].code` | 文字 | 必ず |
| `projects[].name` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 行う

### `backlog.add`

チームのバックログにタスクを足す。段は `write`。使うパーツ: `backlog-add`

今の口: `POST /api/tasks`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `title` | 文字、200 文字まで | 必須 | 入力欄「題名」 |
| `description` | 文字、20000 文字まで | 任意 | 入力欄「内容」 |
| `assigneeId` | 文字 | 必須 | 入力欄「担当」 |
| `deadline` | ISO 8601 の時刻 | 必須 | 入力欄「締め切り」 |
| `estimatedMinutes` | 整数 | 必須 | 入力欄「見積り (分)」 |
| `executorType` | `human` `ai` | 任意 | 入力欄「作業する人」 |
| `aiExecutor` | 文字、128 文字まで | 任意 | 入力欄「作業する AI の名前」 |
| `projectId` | 文字 | 任意 | 入力欄「プロジェクト」 |
| `team` | 文字 | 必須 | `{$props.team}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `title is required`: 題名を入れてください。
- `assignee_id is required for team tasks`: 担当を選んでください。
- `assignee_id must be a team member`: 担当は、このチームのメンバーから選んでください。
- `deadline is required for full backlog input`: 締め切りを入れてください。
- `Invalid deadline`: 締め切りの日時が正しくありません。
- `project_id must be a Concordia project code`: プロジェクトの選び方が正しくありません。
- `project_id must belong to the task's team in Concordia`: そのプロジェクトは、このチームの物ではありません。
- `executor_type must be ai when assignee_id is an AI member`: 担当が AI の時は、作業するのも AI になります。
- `ai_executor must be 1-128 characters of letters, digits, '.', '_', ':', '/', '@' or '-'`: AI の名前は、半角の英数字と . _ : / @ - で、128 文字までにしてください。

画面の口が lane: "backlog" を足す。担当が AI メンバーの時は、作業する人もその AI になるので、executorType と aiExecutor を渡さない (今の画面と同じ)。

## 移る先

`#backlog`、`#backlog-new`、`#hub-plan`
