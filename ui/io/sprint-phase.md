# スプリントの進行と承認 (`sprint-phase`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

計画、実装、受入確認、振り返り、次の計画の順に、人の判断で進めます。

開く所: `#sprint-phase`

受け取る値 (`#sprint-phase?名前=値`): `team`、`sprint`

必須パーツ:

- `phase-state`: いま何を待っているかを知ります。
- `phase-work`: 承認する前に、対象とできあがりの根拠を読みます。
- `phase-notes`: 振り返りを書き、次に始める計画を選びます。
- `phase-decide`: 段を進めるか、戻すかを決めます。

## 読む

### `phase.show`

スプリントがいまどの段にいて、何を待っているか。段は `read`。使うパーツ: `phase-decide`、`phase-history`、`phase-notes`、`phase-state`、`phase-work`

今の口: `GET /api/teams/:teamId/planning/sprints/:id/phase`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$props.sprint}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `allowedToDecide` | 真偽 | 必ず |
| `autonomous` | 真偽 | 無い時がある |
| `complete` | 真偽 | 必ず |
| `delivery.lastError` | 文字 (空あり) | 無い時がある |
| `delivery.status` | `pending` `delivered` `failed` `unknown` | 必ず |
| `delivery.threadUrl` | 文字 (空あり) | 無い時がある |
| `history[].action` | `observe` `context` `approve` `reject` `hold` `resume` `resubmit` `scrum_master_next_start` `autonomous_enroll` `autonomous_release` `autonomous_next_start` `approved_next_start` | 必ず |
| `history[].actorId` | 文字 (空あり) | 無い時がある |
| `history[].createdAt` | ISO 8601 の時刻 | 必ず |
| `history[].eventId` | 文字 | 必ず |
| `history[].phase` | `planning` `implementation` `acceptance` `retrospective` `next_planning` | 必ず |
| `history[].reason` | 文字 | 必ず |
| `history[].revision` | 整数 | 必ず |
| `nextPlan` | 組 (空あり) | 必ず |
| `nextPlan.complete` | 真偽 | 無い時がある |
| `nextPlan.sprint.capacityMinutes` | 整数 (空あり) | 無い時がある |
| `nextPlan.sprint.endsOn` | 文字 | 無い時がある |
| `nextPlan.sprint.goal` | 文字 | 無い時がある |
| `nextPlan.sprint.name` | 文字 | 無い時がある |
| `nextPlan.sprint.startsOn` | 文字 | 無い時がある |
| `nextPlan.tasks[].completionEvidence` | 文字 (空あり) | 無い時がある |
| `nextPlan.tasks[].description` | 文字 (空あり) | 無い時がある |
| `nextPlan.tasks[].estimatedMinutes` | 整数 (空あり) | 無い時がある |
| `nextPlan.tasks[].id` | 文字 | 無い時がある |
| `nextPlan.tasks[].projectId` | 文字 (空あり) | 無い時がある |
| `nextPlan.tasks[].requirements` | 文字 (空あり) | 無い時がある |
| `nextPlan.tasks[].status` | `open` `in_progress` `blocked` `done` `cancelled` | 無い時がある |
| `nextPlan.tasks[].title` | 文字 | 無い時がある |
| `nextSprintId` | 文字 (空あり) | 無い時がある |
| `retrospective` | 文字 | 必ず |
| `sprint.capacityMinutes` | 整数 (空あり) | 無い時がある |
| `sprint.endsOn` | 文字 | 必ず |
| `sprint.goal` | 文字 | 必ず |
| `sprint.name` | 文字 | 必ず |
| `sprint.startsOn` | 文字 | 必ず |
| `sprint.status` | `planning` `active` `closed` | 必ず |
| `state.held` | 真偽 | 必ず |
| `state.phase` | `planning` `implementation` `acceptance` `retrospective` `next_planning` | 必ず |
| `state.revision` | 整数 | 必ず |
| `state.reworkTaskIds` | 文字の並び | 必ず |
| `state.sourceFingerprint` | 文字 | 必ず |
| `tasks` | 並び | 必ず |
| `tasks[].completionEvidence` | 文字 (空あり) | 無い時がある |
| `tasks[].description` | 文字 (空あり) | 無い時がある |
| `tasks[].estimatedMinutes` | 整数 (空あり) | 無い時がある |
| `tasks[].id` | 文字 | 必ず |
| `tasks[].projectId` | 文字 (空あり) | 無い時がある |
| `tasks[].requirements` | 文字 (空あり) | 無い時がある |
| `tasks[].status` | `open` `in_progress` `blocked` `done` `cancelled` | 必ず |
| `tasks[].title` | 文字 | 必ず |

1 件も無い時: 「対象のタスクは、いまのスプリントにありません。」、「入っているタスクがありません。スプリントの画面で入れてください。」、「次の計画には、まだタスクが入っていません。」、「まだありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。
- `この終了済みスプリントにはフェーズ記録がありません`: この終わったスプリントには、段の記録がありません。

### `planning.show`

チームのバックログ、まとまり、まとめる候補、スプリントと見込み。段は `read`。使うパーツ: `phase-notes`

今の口: `GET /api/teams/:teamId/planning`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `sprints` | 並び | 必ず |
| `sprints[].endsOn` | 文字 | 必ず |
| `sprints[].id` | 文字 | 必ず |
| `sprints[].name` | 文字 | 必ず |
| `sprints[].startsOn` | 文字 | 必ず |
| `sprints[].status` | `planning` `active` `closed` | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

タスクは、まとまり・スプリント・プロジェクトを ID だけで持つ。

### `scrum-master.show`

段の判断を AI に任せているか。段は `read`。使うパーツ: `scrum-master`

今の口: `GET /api/teams/:teamId/planning/scrum-master`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `assignment` | 組 (空あり) | 必ず |
| `assignment.assignedAt` | ISO 8601 の時刻 | 無い時がある |
| `assignment.delegate` | `local-session` `api-client` | 無い時がある |
| `canManage` | 真偽 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `autonomous-sprint.show`

スプリントを自動で回している様子。段は `read`。使うパーツ: `autonomous-sprint`

今の口: `GET /api/teams/:teamId/planning/autonomous-sprint`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `canManage` | 真偽 | 必ず |
| `run` | 組 (空あり) | 必ず |
| `run.claimId` | 文字 (空あり) | 無い時がある |
| `run.cycle` | 整数 | 無い時がある |
| `run.progress.blocked` | 整数 | 無い時がある |
| `run.progress.cancelled` | 整数 | 無い時がある |
| `run.progress.done` | 整数 | 無い時がある |
| `run.progress.stalledTaskIds` | 文字の並び | 無い時がある |
| `run.progress.total` | 整数 | 無い時がある |
| `run.revision` | 整数 | 無い時がある |
| `run.sprintId` | 文字 | 無い時がある |
| `run.status` | `running` `paused` | 無い時がある |
| `run.warning` | `breaker_unavailable` `breaker_open` `phase_blocked` `task_stalled` `scope_changed` `client_disabled` (空あり) | 無い時がある |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 行う

### `phase.save-notes`

振り返りの文と、次に始める計画を保存する。段は進まない。段は `write`。使うパーツ: `phase-notes`

今の口: `PUT /api/teams/:teamId/planning/sprints/:id/phase/context`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `retrospective` | 文字、20000 文字まで | 必須 | 入力欄「成果、足りなかった事、学び、直す事」 |
| `nextSprintId` | 文字 (空あり) | 必須 | 入力欄「次に始める計画」 |
| `reason` | 文字、4000 文字まで | 必須 | 入力欄「書き直す訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$props.sprint}` |
| `expectedRevision` | 整数 | 必須 | `{$reads.now.state.revision}` |
| `sourceFingerprint` | 文字 | 必須 | `{$reads.now.state.sourceFingerprint}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。
- `人間のログインで操作してください。サービスの X-Decided-By はフェーズ承認に使えません`: 段の判断は、ログインした人だけが行えます。
- `終了したスプリントは変更できません`: 終了したスプリントは変えられません。
- `対象が変更されています。再読み込みしてください`: 対象が変わっています。読み直してください。
- `別の次スプリントを選んでください`: 別の次のスプリントを選んでください。
- `計画中の次スプリントを選んでください`: 計画中の次のスプリントを選んでください。
- `このスプリントはすでに終了しています`: このスプリントはすでに終了しています。
- `このスプリントは自律モードで管理されています`: このスプリントは自動で回しているので、手では進められません。
- `このチームのリーダー権限がありません`: このチームのリーダーではないので、行えません。

### `phase.approve`

いまの段を承認して、次の段へ進める。段は `human`。行う前に確かめる。使うパーツ: `phase-decide`

今の口: `POST /api/teams/:teamId/planning/sprints/:id/phase/decisions`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `reason` | 文字、4000 文字まで | 必須 | 入力欄「判断の訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$props.sprint}` |
| `expectedRevision` | 整数 | 必須 | `{$reads.now.state.revision}` |
| `sourceFingerprint` | 文字 | 必須 | `{$reads.now.state.sourceFingerprint}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。
- `人間のログインで操作してください。サービスの X-Decided-By はフェーズ承認に使えません`: 段の判断は、ログインした人だけが行えます。
- `終了したスプリントは変更できません`: 終了したスプリントは変えられません。
- `対象が変更されています。再読み込みしてください`: 対象が変わっています。読み直してください。
- `別の次スプリントを選んでください`: 別の次のスプリントを選んでください。
- `計画中の次スプリントを選んでください`: 計画中の次のスプリントを選んでください。
- `このスプリントはすでに終了しています`: このスプリントはすでに終了しています。
- `このスプリントは自律モードで管理されています`: このスプリントは自動で回しているので、手では進められません。
- `このチームのリーダー権限がありません`: このチームのリーダーではないので、行えません。
- `別の判断が先に反映されました。最新の状態を確認してください`: 別の判断が先に反映されました。最新の状態を確認してください。
- `同じ回答IDが別の内容で使われています`: 同じ送り直しの印で、違う中身が届きました。読み直して、もう一度判断してください。
- `別の進行中スプリントがあります`: 別の進行中スプリントがあります。
- `次計画を選択してください`: 次の計画を選択してください。
- `次スプリントは保留されていない計画中のものを選んでください`: 次のスプリントは保留されていない計画中のものを選んでください。

今の口は 1 つで、action に approve を入れて分ける。画面の口が action と eventId を足す。eventId には、画面が付ける requestId を使うと、送り直しても 1 回の判断になる。 実装の段は承認で進まない。

### `phase.reject`

段を差し戻す。段は `human`。行う前に確かめる。使うパーツ: `phase-decide`

今の口: `POST /api/teams/:teamId/planning/sprints/:id/phase/decisions`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `reason` | 文字、4000 文字まで | 必須 | 入力欄「判断の訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$props.sprint}` |
| `expectedRevision` | 整数 | 必須 | `{$reads.now.state.revision}` |
| `sourceFingerprint` | 文字 | 必須 | `{$reads.now.state.sourceFingerprint}` |
| `taskIds` | 文字の並び | 任意 | 入力欄「直すタスク」 |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。
- `人間のログインで操作してください。サービスの X-Decided-By はフェーズ承認に使えません`: 段の判断は、ログインした人だけが行えます。
- `終了したスプリントは変更できません`: 終了したスプリントは変えられません。
- `対象が変更されています。再読み込みしてください`: 対象が変わっています。読み直してください。
- `別の次スプリントを選んでください`: 別の次のスプリントを選んでください。
- `計画中の次スプリントを選んでください`: 計画中の次のスプリントを選んでください。
- `このスプリントはすでに終了しています`: このスプリントはすでに終了しています。
- `このスプリントは自律モードで管理されています`: このスプリントは自動で回しているので、手では進められません。
- `このチームのリーダー権限がありません`: このチームのリーダーではないので、行えません。
- `別の判断が先に反映されました。最新の状態を確認してください`: 別の判断が先に反映されました。最新の状態を確認してください。
- `同じ回答IDが別の内容で使われています`: 同じ送り直しの印で、違う中身が届きました。読み直して、もう一度判断してください。

今の口は 1 つで、action に reject を入れて分ける。画面の口が action と eventId を足す。eventId には、画面が付ける requestId を使うと、送り直しても 1 回の判断になる。 計画の段のほかは、直すタスクを 1 件以上選ぶ。

### `phase.hold`

進行を止めておく。段は `human`。行う前に確かめる。使うパーツ: `phase-decide`

今の口: `POST /api/teams/:teamId/planning/sprints/:id/phase/decisions`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `reason` | 文字、4000 文字まで | 必須 | 入力欄「判断の訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$props.sprint}` |
| `expectedRevision` | 整数 | 必須 | `{$reads.now.state.revision}` |
| `sourceFingerprint` | 文字 | 必須 | `{$reads.now.state.sourceFingerprint}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。
- `人間のログインで操作してください。サービスの X-Decided-By はフェーズ承認に使えません`: 段の判断は、ログインした人だけが行えます。
- `終了したスプリントは変更できません`: 終了したスプリントは変えられません。
- `対象が変更されています。再読み込みしてください`: 対象が変わっています。読み直してください。
- `別の次スプリントを選んでください`: 別の次のスプリントを選んでください。
- `計画中の次スプリントを選んでください`: 計画中の次のスプリントを選んでください。
- `このスプリントはすでに終了しています`: このスプリントはすでに終了しています。
- `このスプリントは自律モードで管理されています`: このスプリントは自動で回しているので、手では進められません。
- `このチームのリーダー権限がありません`: このチームのリーダーではないので、行えません。
- `別の判断が先に反映されました。最新の状態を確認してください`: 別の判断が先に反映されました。最新の状態を確認してください。
- `同じ回答IDが別の内容で使われています`: 同じ送り直しの印で、違う中身が届きました。読み直して、もう一度判断してください。

今の口は 1 つで、action に hold を入れて分ける。画面の口が action と eventId を足す。eventId には、画面が付ける requestId を使うと、送り直しても 1 回の判断になる。

### `phase.resume`

止めた進行を戻す。承認にはならない。段は `human`。行う前に確かめる。使うパーツ: `phase-decide`

今の口: `POST /api/teams/:teamId/planning/sprints/:id/phase/decisions`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `reason` | 文字、4000 文字まで | 必須 | 入力欄「判断の訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$props.sprint}` |
| `expectedRevision` | 整数 | 必須 | `{$reads.now.state.revision}` |
| `sourceFingerprint` | 文字 | 必須 | `{$reads.now.state.sourceFingerprint}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。
- `人間のログインで操作してください。サービスの X-Decided-By はフェーズ承認に使えません`: 段の判断は、ログインした人だけが行えます。
- `終了したスプリントは変更できません`: 終了したスプリントは変えられません。
- `対象が変更されています。再読み込みしてください`: 対象が変わっています。読み直してください。
- `別の次スプリントを選んでください`: 別の次のスプリントを選んでください。
- `計画中の次スプリントを選んでください`: 計画中の次のスプリントを選んでください。
- `このスプリントはすでに終了しています`: このスプリントはすでに終了しています。
- `このスプリントは自律モードで管理されています`: このスプリントは自動で回しているので、手では進められません。
- `このチームのリーダー権限がありません`: このチームのリーダーではないので、行えません。
- `別の判断が先に反映されました。最新の状態を確認してください`: 別の判断が先に反映されました。最新の状態を確認してください。
- `同じ回答IDが別の内容で使われています`: 同じ送り直しの印で、違う中身が届きました。読み直して、もう一度判断してください。

今の口は 1 つで、action に resume を入れて分ける。画面の口が action と eventId を足す。eventId には、画面が付ける requestId を使うと、送り直しても 1 回の判断になる。

### `phase.resubmit`

差し戻された実装を、もう一度受入確認へ出す。段は `human`。行う前に確かめる。使うパーツ: `phase-decide`

今の口: `POST /api/teams/:teamId/planning/sprints/:id/phase/decisions`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `reason` | 文字、4000 文字まで | 必須 | 入力欄「判断の訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$props.sprint}` |
| `expectedRevision` | 整数 | 必須 | `{$reads.now.state.revision}` |
| `sourceFingerprint` | 文字 | 必須 | `{$reads.now.state.sourceFingerprint}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `スプリントが見つかりません`: スプリントが見つかりません。
- `人間のログインで操作してください。サービスの X-Decided-By はフェーズ承認に使えません`: 段の判断は、ログインした人だけが行えます。
- `終了したスプリントは変更できません`: 終了したスプリントは変えられません。
- `対象が変更されています。再読み込みしてください`: 対象が変わっています。読み直してください。
- `別の次スプリントを選んでください`: 別の次のスプリントを選んでください。
- `計画中の次スプリントを選んでください`: 計画中の次のスプリントを選んでください。
- `このスプリントはすでに終了しています`: このスプリントはすでに終了しています。
- `このスプリントは自律モードで管理されています`: このスプリントは自動で回しているので、手では進められません。
- `このチームのリーダー権限がありません`: このチームのリーダーではないので、行えません。
- `別の判断が先に反映されました。最新の状態を確認してください`: 別の判断が先に反映されました。最新の状態を確認してください。
- `同じ回答IDが別の内容で使われています`: 同じ送り直しの印で、違う中身が届きました。読み直して、もう一度判断してください。

今の口は 1 つで、action に resubmit を入れて分ける。画面の口が action と eventId を足す。eventId には、画面が付ける requestId を使うと、送り直しても 1 回の判断になる。

### `scrum-master.remove`

AI に任せるのをやめる。段は `human`。行う前に確かめる。使うパーツ: `scrum-master`

今の口: `DELETE /api/teams/:teamId/planning/scrum-master`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `スクラムマスターは割り当てられていません`: 段の判断を任せている AI はありません。

### `scrum-master.assign`

段の判断を AI に任せる。段は `human`。行う前に確かめる。使うパーツ: `scrum-master`

今の口: `PUT /api/teams/:teamId/planning/scrum-master`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `clientId` | 文字 (空あり) | 必須 | 入力欄「API クライアントの ID」 |
| `team` | 文字 | 必須 | `{$props.team}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `自律モードのチームには割り当てられません。手動運用に戻してください`: スプリントを自動で回しているので、任せられません。先に、手で回すのに戻してください。
- `操作できる有効なスクラムマスター用 API クライアントを指定してください`: 段の判断に使える API クライアントの ID を入れてください。

clientId が null なら、Actio と同じ PC の AI のセッションに任せる。

### `autonomous-sprint.pause`

自動の進行を止める。段は `human`。行う前に確かめる。使うパーツ: `autonomous-sprint`

今の口: `POST /api/teams/:teamId/planning/autonomous-sprint/:sprintId/pause`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `reason` | 文字、2000 文字まで | 必須 | 入力欄「訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$props.sprint}` |
| `expectedRevision` | 整数 | 必須 | `{$reads.auto.run.revision}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Cernere の人間ログインで操作してください`: Cernere でログインした人だけが行えます。
- `自律スプリントの最新版を読み直してください`: 自動の様子が変わっています。読み直してください。
- `保留し、着手許可を照合してから手動運用に戻してください`: 先に止めて、着手の許しを照らし終えてから、手で回すのに戻してください。
- `保留中の着手許可を確認してください`: 着手の許しが残っています。先に確かめてください。
- `管理対象のスプリントが移行しました`: 自動で回すスプリントが、次へ移りました。読み直してください。
- `このチームの自律スプリントが見つかりません`: このチームに、自動で回しているスプリントはありません。
- `対象タスクに手動委託が残っています。受付結果と完了を確認してください`: 手で AI に任せた作業が残っています。終わったかを確かめてください。

### `autonomous-sprint.reconcile`

出した着手の許しを、実際と照らし終えたと記録する。段は `human`。行う前に確かめる。使うパーツ: `autonomous-sprint`

今の口: `POST /api/teams/:teamId/planning/autonomous-sprint/:sprintId/reconcile`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `reason` | 文字、2000 文字まで | 必須 | 入力欄「訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$props.sprint}` |
| `expectedRevision` | 整数 | 必須 | `{$reads.auto.run.revision}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Cernere の人間ログインで操作してください`: Cernere でログインした人だけが行えます。
- `自律スプリントの最新版を読み直してください`: 自動の様子が変わっています。読み直してください。
- `保留し、着手許可を照合してから手動運用に戻してください`: 先に止めて、着手の許しを照らし終えてから、手で回すのに戻してください。
- `保留中の着手許可を確認してください`: 着手の許しが残っています。先に確かめてください。
- `管理対象のスプリントが移行しました`: 自動で回すスプリントが、次へ移りました。読み直してください。
- `このチームの自律スプリントが見つかりません`: このチームに、自動で回しているスプリントはありません。
- `対象タスクに手動委託が残っています。受付結果と完了を確認してください`: 手で AI に任せた作業が残っています。終わったかを確かめてください。

### `autonomous-sprint.release`

自動をやめて、手で回すのに戻す。段は `human`。行う前に確かめる。使うパーツ: `autonomous-sprint`

今の口: `POST /api/teams/:teamId/planning/autonomous-sprint/:sprintId/release`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `reason` | 文字、2000 文字まで | 必須 | 入力欄「訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$props.sprint}` |
| `expectedRevision` | 整数 | 必須 | `{$reads.auto.run.revision}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Cernere の人間ログインで操作してください`: Cernere でログインした人だけが行えます。
- `自律スプリントの最新版を読み直してください`: 自動の様子が変わっています。読み直してください。
- `保留し、着手許可を照合してから手動運用に戻してください`: 先に止めて、着手の許しを照らし終えてから、手で回すのに戻してください。
- `保留中の着手許可を確認してください`: 着手の許しが残っています。先に確かめてください。
- `管理対象のスプリントが移行しました`: 自動で回すスプリントが、次へ移りました。読み直してください。
- `このチームの自律スプリントが見つかりません`: このチームに、自動で回しているスプリントはありません。
- `対象タスクに手動委託が残っています。受付結果と完了を確認してください`: 手で AI に任せた作業が残っています。終わったかを確かめてください。

### `autonomous-sprint.start`

スプリントを自動で回し始める。段は `human`。行う前に確かめる。使うパーツ: `autonomous-sprint`

今の口: `POST /api/teams/:teamId/planning/autonomous-sprint`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `clientId` | 文字、200 文字まで | 必須 | 入力欄「API クライアントの ID」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `sprint` | 文字 | 必須 | `{$props.sprint}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Cernere の人間ログインで操作してください`: Cernere でログインした人だけが行えます。
- `このチームには自律スプリントが登録済みです`: このチームは、もう自動で回しているスプリントがあります。
- `スクラムマスターを割り当てたチームは自律モードを併用できません。割当を外してください`: 段の判断を AI に任せているので、自動では回せません。先に、任せるのをやめてください。
- `保留されていない計画中のスプリントを選んでください`: 計画中で、保留していないスプリントを選んでください。
- `操作できる有効な自律スプリント用 API クライアントを指定してください`: 自動で回すのに使える API クライアントの ID を入れてください。

## 移る先

`#sprint`、`#sprint-new`、`#sprints`
