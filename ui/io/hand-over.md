# AI に実装を任せる (`hand-over`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

先に、プロジェクトの全部を範囲にした支援計画を保存しておきます。

開く所: `#hand-over`

受け取る値 (`#hand-over?名前=値`): `team`、`project`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `project-pick`: 任せるプロジェクトを選びます。
- `hand-over-state`: 前に任せた作業が終わったかを、先に見ます。
- `hand-over-start`: 任せるタスクを確かめてから始めます。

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

チームのプロジェクト。段は `read`。使うパーツ: `project-pick`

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

### `hand-over.show`

いちばん新しい委託の様子と、残りのタスク。段は `read`。使うパーツ: `hand-over-state`

今の口: `GET /api/teams/:teamId/planning/terpsichore/execution`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `execution` | 組 (空あり) | 必ず |
| `execution.createdAt` | ISO 8601 の時刻 | 無い時がある |
| `execution.runId` | 文字 (空あり) | 無い時がある |
| `execution.state` | `submitting` `running` `unknown` `completed` `partial` `failed` | 無い時がある |
| `execution.taskIds` | 文字の並び | 無い時がある |
| `remainingTaskIds` | 文字の並び | 必ず |
| `remoteStatus` | 文字 (空あり) | 無い時がある |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `委託の入力またはCc応答が契約と一致しません`: 相手の答えを読めませんでした。作業の様子を見てください。

### `planning.show`

チームのバックログ、まとまり、まとめる候補、スプリントと見込み。段は `read`。使うパーツ: `hand-over-state`

今の口: `GET /api/teams/:teamId/planning`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `tasks[].id` | 文字 | 必ず |
| `tasks[].status` | `open` `in_progress` `blocked` `done` `cancelled` | 必ず |
| `tasks[].title` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

タスクは、まとまり・スプリント・プロジェクトを ID だけで持つ。

### `hand-over.preview`

AI に任せられるタスク。段は `read`。使うパーツ: `hand-over-start`

今の口: `GET /api/teams/:teamId/planning/terpsichore/execution/preview`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `planRevision` | 整数 | 必ず |
| `sourceFingerprint` | 文字 | 必ず |
| `tasks` | 並び | 必ず |
| `tasks[].id` | 文字 | 必ず |
| `tasks[].title` | 文字 | 必ず |

1 件も無い時: 「任せられるタスクはありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `対象プロジェクトの全スプリント支援計画を先に保存してください`: 先に、このプロジェクトの支援計画を、スプリントを絞らずに保存してください。
- `委託の入力またはCc応答が契約と一致しません`: 相手の答えを読めませんでした。作業の様子を見てください。

### `hand-over.workers`

任せられる AI の一覧。段は `read`。使うパーツ: `hand-over-start`

今の口: `GET /api/teams/:teamId/planning/terpsichore/execution/templates`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `templates` | 並び | 必ず |
| `templates[].callName` | 文字 | 必ず |
| `templates[].title` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `委託の入力またはCc応答が契約と一致しません`: 相手の答えを読めませんでした。作業の様子を見てください。

## 行う

### `hand-over.start`

AI に実装を任せる。段は `human`。行う前に確かめる。使うパーツ: `hand-over-start`

今の口: `POST /api/teams/:teamId/planning/terpsichore/execution`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `callName` | 文字、128 文字まで | 必須 | 入力欄「任せる AI」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 必須 | `{$props.project}` |
| `planRevision` | 整数 | 必須 | `{$reads.next.planRevision}` |
| `sourceFingerprint` | 文字 | 必須 | `{$reads.next.sourceFingerprint}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `対象プロジェクトの全スプリント支援計画を先に保存してください`: 先に、このプロジェクトの支援計画を、スプリントを絞らずに保存してください。
- `委託の入力またはCc応答が契約と一致しません`: 相手の答えを読めませんでした。作業の様子を見てください。
- `支援計画が更新されています。保存済み計画を読み直してください`: 支援計画が直されました。読み直してください。
- `タスクかスプリントが変更されています。再評価してください`: タスクかスプリントが変わりました。読み直してください。
- `定義と依存が揃った未着手のAIタスクがありません`: 任せられるタスクがありません。目的と条件、先に要るタスクを確かめてください。
- `Ccの受付結果が未確定です。再送せず実行状態を確認してください`: 相手が受け付けたか分かりません。もう一度任せずに、作業の様子を見てください。
- `このプロジェクトは実行中、または受付結果の確認待ちです。状態を確認してください`: 前に任せた作業が、まだ終わっていません。
- `自律スプリントのタスクは dots が管制します`: 自動で回しているスプリントのタスクは、ここからは任せられません。

## 移る先

`#hand-over`、`#hub-plan`、`#support-plan`
