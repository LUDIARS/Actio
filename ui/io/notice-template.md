# ひな型 1 つ (`notice-template`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#notice-template`

受け取る値 (`#notice-template?名前=値`): `template`

必須パーツ:

- `template-edit`: 届く文を直します。

## 読む

### `notice-templates.list`

通知の文のひな型。段は `read`。使うパーツ: `template-edit`

今の口: `GET /api/m5/templates`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `templates[].body` | 文字 | 必ず |
| `templates[].codeBlockLang` | 文字 (空あり) | 無い時がある |
| `templates[].event` | 文字 | 必ず |
| `templates[].id` | 文字 | 必ず |
| `templates[].isDefault` | 真偽 | 必ず |
| `templates[].platform` | `all` `generic` `slack` `discord` `line` | 必ず |
| `templates[].title` | 文字 | 必ず |
| `templates[].updatedAt` | ISO 8601 の時刻 | 必ず |
| `templates[].useCodeBlock` | 真偽 | 必ず |

1 件も無い時: 「このひな型は見つかりません。」

断り:

- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 行う

### `notice-templates.update`

ひな型を書き直す。段は `write`。行う前に確かめる。使うパーツ: `template-edit`

今の口: `PUT /api/m5/templates/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `event` | `*` `schedule.confirmed` `schedule.changed` `reservation.created` `reservation.updated` `reservation.cancelled` `reservation.reminder` `sync.conflict` | 必須 | 入力欄「知らせの種類」 |
| `platform` | `all` `generic` `slack` `discord` `line` | 必須 | 入力欄「送る先」 |
| `title` | 文字、500 文字まで | 必須 | 入力欄「題名」 |
| `body` | 文字、5000 文字まで | 必須 | 入力欄「本文」 |
| `useCodeBlock` | 真偽 | 必須 | 入力欄「コードの枠で囲む」、`{$input.useCodeBlock}` |
| `codeBlockLang` | 文字 (空あり) | 任意 | 入力欄「枠の言語」 |
| `id` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Template not found`: そのひな型は見つかりません。もう消されています。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

### `notice-templates.remove`

ひな型を消す。段は `human`。行う前に確かめる。使うパーツ: `template-edit`

今の口: `DELETE /api/m5/templates/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{id}` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Template not found`: そのひな型は見つかりません。もう消されています。
- `Cannot delete default template`: はじめからあるひな型は消せません。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 移る先

`#notice-templates`
