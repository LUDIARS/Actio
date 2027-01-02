# 支援計画を直す (`support-plan-edit`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

1 つずつ直して保存します。直した後の評価は、支援計画の画面に出ます。

開く所: `#support-plan-edit`

受け取る値 (`#support-plan-edit?名前=値`): `team`、`project`、`sprint`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `support-goal-edit`: だれに何を届けるかを決めます。
- `support-checkpoints-edit`: 目標までの到達点と、確かめる条件を決めます。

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

チームのバックログ、まとまり、まとめる候補、スプリントと見込み。段は `read`。使うパーツ: `plan-range-pick`、`support-checkpoints-edit`、`support-definitions-edit`

今の口: `GET /api/teams/:teamId/planning`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `sprints` | 並び | 必ず |
| `sprints[].id` | 文字 | 必ず |
| `sprints[].name` | 文字 | 必ず |
| `tasks` | 並び | 必ず |
| `tasks[].id` | 文字 | 必ず |
| `tasks[].title` | 文字 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

タスクは、まとまり・スプリント・プロジェクトを ID だけで持つ。

### `support-plan.form`

支援計画を、直す欄に入れられる形で読む。段は `read`。使うパーツ: `support-checkpoints-edit`、`support-definitions-edit`、`support-goal-edit`

**Actio (C++) に、まだ口が無い。** 今の口は、条件を文字の並びで返す。1 行に 1 つ書く欄に、今の中身を入れておけない。 想定する口: `GET /api/teams/:teamId/planning/terpsichore/plan/form`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 任意 | `{$props.project}` |
| `sprint` | 文字 | 任意 | `{$props.sprint}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `audience` | 文字 | 必ず |
| `checkpoints` | 並び | 必ず |
| `checkpoints[].criteria` | 文字 | 必ず |
| `checkpoints[].dependsOn` | 文字の並び | 必ず |
| `checkpoints[].id` | 文字 | 必ず |
| `checkpoints[].items[].evidence` | 文字 | 必ず |
| `checkpoints[].items[].text` | 文字 | 必ず |
| `checkpoints[].items[].verified` | 真偽 | 必ず |
| `checkpoints[].phase` | `provisional` `ux` | 必ず |
| `checkpoints[].taskIds` | 文字の並び | 必ず |
| `checkpoints[].title` | 文字 | 必ず |
| `deferred` | 文字 | 必ず |
| `definitions[].acceptance` | 文字 | 必ず |
| `definitions[].outOfScope` | 文字 | 必ず |
| `definitions[].outcome` | 文字 | 必ず |
| `definitions[].taskId` | 文字 | 必ず |
| `definitions[].title` | 文字 | 必ず |
| `outcome` | 文字 | 必ず |
| `revision` | 整数 | 必ず |
| `staleDays` | 整数 (空あり) | 無い時がある |
| `successSignal` | 文字 | 必ず |

1 件も無い時: 「到達点はまだありません。」、「条件はまだありません。」、「案はまだありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

deferred、criteria、acceptance、outOfScope は、1 行に 1 つの文。計画がまだ無い時は、revision が 0 で、ほかは空。

## 行う

### `support-plan.save-goal`

届けたい相手と変化、今回残す課題を保存する。段は `write`。使うパーツ: `support-goal-edit`

**Actio (C++) に、まだ口が無い。** 今の口 (`PUT /api/teams/:teamId/planning/terpsichore/plan`) は、計画の全部を 1 度に受ける。並びの中の並びは画面の入力欄にできないので、1 つずつ直す操作が要る。 想定する口: `PUT /api/teams/:teamId/planning/terpsichore/plan/goal`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `audience` | 文字、2000 文字まで | 必須 | 入力欄「だれのためか」 |
| `outcome` | 文字、5000 文字まで | 必須 | 入力欄「届ける体験や変化」 |
| `successSignal` | 文字、5000 文字まで | 必須 | 入力欄「何を見れば達成か」 |
| `deferred` | 文字、10000 文字まで | 必須 | 入力欄「今回残す課題」 |
| `staleDays` | 整数 (空あり) | 任意 | 入力欄「更新が無い事を知らせる日数」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 任意 | `{$props.project}` |
| `sprint` | 文字 | 任意 | `{$props.sprint}` |
| `revision` | 整数 | 必須 | `{$reads.form.revision}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `バックログかスプリントが変わっています。再評価してから保存してください`: バックログかスプリントが変わりました。読み直してから保存してください。
- `支援計画が他で更新されています。再読み込みして内容を確認してください`: ほかの人が支援計画を直しました。読み直して、中身を確かめてください。

画面の口が保存してある計画を読み、ここだけを直して、今の口へ版 (revision) と印 (sourceFingerprint) を付けて渡せば足りる。 deferred は 1 行に 1 つの文。画面の口が並びに分ける。計画がまだ無い時は revision に 0 を渡し、新しく作る。

### `support-plan.save-checkpoint`

到達点を足すか、書き直す。段は `write`。使うパーツ: `support-checkpoints-edit`

**Actio (C++) に、まだ口が無い。** 今の口 (`PUT /api/teams/:teamId/planning/terpsichore/plan`) は、計画の全部を 1 度に受ける。並びの中の並びは画面の入力欄にできないので、1 つずつ直す操作が要る。 想定する口: `PUT /api/teams/:teamId/planning/terpsichore/plan/checkpoints/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `title` | 文字、200 文字まで | 必須 | 入力欄「到達点の名前」 |
| `phase` | `provisional` `ux` | 必須 | 入力欄「段」 |
| `taskIds` | 文字の並び | 任意 | 入力欄「結び付けるタスク」 |
| `dependsOn` | 文字の並び | 任意 | 入力欄「先に達成する到達点」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 任意 | `{$props.project}` |
| `sprint` | 文字 | 任意 | `{$props.sprint}` |
| `revision` | 整数 | 必須 | `{$reads.form.revision}` |
| `checkpoint` | 文字 | 任意 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `バックログかスプリントが変わっています。再評価してから保存してください`: バックログかスプリントが変わりました。読み直してから保存してください。
- `支援計画が他で更新されています。再読み込みして内容を確認してください`: ほかの人が支援計画を直しました。読み直して、中身を確かめてください。

画面の口が保存してある計画を読み、ここだけを直して、今の口へ版 (revision) と印 (sourceFingerprint) を付けて渡せば足りる。 checkpoint が無ければ新しく足す。確認の条件は変えない。

### `support-plan.save-criteria`

到達点の確認の条件を書き直す。段は `write`。使うパーツ: `support-checkpoints-edit`

**Actio (C++) に、まだ口が無い。** 今の口 (`PUT /api/teams/:teamId/planning/terpsichore/plan`) は、計画の全部を 1 度に受ける。並びの中の並びは画面の入力欄にできないので、1 つずつ直す操作が要る。 想定する口: `PUT /api/teams/:teamId/planning/terpsichore/plan/checkpoints/:id/criteria`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `criteria` | 文字、10000 文字まで | 必須 | 入力欄「確かめる条件」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 任意 | `{$props.project}` |
| `sprint` | 文字 | 任意 | `{$props.sprint}` |
| `revision` | 整数 | 必須 | `{$reads.form.revision}` |
| `checkpoint` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `バックログかスプリントが変わっています。再評価してから保存してください`: バックログかスプリントが変わりました。読み直してから保存してください。
- `支援計画が他で更新されています。再読み込みして内容を確認してください`: ほかの人が支援計画を直しました。読み直して、中身を確かめてください。

画面の口が保存してある計画を読み、ここだけを直して、今の口へ版 (revision) と印 (sourceFingerprint) を付けて渡せば足りる。 criteria は 1 行に 1 つの文。文の同じ条件は、確かめた印と証拠を残す。

### `support-plan.verify-criterion`

条件を、いまの成果物で確かめたと書く。段は `write`。使うパーツ: `support-checkpoints-edit`

**Actio (C++) に、まだ口が無い。** 今の口 (`PUT /api/teams/:teamId/planning/terpsichore/plan`) は、計画の全部を 1 度に受ける。並びの中の並びは画面の入力欄にできないので、1 つずつ直す操作が要る。 想定する口: `PUT /api/teams/:teamId/planning/terpsichore/plan/checkpoints/:id/criteria/verified`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `evidence` | 文字、5000 文字まで | 必須 | 入力欄「証拠」 |
| `verified` | 真偽 | 必須 | 入力欄「いまの成果物で確かめた」、`{$input.verified}` |
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 任意 | `{$props.project}` |
| `sprint` | 文字 | 任意 | `{$props.sprint}` |
| `revision` | 整数 | 必須 | `{$reads.form.revision}` |
| `checkpoint` | 文字 | 必須 | `{$up.id}` |
| `text` | 文字、2000 文字まで | 必須 | `{text}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `バックログかスプリントが変わっています。再評価してから保存してください`: バックログかスプリントが変わりました。読み直してから保存してください。
- `支援計画が他で更新されています。再読み込みして内容を確認してください`: ほかの人が支援計画を直しました。読み直して、中身を確かめてください。

画面の口が保存してある計画を読み、ここだけを直して、今の口へ版 (revision) と印 (sourceFingerprint) を付けて渡せば足りる。 確かめた時のタスクの印も一緒に残す。

### `support-plan.remove-checkpoint`

到達点を消す。段は `human`。行う前に確かめる。使うパーツ: `support-checkpoints-edit`

**Actio (C++) に、まだ口が無い。** 今の口 (`PUT /api/teams/:teamId/planning/terpsichore/plan`) は、計画の全部を 1 度に受ける。並びの中の並びは画面の入力欄にできないので、1 つずつ直す操作が要る。 想定する口: `DELETE /api/teams/:teamId/planning/terpsichore/plan/checkpoints/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 任意 | `{$props.project}` |
| `sprint` | 文字 | 任意 | `{$props.sprint}` |
| `revision` | 整数 | 必須 | `{$reads.form.revision}` |
| `checkpoint` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `バックログかスプリントが変わっています。再評価してから保存してください`: バックログかスプリントが変わりました。読み直してから保存してください。
- `支援計画が他で更新されています。再読み込みして内容を確認してください`: ほかの人が支援計画を直しました。読み直して、中身を確かめてください。

画面の口が保存してある計画を読み、ここだけを直して、今の口へ版 (revision) と印 (sourceFingerprint) を付けて渡せば足りる。

### `support-plan.save-definition`

タスクの目的と受け入れの条件の案を保存する。段は `write`。使うパーツ: `support-definitions-edit`

**Actio (C++) に、まだ口が無い。** 今の口 (`PUT /api/teams/:teamId/planning/terpsichore/plan`) は、計画の全部を 1 度に受ける。並びの中の並びは画面の入力欄にできないので、1 つずつ直す操作が要る。 想定する口: `PUT /api/teams/:teamId/planning/terpsichore/plan/definitions/:taskId`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `outcome` | 文字、5000 文字まで | 必須 | 入力欄「届けたい変化や目的」 |
| `acceptance` | 文字、10000 文字まで | 必須 | 入力欄「受け入れの条件」 |
| `outOfScope` | 文字、10000 文字まで | 任意 | 入力欄「今回しない事」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 任意 | `{$props.project}` |
| `sprint` | 文字 | 任意 | `{$props.sprint}` |
| `revision` | 整数 | 必須 | `{$reads.form.revision}` |
| `task` | 文字 | 必須 | `{taskId}`、入力欄「タスク」 |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `バックログかスプリントが変わっています。再評価してから保存してください`: バックログかスプリントが変わりました。読み直してから保存してください。
- `支援計画が他で更新されています。再読み込みして内容を確認してください`: ほかの人が支援計画を直しました。読み直して、中身を確かめてください。

画面の口が保存してある計画を読み、ここだけを直して、今の口へ版 (revision) と印 (sourceFingerprint) を付けて渡せば足りる。 acceptance と outOfScope は 1 行に 1 つの文。

### `support-plan.remove-definition`

タスクの案を計画から外す。タスクは変わらない。段は `human`。行う前に確かめる。使うパーツ: `support-definitions-edit`

**Actio (C++) に、まだ口が無い。** 今の口 (`PUT /api/teams/:teamId/planning/terpsichore/plan`) は、計画の全部を 1 度に受ける。並びの中の並びは画面の入力欄にできないので、1 つずつ直す操作が要る。 想定する口: `DELETE /api/teams/:teamId/planning/terpsichore/plan/definitions/:taskId`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字 | 必須 | `{$props.team}` |
| `project` | 文字 | 任意 | `{$props.project}` |
| `sprint` | 文字 | 任意 | `{$props.sprint}` |
| `revision` | 整数 | 必須 | `{$reads.form.revision}` |
| `task` | 文字 | 必須 | `{taskId}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `バックログかスプリントが変わっています。再評価してから保存してください`: バックログかスプリントが変わりました。読み直してから保存してください。
- `支援計画が他で更新されています。再読み込みして内容を確認してください`: ほかの人が支援計画を直しました。読み直して、中身を確かめてください。

画面の口が保存してある計画を読み、ここだけを直して、今の口へ版 (revision) と印 (sourceFingerprint) を付けて渡せば足りる。

## 移る先

`#hub-plan`、`#support-plan`、`#support-plan-edit`
