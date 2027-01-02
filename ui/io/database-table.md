# 表 1 つの中身 (`database-table`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

見るだけです。変えられません。

開く所: `#database-table`

受け取る値 (`#database-table?名前=値`): `table`

必須パーツ:

- `database-rows`: 入っている値を、そのまま確かめます。

## 読む

### `database.rows`

表の中身を 1 ページずつ。段は `read`。使うパーツ: `database-rows`

**Actio (C++) に、まだ口が無い。** 今の口は、表ごとに違う名前の欄で返す。欄の名前が決まらないので、画面に並べられない。 想定する口: `GET /api/admin/db/tables/:table`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `table` | 文字 | 必須 | `{$props.table}` |
| `offset` | 整数 | 任意 | `{$state.from\|num}` |

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `pages` | 並び | 必ず |
| `pages[].label` | 文字 | 必ず |
| `pages[].value` | 文字 | 必ず |
| `rows[].cells[].column` | 文字 | 必ず |
| `rows[].cells[].value` | 文字 (空あり) | 無い時がある |
| `rows[].n` | 整数 | 必ず |
| `totalRows` | 整数 | 必ず |

1 件も無い時: 「データがありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `無効なテーブル名です`: その名前の表は開けません。
- `テーブルが見つかりません`: その表は見つかりません。
- `テーブルデータの取得に失敗しました`: 表の中身を読めませんでした。

画面の口が、1 行を { n, cells } に直して渡せば足りる。1 ページは 50 行。pages は「1 から 50 行」のように選べるページで、value は初めの行の数。

## 移る先

`#database`
