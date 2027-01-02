# 支援計画 (`support-plan`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

目標までの道筋と、いま足りない物を見ます。タスクやスプリントは変えません。

開く所: `#support-plan`

受け取る値 (`#support-plan?名前=値`): `team`、`project`、`sprint`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `plan-range-pick`: 見る範囲を、プロジェクトかスプリントに絞ります。
- `support-report`: 足りない物と、次にする事を知ります。
- `support-plan`: 目標と到達点が、みんなの思いと合うかを確かめます。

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

### `team-projects.list`

チームのプロジェクト。段は `read`。使うパーツ: `plan-range-pick`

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

### `planning.show`

チームのバックログ、まとまり、まとめる候補、スプリントと見込み。段は `read`。使うパーツ: `plan-range-pick`

今の口: `GET /api/teams/:teamId/planning`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `sprints` | 並び | 必ず |
| `sprints[].id` | 文字 | 必ず |
| `sprints[].name` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

タスクは、まとまり・スプリント・プロジェクトを ID だけで持つ。

### `support-plan.show`

スプリントを助ける計画と、いまの評価。段は `read`。使うパーツ: `support-plan`、`support-report`

今の口: `GET /api/teams/:teamId/planning/terpsichore/plan`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 任意 | `{$props.project}` |
| `sprint` | 文字 | 任意 | `{$props.sprint}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `input.checkpoints[].criteria[].evidence` | 文字 | 必ず |
| `input.checkpoints[].criteria[].text` | 文字 | 必ず |
| `input.checkpoints[].criteria[].verified` | 真偽 | 必ず |
| `input.checkpoints[].id` | 文字 | 必ず |
| `input.checkpoints[].phase` | `provisional` `ux` | 必ず |
| `input.checkpoints[].taskIds` | 文字の並び | 必ず |
| `input.checkpoints[].title` | 文字 | 必ず |
| `input.definitions[].acceptance` | 文字の並び | 必ず |
| `input.definitions[].outOfScope` | 文字の並び | 必ず |
| `input.definitions[].outcome` | 文字 | 必ず |
| `input.definitions[].taskId` | 文字 | 必ず |
| `input.goal.audience` | 文字 | 必ず |
| `input.goal.outcome` | 文字 | 必ず |
| `input.goal.successSignal` | 文字 | 必ず |
| `report` | 組 (空あり) | 必ず |
| `report.backlog[].blockers[].nextAction` | 文字 | 無い時がある |
| `report.backlog[].blockers[].reason` | 文字 | 無い時がある |
| `report.backlog[].definitionDraft` | 文字 | 無い時がある |
| `report.backlog[].gaps` | 文字の並び | 無い時がある |
| `report.backlog[].splitSuggested` | 真偽 | 無い時がある |
| `report.backlog[].state` | `undefined` `pending` `achieved` `needs_definition` `blocked` `in_progress` `verify` `ready` `refine` `done` `cancelled` `unknown` `on_track` `at_risk` `complete` `closed` | 無い時がある |
| `report.backlog[].taskId` | 文字 | 無い時がある |
| `report.backlog[].title` | 文字 | 無い時がある |
| `report.candidateTaskIds` | 文字の並び | 無い時がある |
| `report.checkpoints[].id` | 文字 | 無い時がある |
| `report.checkpoints[].missing` | 文字の並び | 無い時がある |
| `report.checkpoints[].nextAction` | 文字 | 無い時がある |
| `report.checkpoints[].state` | `undefined` `pending` `achieved` `needs_definition` `blocked` `in_progress` `verify` `ready` `refine` `done` `cancelled` `unknown` `on_track` `at_risk` `complete` `closed` | 無い時がある |
| `report.checkpoints[].title` | 文字 | 無い時がある |
| `report.deferred` | 文字の並び | 無い時がある |
| `report.generatedAt` | ISO 8601 の時刻 | 無い時がある |
| `report.goalGaps` | 文字の並び | 無い時がある |
| `report.nextActions` | 文字の並び | 無い時がある |
| `report.provisionalState` | `undefined` `pending` `achieved` `needs_definition` `blocked` `in_progress` `verify` `ready` `refine` `done` `cancelled` `unknown` `on_track` `at_risk` `complete` `closed` | 無い時がある |
| `report.retroLessons` | 文字の並び | 無い時がある |
| `report.sprints[].cancelled` | 整数 | 無い時がある |
| `report.sprints[].completed` | 整数 | 無い時がある |
| `report.sprints[].findings[].nextAction` | 文字 | 無い時がある |
| `report.sprints[].findings[].reason` | 文字 | 無い時がある |
| `report.sprints[].id` | 文字 | 無い時がある |
| `report.sprints[].name` | 文字 | 無い時がある |
| `report.sprints[].pending` | 整数 | 無い時がある |
| `report.sprints[].remainingCapacityMinutes` | 整数 (空あり) | 無い時がある |
| `report.sprints[].remainingMinutes` | 整数 | 無い時がある |
| `report.sprints[].state` | `undefined` `pending` `achieved` `needs_definition` `blocked` `in_progress` `verify` `ready` `refine` `done` `cancelled` `unknown` `on_track` `at_risk` `complete` `closed` | 無い時がある |
| `report.sprints[].unknownEstimates` | 整数 | 無い時がある |
| `report.uxState` | `undefined` `pending` `achieved` `needs_definition` `blocked` `in_progress` `verify` `ready` `refine` `done` `cancelled` `unknown` `on_track` `at_risk` `complete` `closed` | 無い時がある |
| `warning` | 文字 (空あり) | 無い時がある |

1 件も無い時: 「到達点はありません。」、「対象のスプリントはありません。」、「対象のタスクはありません。」、「到達点はまだありません。」、「確かめる条件はまだありません。」、「案はまだありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 行う

### `support-plan.advice`

前の判断の記録から、いまの計画の参考になる物を探す。段は `write`。使うパーツ: `support-advice`

今の口: `POST /api/teams/:teamId/planning/terpsichore/advice`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 任意 | `{$props.project}` |
| `sprint` | 文字 | 任意 | `{$props.sprint}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `cards` | 並び | 必ず |
| `cards[].confidence` | 数 | 必ず |
| `cards[].id` | 文字 | 必ず |
| `cards[].judgment` | 文字 | 必ず |
| `cards[].rationale` | 文字 | 必ず |
| `cards[].sourceRef` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。

今の口は計画の全部を受ける。画面の口が、保存してある計画を読んで渡す。外の Genius に件数と題だけを送り、何も変えない。

## 移る先

`#hand-over`、`#hub-plan`、`#support-plan`、`#support-plan-edit`
