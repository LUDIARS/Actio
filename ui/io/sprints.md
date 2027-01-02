# スプリント (`sprints`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#sprints`

受け取る値 (`#sprints?名前=値`): `team`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `sprint-list`: 期間ごとに、見積りが締め切りに収まるかを見ます。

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

チームのバックログ、まとまり、まとめる候補、スプリントと見込み。段は `read`。使うパーツ: `sprint-list`

今の口: `GET /api/teams/:teamId/planning`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `sprints[].capacityMinutes` | 整数 (空あり) | 無い時がある |
| `sprints[].endsOn` | 文字 | 必ず |
| `sprints[].goal` | 文字 | 必ず |
| `sprints[].id` | 文字 | 必ず |
| `sprints[].impact.estimatedMinutes` | 整数 | 必ず |
| `sprints[].impact.overdueTaskIds` | 文字の並び | 必ず |
| `sprints[].impact.projectedEndsOn` | 文字 (空あり) | 無い時がある |
| `sprints[].impact.state` | `unknown` `within` `buffer` `reschedule` | 必ず |
| `sprints[].impact.unknownEstimates` | 整数 | 必ず |
| `sprints[].name` | 文字 | 必ず |
| `sprints[].startsOn` | 文字 | 必ず |
| `sprints[].status` | `planning` `active` `closed` | 必ず |

1 件も無い時: 「この状態のスプリントはありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

タスクは、まとまり・スプリント・プロジェクトを ID だけで持つ。

## 移る先

`#backlog`、`#hub-plan`、`#sprint`、`#sprint-new`、`#sprint-phase`、`#sprints`
