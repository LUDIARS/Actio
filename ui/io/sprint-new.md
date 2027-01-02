# スプリントを計画する (`sprint-new`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

作っただけでは始まりません。タスクを入れて、承認を受けます。

開く所: `#sprint-new`

受け取る値 (`#sprint-new?名前=値`): `team`

必須パーツ:

- `team-pick`: どのチームの物かを決めます。
- `sprint-new`: 期間と容量を決めて、次の仕事の入れ物を作ります。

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

## 行う

### `sprints.create`

スプリントを計画する。まだ始まらない。段は `write`。使うパーツ: `sprint-new`

今の口: `POST /api/teams/:teamId/planning/sprints`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `name` | 文字、200 文字まで | 必須 | 入力欄「名前」 |
| `goal` | 文字、5000 文字まで | 必須 | 入力欄「目標」 |
| `startsOn` | 文字 | 必須 | 入力欄「始める日」 |
| `endsOn` | 文字 | 必須 | 入力欄「締め切り」 |
| `bufferEndsOn` | 文字 | 必須 | 入力欄「バッファの終わり」 |
| `cadenceDays` | 整数 | 必須 | 入力欄「1 周の日数」 |
| `capacityMinutes` | 整数 (空あり) | 任意 | 入力欄「1 周の容量 (分)」 |
| `team` | 文字 | 必須 | `{$props.team}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `実在する日付を指定してください`: 実在する日付を選んでください。
- `開始日・締め切り・バッファ上限の順で指定してください`: 始める日、締め切り、バッファの終わりの順に、後の日にしてください。
- `cadenceDays must be between 1 and 366`: 1 周の日数は、1 から 366 にしてください。
- `capacityMinutes must be a positive integer or null`: 容量は、1 以上の整数にするか、空にしてください。

ほかのスプリントと期間が重なる時は、「「名前」と期間が重なります…」の文を返す (文の中に名前が入るので、断りの語の一覧には書けない)。

## 移る先

`#hub-plan`、`#sprint-new`、`#sprints`
