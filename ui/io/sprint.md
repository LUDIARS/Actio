# スプリント 1 つ (`sprint`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#sprint`

受け取る値 (`#sprint?名前=値`): `team`、`sprint`

必須パーツ:

- `sprint-head`: 目標と期間と、収まる見込みを見ます。
- `sprint-tasks`: この期間にするタスクを決めます。
- `sprint-change`: 見込みが外れた時に、日程を直します。

## 読む

### `planning.show`

チームのバックログ、まとまり、まとめる候補、スプリントと見込み。段は `read`。使うパーツ: `sprint-change`、`sprint-head`、`sprint-tasks`

今の口: `GET /api/teams/:teamId/planning`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `sprints[].bufferEndsOn` | 文字 | 必ず |
| `sprints[].cadenceDays` | 整数 | 必ず |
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
| `sprints[].originalEndsOn` | 文字 | 必ず |
| `sprints[].revision` | 整数 | 必ず |
| `sprints[].startsOn` | 文字 | 必ず |
| `sprints[].status` | `planning` `active` `closed` | 必ず |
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

1 件も無い時: 「このチームに、このスプリントは見つかりません。」、「まだ入っていません。」、「残っているバックログはありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

タスクは、まとまり・スプリント・プロジェクトを ID だけで持つ。

### `sprints.history`

日程と割り付けを変えた記録。段は `read`。使うパーツ: `sprint-changes`

今の口: `GET /api/teams/:teamId/planning/sprints/:id/history`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$props.sprint}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `changes[].actorId` | 文字 (空あり) | 無い時がある |
| `changes[].afterJson` | 文字 (空あり) | 無い時がある |
| `changes[].beforeJson` | 文字 (空あり) | 無い時がある |
| `changes[].createdAt` | ISO 8601 の時刻 (空あり) | 無い時がある |
| `changes[].reason` | 文字 (空あり) | 無い時がある |

1 件も無い時: 「まだ変えていません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。

## 行う

### `sprints.remove`

タスクをスプリントからバックログへ戻す。段は `write`。行う前に確かめる。使うパーツ: `sprint-tasks`

今の口: `PATCH /api/teams/:teamId/planning/sprints/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `reason` | 文字、2000 文字まで | 必須 | 入力欄「戻す訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$up.id}` |
| `revision` | 整数 | 必須 | `{$up.revision}` |
| `task` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。
- `計画が変更されています。再読み込みしてください`: 計画が変わっています。読み直してください。
- `終了したスプリントは変更できません`: 終了したスプリントは変えられません。
- `このスプリントに所属していません`: このスプリントに所属していません。

今の口は 1 つで、action に remove を入れて分ける。画面の口が action を足す。

### `sprints.assign`

タスクをスプリントに入れる。段は `write`。使うパーツ: `sprint-tasks`

今の口: `PATCH /api/teams/:teamId/planning/sprints/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `reason` | 文字、2000 文字まで | 必須 | 入力欄「入れる訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$up.id}` |
| `revision` | 整数 | 必須 | `{$up.revision}` |
| `task` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。
- `計画が変更されています。再読み込みしてください`: 計画が変わっています。読み直してください。
- `終了したスプリントは変更できません`: 終了したスプリントは変えられません。
- `割付済みのタスクです。先に現在のスプリントから戻してください`: もう別のスプリントに入っています。先にバックログへ戻してください。
- `完了済みタスクは割り付けられません`: 終わったタスクは入れられません。
- `有効なチーム担当者を設定してください`: 先に、タスクの担当をこのチームの人にしてください。
- `同じチームのバックログを選んでください`: 同じチームのタスクを選んでください。

今の口は 1 つで、action に assign を入れて分ける。画面の口が action を足す。

### `sprints.set-goal`

スプリントの目標を書き直す。段は `write`。使うパーツ: `sprint-change`

今の口: `PATCH /api/teams/:teamId/planning/sprints/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `goal` | 文字、5000 文字まで | 必須 | 入力欄「目標」 |
| `reason` | 文字、2000 文字まで | 必須 | 入力欄「変える訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{id}` |
| `revision` | 整数 | 必須 | `{revision}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。
- `計画が変更されています。再読み込みしてください`: 計画が変わっています。読み直してください。
- `終了したスプリントは変更できません`: 終了したスプリントは変えられません。
- `受入確認以降のゴール変更は、フェーズ画面で差し戻してから行ってください`: 受入確認まで進んだので、目標は変えられません。先に「進行と承認」で差し戻してください。

今の口は 1 つで、action に update_goal を入れて分ける。画面の口が action を足す。

### `sprints.extend`

締め切りをバッファの中で延ばす。段は `write`。行う前に確かめる。使うパーツ: `sprint-change`

今の口: `PATCH /api/teams/:teamId/planning/sprints/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `endsOn` | 文字 | 必須 | 入力欄「新しい締め切り」 |
| `reason` | 文字、2000 文字まで | 必須 | 入力欄「変える訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{id}` |
| `revision` | 整数 | 必須 | `{revision}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。
- `計画が変更されています。再読み込みしてください`: 計画が変わっています。読み直してください。
- `終了したスプリントは変更できません`: 終了したスプリントは変えられません。
- `実在する日付を指定してください`: 実在する日付を選んでください。
- `開始日・締め切り・バッファ上限の順で指定してください`: 始める日、締め切り、バッファの終わりの順に、後の日にしてください。
- `現在の締め切りより後の日付を指定してください`: 現在の締め切りより後の日付を選んでください。
- `バッファ上限を超えます。リスケで開始日・締め切り・バッファを見直してください`: バッファの終わりを過ぎます。「日程を組み直す」で直してください。

今の口は 1 つで、action に extend を入れて分ける。画面の口が action を足す。

### `sprints.reschedule`

スプリントの日程と容量を組み直す。段は `write`。行う前に確かめる。使うパーツ: `sprint-change`

今の口: `PATCH /api/teams/:teamId/planning/sprints/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `startsOn` | 文字 | 必須 | 入力欄「始める日」 |
| `endsOn` | 文字 | 必須 | 入力欄「締め切り」 |
| `bufferEndsOn` | 文字 | 必須 | 入力欄「バッファの終わり」 |
| `cadenceDays` | 整数 | 必須 | 入力欄「1 周の日数」 |
| `capacityMinutes` | 整数 (空あり) | 任意 | 入力欄「1 周の容量 (分)」 |
| `reason` | 文字、2000 文字まで | 必須 | 入力欄「変える訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{id}` |
| `revision` | 整数 | 必須 | `{revision}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。
- `計画が変更されています。再読み込みしてください`: 計画が変わっています。読み直してください。
- `終了したスプリントは変更できません`: 終了したスプリントは変えられません。
- `実在する日付を指定してください`: 実在する日付を選んでください。
- `開始日・締め切り・バッファ上限の順で指定してください`: 始める日、締め切り、バッファの終わりの順に、後の日にしてください。
- `cadenceDays must be between 1 and 366`: 1 周の日数は、1 から 366 にしてください。
- `capacityMinutes must be a positive integer or null`: 容量は、1 以上の整数にするか、空にしてください。
- `開始済みスプリントの開始日は変更できません`: もう始まっているので、始める日は変えられません。

今の口は 1 つで、action に reschedule を入れて分ける。画面の口が action を足す。

## 移る先

`#sprint-phase`、`#sprints`、`#support-plan`、`/tasks/{$props.task.id}/detail`
