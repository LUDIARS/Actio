# データベースの表 (`database`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#database`

必須パーツ:

- `database-tables`: 調べる表を選びます。

## 読む

### `database.tables`

データベースの表の名前。段は `read`。使うパーツ: `database-tables`

**Actio (C++) に、まだ口が無い。** 今の口は、表の名前を文字だけの並びで返す。一覧の要素は、1 件を見分ける欄が要る。 想定する口: `GET /api/admin/db/tables`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `tables[].name` | 文字 | 必ず |

1 件も無い時: 「表はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `テーブル一覧の取得に失敗しました`: 表の一覧を読めませんでした。

画面の口が { name } の並びに直して渡せば足りる。

## 移る先

`#database-table`、`#hub-admin`
