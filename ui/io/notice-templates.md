# 通知の文のひな型 (`notice-templates`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#notice-templates`

必須パーツ:

- `template-list`: どの知らせが、どんな文で届くかを見ます。

## 読む

### `notice-templates.list`

通知の文のひな型。段は `read`。使うパーツ: `template-list`

今の口: `GET /api/m5/templates`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `templates[].body` | 文字 | 必ず |
| `templates[].event` | 文字 | 必ず |
| `templates[].id` | 文字 | 必ず |
| `templates[].isDefault` | 真偽 | 必ず |
| `templates[].platform` | `all` `generic` `slack` `discord` `line` | 必ず |
| `templates[].title` | 文字 | 必ず |
| `templates[].useCodeBlock` | 真偽 | 必ず |

1 件も無い時: 「ひな型はまだありません。決まった文で送ります。」

断り:

- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 行う

### `notice-templates.create`

ひな型を作る。段は `write`。使うパーツ: `template-new`

今の口: `POST /api/m5/templates`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `event` | `*` `schedule.confirmed` `schedule.changed` `reservation.created` `reservation.updated` `reservation.cancelled` `reservation.reminder` `sync.conflict` | 必須 | 入力欄「知らせの種類」 |
| `platform` | `all` `generic` `slack` `discord` `line` | 必須 | 入力欄「送る先」 |
| `title` | 文字、500 文字まで | 必須 | 入力欄「題名」 |
| `body` | 文字、5000 文字まで | 必須 | 入力欄「本文」 |
| `useCodeBlock` | 真偽 | 必須 | 入力欄「コードの枠で囲む」、`{$input.useCodeBlock}` |
| `codeBlockLang` | 文字 (空あり) | 任意 | 入力欄「枠の言語」 |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 移る先

`#notice-template`、`#notice-templates`、`#notices`、`#webhooks`
