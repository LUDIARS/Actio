# メニューに出す画面 (`modules`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#modules`

必須パーツ:

- `menu-items`: 使わない画面を隠して、メニューを短くします。

## 読む

### `menu.list`

メニューに出す画面の一覧と、出しているか。段は `read`。使うパーツ: `menu-items`

**Actio (C++) に、まだ口が無い。** 今はブラウザごとの cookie だけで持ち、口が無い (`cpp/areas/screens/menu.cpp`、`admin_modules.cpp`)。 想定する口: `GET /api/menu`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `canSwitch` | 真偽 | 必ず |
| `items[].about` | 文字 | 必ず |
| `items[].category` | `schedule` `task` `other` | 必ず |
| `items[].id` | 文字 | 必ず |
| `items[].shown` | 真偽 | 必ず |
| `items[].title` | 文字 | 必ず |

1 件も無い時: 「この分類の画面はありません。」

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。

## 行う

### `menu.switch`

画面をメニューに出すか、隠す。段は `write`。使うパーツ: `menu-items`

**Actio (C++) に、まだ口が無い。** 今はブラウザごとの cookie だけで持ち、口が無い。 想定する口: `PUT /api/menu/:id`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `id` | 文字 | 必須 | `{id}` |
| `shown` | 真偽 | 必須 | `false`、`true` |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。

今の画面では、そのブラウザだけが変わる。口を作る時に、全員の物にするか、自分だけの物にするかを決める。

## 移る先

`#hub-admin`
