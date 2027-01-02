# 同じ系統のタスク (`backlog-groups`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

似たタスクをまとめて、同じ期間に入れやすくします。

開く所: `#backlog-groups`

受け取る値 (`#backlog-groups?名前=値`): `team`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `group-list`: いま何がまとまっているかを見ます。
- `group-make`: 似たタスクを選んで、1 つにまとめます。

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

### `planning.show`

チームのバックログ、まとまり、まとめる候補、スプリントと見込み。段は `read`。使うパーツ: `group-list`、`group-make`

今の口: `GET /api/teams/:teamId/planning`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `groups[].id` | 文字 | 必ず |
| `groups[].name` | 文字 | 必ず |
| `groups[].reason` | 文字 | 必ず |
| `suggestions[].ids` | 文字の並び | 必ず |
| `suggestions[].reason` | 文字 | 必ず |
| `tasks` | 並び | 必ず |
| `tasks[].fingerprint` | 文字 | 必ず |
| `tasks[].groupId` | 文字 (空あり) | 無い時がある |
| `tasks[].id` | 文字 | 必ず |
| `tasks[].projectId` | 文字 (空あり) | 無い時がある |
| `tasks[].status` | `open` `in_progress` `blocked` `done` `cancelled` | 必ず |
| `tasks[].title` | 文字 | 必ず |

1 件も無い時: 「まとまりはまだありません。」、「候補はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

タスクは、まとまり・スプリント・プロジェクトを ID だけで持つ。

## 行う

### `backlog-groups.dissolve`

まとまりを解く。タスクは残る。段は `write`。行う前に確かめる。使うパーツ: `group-list`

今の口: `DELETE /api/teams/:teamId/planning/groups/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `id` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `グループが見つかりません`: そのまとまりは見つかりません。もう解かれています。

### `backlog-groups.make`

同じ系統のタスクを 1 つのまとまりにする。段は `write`。使うパーツ: `group-make`

今の口: `POST /api/teams/:teamId/planning/groups`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `tasks` | 文字の並び | 必須 | 入力欄「まとめるタスク」 |
| `name` | 文字、200 文字まで | 必須 | 入力欄「まとまりの名前」 |
| `reason` | 文字、2000 文字まで | 必須 | 入力欄「まとめる訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `対象タスクが変更されています。再読み込みしてください`: 対象タスクが変わっています。読み直してください。
- `同じプロジェクトのタスクを選んでください`: 同じプロジェクトのタスクを選んでください。
- `タスクが重複しています`: 同じタスクが 2 回入っています。
- `name, reason and 2 to 200 task snapshots are required`: 名前と訳を入れ、タスクを 2 件から 200 件選んでください。
- `name has invalid length`: まとまりの名前は、1 文字から 200 文字にしてください。
- `reason has invalid length`: まとめる訳は、1 文字から 2000 文字にしてください。

tasks の 1 つは「印 空白 タスクの ID」。画面の口が { id, fingerprint } に分けて渡す (今の画面の選ぶ欄と同じ値)。2 件から 200 件まで。

## 移る先

`#backlog`、`#backlog-groups`、`#hub-plan`
