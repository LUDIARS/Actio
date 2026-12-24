---
title: ログインと利用者の API
type: interface
service: actio
domain: access
status: implemented
updated: 2026-12-25
---

# ログインと利用者の API

ログイン、利用者、プロフィールの口。利用者の正本は Cernere にあり、Actio は所属とプロジェクトの役割だけを持つ。Cernere の口の定義は Cernere のリポジトリにある。

認証、大きさの上限、共通のエラー、書き方の決まりは [一覧](./README.md) にある。下の `error` には、共通のエラーを書かない。

## auth.login-url

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、Cernere のログイン画面の行き先を得る |
| 口 | `GET /api/auth/login-url` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/auth_routes.cpp:90` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `origin` (query) | 文字列 | 必須 | 戻る画面の origin |

**応答とエラー**

`url:文字列`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `origin query parameter is required` | 0 | `origin` が無い |
| 503 | `Cernere Composite is not configured` | 0 | ログインを使わない配置。設定を直す |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `origin` を付けて読む | 200、`url` に `origin` が入る |
| `origin` を省く | 400 |

## auth.exchange

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、Cernere のログインで得た一度きりの code を、Actio の cookie に替える |
| 口 | `POST /api/auth/exchange` |
| 版 | 1 |
| 認証と認可 | 要らない。`authCode` そのものが資格 |
| 副作用 | 利用者の行を作る。応答で cookie `actio_token` を渡す (HttpOnly、SameSite=Lax、3600 秒。中の証明は 900 秒) |
| 使う相手 | `browser` |
| `waitMs` | 10000。Cernere を 1 回読む。今の口の期限は 25 秒で、[README の食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/auth_routes.cpp:97` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `authCode` | 文字列 | 必須 | Cernere が出した code |

**応答とエラー**

`user` (Cernere が返した利用者)。cookie を `Set-Cookie` で渡す。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `authCode is required` | 0 | 空か無い |
| 401 | `fetch failed` | 1 | Cernere に届かない。10 秒で打ち切る |
| 401 | `Cernere exchange failed: <番号> <本文>` | 0 | Cernere が拒否した。ログインからやり直す |
| 401 | `Exchange failed` | 0 | 答えに利用者が無い |
| 503 | `Cernere Composite is not configured` | 0 | ログインを使わない配置 |

同じ `authCode` は二度使えない。応答を受け取れなかったら、ログインからやり直す。拒否の文に Cernere の本文をそのまま入れている ([食い違い 3](./README.md#今の実装との食い違い))。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい code | 200 と cookie |
| 使い終わった code | 401。cookie は渡さない |
| Cernere が答えない | 10 秒で 401 |

## auth.logout

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、この端末の cookie を消す |
| 口 | `POST /api/auth/logout` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | cookie を消し、名前の控えを忘れる。発行済みの証明は期限まで有効 |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/auth_routes.cpp:99` |

**要求**

なし

**応答とエラー**

`ok:true`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ログイン中に呼ぶ | 200。cookie が消える |
| ログインしていない | 200 |

## auth.ws-token

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、WebSocket の接続に使う証明を得る。HttpOnly の cookie は画面から読めないため |
| 口 | `GET /api/auth/ws-token` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者 (cookie) か、この PC の持ち主 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/auth_routes.cpp:101` |

**要求**

なし

**応答とエラー**

`token:文字列`。この PC の持ち主には `token:""`、`localMode:true`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Not authenticated` | 0 | cookie が無い。ログインする |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| cookie がある | 200 と `token` |
| cookie が無い | 401 |

## auth.me

| 項目 | 内容 |
|---|---|
| 目的 | 画面とほかのサービスが、自分が誰として扱われるかを確かめる |
| 口 | `GET /api/auth/me` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | 初めての利用者の行を作る |
| 使う相手 | `browser`、`Concordia` |
| `waitMs` | 10000。Cernere を 1 回読む。今の口の期限は 25 秒で、[README の食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/src/http/core_routes.cpp:39` |

**要求**

なし

**応答とエラー**

`id`、`name`、`email`、`role`、`major` (null 可)、`calendarAccessId` (null 可)。この PC の持ち主では `id:"actio-local"`、`localMode:true`、`access` (`loopback`/`cf-access`)。Concordia は `id`、`localMode`、`access` を照合する。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `No token provided` | 0 | 匿名。ログインする |
| 404 | `User not found` | 0 | 行が無い |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| この PC から直接呼ぶ | 200。`id` は `actio-local`、`access` は `loopback` |
| 証明が無い | 401 |

## auth.user.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、同じグループの利用者と所属を並べる |
| 口 | `GET /api/auth/users/list` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。`admin` は全員、ほかは同じグループの人だけ |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 10000。Cernere を 1 回読む。今の口の期限は 25 秒で、[README の食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/user_routes.cpp:59` |

**要求**

なし

**応答とエラー**

`users:{ id, name, email, role, major, createdAt, groups:{ id, name, role }[] }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `No token provided` | 0 | 匿名 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 一般の利用者 | 自分と、同じグループの人だけ |
| グループに入っていない | 自分だけ |

## auth.user.list-all

| 項目 | 内容 |
|---|---|
| 目的 | 管理者が、全員を並べる |
| 口 | `GET /api/auth/users` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | なし |
| 使う相手 | なし (見つからない) |
| `waitMs` | 10000。Cernere を 1 回読む。今の口の期限は 25 秒で、[README の食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/user_routes.cpp:64` |

**要求**

なし

**応答とエラー**

`users:{ id, name, email, role, major, createdAt }[]`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `admin` | 200 と全員 |
| 一般の利用者 | 403 |

## auth.user.role-gone

| 項目 | 内容 |
|---|---|
| 目的 | 廃止した役割の変更に、Cernere へ移ったことを知らせる |
| 口 | `PUT /api/auth/users/{id}/role` |
| 版 | 1 |
| 認証と認可 | `admin` の利用者。匿名は 401、ほかは 403 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/user_routes.cpp:66` |

**要求**

読まない。

**応答とエラー**

成功は無い。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 410 | `Role management has moved to Cernere. …` | 0 | いつも。Cernere の管理画面で変える |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `admin` が呼ぶ | 410 |
| 一般の利用者 | 403 |

## login.start

| 項目 | 内容 |
|---|---|
| 目的 | 画面を、Cernere のログインへ送る |
| 口 | `GET /login/start` |
| 版 | 1 |
| 認証と認可 | 要らない |
| 副作用 | ログインの途中であることを示す cookie を渡す |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/login.cpp:143` |

**要求**

なし

**応答とエラー**

303。`Location` は Cernere のログイン画面。使えない配置では `/login?failed=settings`。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ログインを使う配置 | 303 で Cernere へ |
| 設定が足りない | 303 で `/login?failed=settings` |

## login.callback

| 項目 | 内容 |
|---|---|
| 目的 | Cernere から戻った画面で、code を cookie に替える |
| 口 | `GET /login/callback` |
| 版 | 1 |
| 認証と認可 | `login.start` が渡した cookie と、一度きりの code |
| 副作用 | `auth.exchange` と同じ |
| 使う相手 | `browser` |
| `waitMs` | 10000。Cernere を 1 回読む。今の口の期限は 25 秒で、[README の食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/login.cpp:144` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `code` (query) | 文字列 | 必須 | Cernere が出した code |

**応答とエラー**

303。成功は `/`、失敗は `/login?failed=<理由>`。理由は `settings`、`expired`、`refused`、`unavailable`、`error` のどれか。

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 正しい code | 303 で `/`。cookie を渡す |
| 途中の cookie が切れた | 303 で `/login?failed=expired` |
| Cernere に届かない | 303 で `/login?failed=unavailable` |

## profile.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分のプロフィールと、グループごとの役割を読む |
| 口 | `GET /api/profile/me` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 10000。Cernere を 1 回読む。今の口の期限は 25 秒で、[README の食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/profile_routes.cpp:104` |

**要求**

なし

**応答とエラー**

`profile:{ userId, name, displayName, email, avatarUrl, role, bio, roleTitle, expertise, hobbies }` (Cernere に無い項目は省く)、`projectRoles:{ id, groupId, roleName }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Unauthorized` | 0 | 匿名 |
| 502 | (Cernere の失敗の文) | 1 | Cernere に届かないか、拒否した |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ログイン中 | 200 |
| Cernere が止まっている | 502 |

## profile.update

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分のプロフィールを書き換える |
| 口 | `PUT /api/profile/me` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | Cernere のプロフィールが変わる |
| 使う相手 | `browser` |
| `waitMs` | 10000。Cernere を 1 回読む。今の口の期限は 25 秒で、[README の食い違い 4](./README.md#今の実装との食い違い)を直すと収まる |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/profile_routes.cpp:105` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `displayName`、`bio`、`avatarUrl`、`roleTitle`、`expertise`、`hobbies` | Cernere の定義に従う | 任意 | そのまま Cernere へ渡す |

**応答とエラー**

`message`、`profile` (変えられる項目だけ)。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Unauthorized` | 0 | 匿名 |
| 502 | (Cernere の失敗の文) | 1 | 届かないか、拒否した。`profile.read` で確かめてから出し直す |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| `bio` を変える | 200 と新しい値 |
| Cernere が拒否する | 502。変わらない |

## profile.user.read

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、ほかの利用者のグループごとの役割を読む |
| 口 | `GET /api/profile/users/{id}` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/profile_routes.cpp:106` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `id` (path) | 文字列 | 必須 | 利用者の ID |

**応答とエラー**

`profile:{ userId }`、`projectRoles:{ id, groupId, roleName }[]`。名前は入らない。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Unauthorized` | 0 | 匿名 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 役割のある人 | 200 と一覧 |
| いない ID | 200 と空の一覧 |

## profile.role.list

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、自分の役割の一覧を読む |
| 口 | `GET /api/profile/me/roles` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/profile_routes.cpp:112` |

**要求**

なし

**応答とエラー**

`roles:{ id, groupId, roleName }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Unauthorized` | 0 | 匿名 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| ログイン中 | 200 |
| 匿名 | 401 |

## profile.role.replace

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、あるグループでの自分の役割を入れ替える |
| 口 | `PUT /api/profile/me/roles/{groupId}` |
| 版 | 1 |
| 認証と認可 | そのグループのメンバー |
| 副作用 | そのグループの自分の役割を、渡した一覧に置き換える |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/profile_routes.cpp:115` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `groupId` (path) | 文字列 | 必須 | 入っているグループ |
| `roles` | 文字列の配列 | 任意 | 前後の空白を取り、空は捨てる。同じ名前は不可。省くと全部消す |

**応答とエラー**

`message`、`roles:{ id, groupId, roleName }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 400 | `roles must be an array of strings`、`roles must not repeat a name` | 0 | 値域に合わない |
| 401 | `Unauthorized` | 0 | 匿名 |
| 403 | `このグループのメンバーではありません` | 0 | 入っていない |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 二つの役割を渡す | 200。二つだけになる |
| 同じ名前を二つ渡す | 400。変わらない |
| 途中でデータベースが切れる | 前のまま |

## profile.group.roles

| 項目 | 内容 |
|---|---|
| 目的 | 画面が、あるグループの全員の役割を読む |
| 口 | `GET /api/profile/groups/{groupId}/roles` |
| 版 | 1 |
| 認証と認可 | ログイン済みの利用者。匿名は 401 |
| 副作用 | なし |
| 使う相手 | `browser` |
| `waitMs` | 1000 |
| 同時に進める数 | 全体の上限に従う |
| コード | `cpp/areas/access/profile_routes.cpp:116` |

**要求**

| 項目 | 型 | 必須 | 値域 |
|---|---|---|---|
| `groupId` (path) | 文字列 | 必須 | グループの ID |

**応答とエラー**

`roles:{ id, userId, groupId, roleName }[]`。

| 状態 | `error` | 再試行 | 条件と復旧 |
|---|---|---|---|
| 401 | `Unauthorized` | 0 | 匿名 |

**状態と受け入れケース**

| 入力・状況 | 期待結果 |
|---|---|
| 入っているグループ | 200 |
