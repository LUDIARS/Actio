# 設定 (`settings`)

<!-- node ui/tools/build.mjs が作る。手で直さない -->

開く所: `#settings`

必須パーツ:

- `settings-base`: 全員のログインの長さと、アプリの名前を決めます。

## 読む

### `settings.show`

Actio の全体の設定。段は `read`。使うパーツ: `settings-base`

**Actio (C++) に、まだ口が無い。** 今の口は「app.name」のように点の入った名前で返す。宣言の道は点で奥へ進むので、指せない。 想定する口: `GET /api/settings`

渡す物は無い。

| 受け取って使う欄 | 型 | 必ずあるか |
|---|---|---|
| `accessTokenMinutes` | 整数 | 必ず |
| `appName` | 文字 | 必ず |
| `refreshTokenDays` | 整数 | 必ず |

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `設定の取得に失敗しました`: 設定の取得に失敗しました。

画面の口が、今の口の app.name、session.refreshTokenDays、session.accessTokenMinutes を、点の無い名前に直して渡せば足りる。値の無い時は、今の画面と同じ初めの値を入れる。

## 行う

### `settings.save`

Actio の全体の設定を保存する。段は `human`。行う前に確かめる。使うパーツ: `settings-base`

**Actio (C++) に、まだ口が無い。** 読む方と同じで、今の口は点の入った名前で受ける。 想定する口: `PUT /api/settings`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `appName` | 文字、200 文字まで | 必須 | 入力欄「アプリの名前」 |
| `refreshTokenDays` | 整数 | 必須 | 入力欄「ログインしたままにする日数」 |
| `accessTokenMinutes` | 整数 | 必須 | 入力欄「ログインの確かめ直しの間 (分)」 |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `Forbidden`: この操作をする役割がありません。
- `設定の保存に失敗しました`: 設定の保存に失敗しました。
- `settings オブジェクトが必要です`: 設定の中身が届きませんでした。もう一度試してください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。

日は 1 から 365、分は 5 から 1440。全員のログインの長さが変わる。

### `groups.create`

グループを作る。作った人がオーナーになる。段は `write`。使うパーツ: `group-new`

今の口: `POST /api/groups`

| 渡す物 | 型 | 必須 | 中身 |
|---|---|---|---|
| `name` | 文字、200 文字まで | 必須 | 入力欄「名前」 |
| `description` | 文字、2000 文字まで | 任意 | 入力欄「説明」 |

答えの中身は使わない。行えたかどうかだけを見る。

断り:

- `Authentication required`: ログインしてください。
- `name is required`: 名前を入れてください。
- `Invalid JSON body`: 送った中身を読めませんでした。もう一度試してください。
- `Database unavailable`: データベースにつながりません。少し待って、もう一度試してください。

## 移る先

`#hub-admin`、`#profile`、`/api/settings/export`
