# 受付 1 件 (`intake`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#intake`

受け取る値 (`#intake?名前=値`): `team`、`intake`

必須パーツ:

- `intake-review`: 足りない事と気になる事を確かめてから、登録します。

## 読む

### `chat.show`

チームのチャットのつなぎ先、受付、送った物の様子。段は `read`。使うパーツ: `intake-review`

今の口: `GET /api/teams/:teamId/chat/state`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `team` | 文字、200 文字まで | 必須 | `{$props.team}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `canManage` | 真偽 | 必ず |
| `intakes[].content` | 文字 | 必ず |
| `intakes[].id` | 文字 | 必ず |
| `intakes[].review.acceptance` | 文字の並び | 無い時がある |
| `intakes[].review.change` | 文字 | 無い時がある |
| `intakes[].review.concerns` | 文字の並び | 無い時がある |
| `intakes[].review.purpose` | 文字 | 無い時がある |
| `intakes[].review.questions` | 文字の並び | 無い時がある |
| `intakes[].review.title` | 文字 | 無い時がある |
| `intakes[].reviewError` | 文字 (空あり) | 無い時がある |
| `intakes[].revision` | 整数 | 必ず |
| `intakes[].sourceDeleted` | 真偽 | 必ず |
| `intakes[].state` | `checking` `needs_review` `needs_information` `registered` | 必ず |
| `intakes[].taskId` | 文字 (空あり) | 無い時がある |

1 件も無い時: 「この受付は見つかりません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `人間のログインで操作してください`: ログインした人だけが行えます。
- `入力内容を確認してください`: 入力内容を確認してください。
- `チャット処理を完了できませんでした`: チャットの処理を終えられませんでした。少し待って、もう一度試してください。

## 行う

### `chat.confirm-intake`

受付の中身を確かめて、バックログに登録する。段は `human`。行う前に確かめる。使うパーツ: `intake-review`

今の口: `POST /api/teams/:teamId/chat/intakes/:id/confirm`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `title` | 文字、200 文字まで | 必須 | 入力欄「題名」 |
| `purpose` | 文字、4000 文字まで | 必須 | 入力欄「目的」 |
| `change` | 文字、12000 文字まで | 必須 | 入力欄「変える中身と範囲」 |
| `acceptance` | 文字の並び | 任意 | 入力欄「できあがりの条件」 |
| `moreAcceptance` | 文字、10000 文字まで | 任意 | 入力欄「足す条件」 |
| `reviewNote` | 文字、4000 文字まで | 必須 | 入力欄「足りない事と気になる事を確かめ、登録すると決めた訳」 |
| `team` | 文字 | 必須 | `{$props.team}` |
| `intake` | 文字 | 必須 | `{id}` |
| `revision` | 整数 | 必須 | `{revision}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。
- `人間のログインで操作してください`: ログインした人だけが行えます。
- `入力内容を確認してください`: 入力内容を確認してください。
- `チャット処理を完了できませんでした`: チャットの処理を終えられませんでした。少し待って、もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `内容が更新されています。再読み込みして確認してください`: 内容が更新されています。読み直してください。
- `受付が見つかりません`: 受付が見つかりません。
- `確定にはチームリーダー権限が必要です`: 登録できるのは、チームのリーダーだけです。
- `元投稿が削除されています。新しい投稿から登録してください`: 元の投稿が消されています。新しい投稿から登録してください。

今の口の acceptance は文字の並び (1 から 30 個)。画面の口が、選んだ物に、moreAcceptance (1 行に 1 つの文) を分けて足し、1 つの並びにして渡す。登録すると、元のチャットに知らせが出る。

## 移る先

`#intakes`、`/tasks/{taskId}/detail`
