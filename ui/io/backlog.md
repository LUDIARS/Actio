# バックログ (`backlog`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

チームのタスクを、スプリントごとと、まだ入れていない物に分けて見ます。

開く所: `#backlog`

受け取る値 (`#backlog?名前=値`): `team`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `backlog-list`: 何が残っていて、どれがどの期間に入っているかを見ます。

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

チームのバックログ、まとまり、まとめる候補、スプリントと見込み。段は `read`。使うパーツ: `backlog-list`

今の口: `GET /api/teams/:teamId/planning`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `sprints[].endsOn` | 文字 | 必ず |
| `sprints[].id` | 文字 | 必ず |
| `sprints[].name` | 文字 | 必ず |
| `sprints[].startsOn` | 文字 | 必ず |
| `sprints[].status` | `planning` `active` `closed` | 必ず |
| `tasks` | 並び | 必ず |
| `tasks[].aiExecutor` | 文字 (空あり) | 無い時がある |
| `tasks[].assigneeId` | 文字 (空あり) | 無い時がある |
| `tasks[].blockedBy` | 文字の並び | 必ず |
| `tasks[].category` | 文字 (空あり) | 無い時がある |
| `tasks[].criticalPathError` | 文字 (空あり) | 無い時がある |
| `tasks[].deadline` | 時刻 (秒) (空あり) | 無い時がある |
| `tasks[].description` | 文字 (空あり) | 無い時がある |
| `tasks[].estimatedMinutes` | 整数 (空あり) | 無い時がある |
| `tasks[].executorType` | `human` `ai` | 必ず |
| `tasks[].id` | 文字 | 必ず |
| `tasks[].isCriticalPath` | 真偽 | 必ず |
| `tasks[].projectId` | 文字 (空あり) | 無い時がある |
| `tasks[].requirements` | 文字 (空あり) | 無い時がある |
| `tasks[].slackDays` | 数 (空あり) | 無い時がある |
| `tasks[].sprintId` | 文字 (空あり) | 無い時がある |
| `tasks[].status` | `open` `in_progress` `blocked` `done` `cancelled` | 必ず |
| `tasks[].title` | 文字 | 必ず |

1 件も無い時: 「この条件のスプリントはありません。」、「入っているタスクはありません。」、「ありません。タスクを足すか、仕様から登録してください。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

タスクは、まとまり・スプリント・プロジェクトを ID だけで持つ。

## 行う

### `backlog.move-up`

バックログのタスクを 1 つ上へ動かす。段は `write`。使うパーツ: `backlog-list`

**Actio (C++) に、まだ口が無い。** 今の口は、チームの全部のタスクの ID を並べ直した物を 1 度に受ける。画面は並びを作れないので、1 件を動かす操作が要る。 想定する口: `PUT /api/teams/:teamId/planning/order`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `task` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `バックログが変更されています。再読み込みしてください`: バックログが変わっています。読み直してください。

画面の口が今の並びを読んで 1 つ入れ替え、今の口へ渡せば足りる。今の画面もそうしている (`cpp/areas/screens/planning.cpp` の moveUp)。

## 移る先

`#backlog`、`#backlog-groups`、`#backlog-new`、`#hub-plan`、`#sprint`、`#sprints`、`/tasks/{$props.task.id}/detail`
