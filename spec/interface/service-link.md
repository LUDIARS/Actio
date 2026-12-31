---
title: ほかのサービスからの接続の API
type: interface
service: actio
domain: service-link
status: implemented
updated: 2026-12-31
---

# ほかのサービスからの接続の API

LUDIARS のほかのサービスが、同じ PC で Actio に直につながり、自分の資格でタスクやチームを読み書きするための口を定める。
処理は HTTP の口と同じものを使うので、値域も、副作用も、結果も同じになる。HTTP と WebSocket の口は変わらない。

運び方は AIFormat の [サービス間 transport](https://github.com/LUDIARS/AIFormat/blob/main/protocol/service-transport.md) に、
相手の確かめ方は Cernere の [サービス間の接続の API](https://github.com/LUDIARS/Cernere/blob/main/spec/interface/service-link.md) に従う。

実装: `cpp/src/wire/service_link.cpp` (接続と許可)、`cpp/src/wire/operations.cpp` (操作の表)、`cpp/src/wire/desk.cpp` (HTTP の口との橋渡し)

| 名前 | 口 | 要る scope | `waitMs` | 副作用 | 同じ処理をする口 |
|---|---|---|---|---|---|
| `auth.me` | `0x0b01` | `actio-team:read` | 1000 | なし | `GET /api/auth/me` |
| `team.list` | `0x0b02` | `actio-team:read` | 1000 | なし | `GET /api/teams` |
| `project.list` | `0x0b03` | `actio-team:read` | 1000 | なし | `GET /api/projects/cc` |
| `task.list` | `0x0b10` | `actio-task:read` | 1000 | なし | `GET /api/tasks` |
| `task.read` | `0x0b11` | `actio-task:read` | 1000 | なし | `GET /api/tasks/{id}` |
| `task.create` | `0x0b12` | `actio-task:write` | 1000 | あり | `POST /api/tasks` |
| `task.update` | `0x0b13` | `actio-task:write` | 1000 | あり | `PATCH /api/tasks/{id}` |
| `task.delete` | `0x0b14` | `actio-task:write` | 1000 | あり | `DELETE /api/tasks/{id}` |
| `task.category.list` | `0x0b18` | `actio-task:read` | 1000 | なし | `GET /api/tasks/categories` |
| `task.category.register` | `0x0b19` | `actio-task:write` | 1000 | あり | `POST /api/tasks/categories` |
| `task.category.unregister` | `0x0b1a` | `actio-task:write` | 1000 | あり | `DELETE /api/tasks/categories/{name}` |
| `chat.command.admit` | `0x0b20` | `actio-chat:read` | 2000 | なし | `POST /api/chat/commands/access` |

どれも単発で答える。契約の番号 `0x0b` と、操作と error の番号は、AIFormat の台帳へ登録するまでの仮の割り当てである。

## 待受

`ACTIO_SERVICE_LINK_KEY` を設定したときだけ開く。設定しなければ、ほかの口の動きは何も変わらない。

| 設定 | 必須 | 内容 |
|---|---|---|
| `ACTIO_SERVICE_LINK_KEY` | - | Actio の秘密鍵。Ed25519 の PEM。改行を `\n` と書いてもよい |
| `ACTIO_SERVICE_LINK_CERNERE_KEYS` | 必須 | Cernere の鍵の指紋。小文字の hex 64 桁。Cernere が起動の記録に出す。鍵を替える間は、`,` で区切って 2 つ書ける |
| `ACTIO_SERVICE_LINK_CERNERE_URL` | 任意 | Cernere が別の PC にあるときの `wss://` のアドレス。省くと同じ PC の `cernere` につなぐ |
| `ACTIO_SERVICE_LINK_CONCORDIA` | 任意 | [Concordia への委託](delegation.md)をこの接続で送る。`local` か `wss://` のアドレス |
| `CERNERE_PROJECT_CLIENT_ID`、`CERNERE_PROJECT_CLIENT_SECRET` | 必須 | Actio の登録の資格。ログインで使う設定と同じもの |

Cernere と Concordia の `wss://` は起動時に Portus で解析する。ホストは必須。ポートを明記する場合は 1〜65535 とし、利用者情報とフラグメントは含めない。設定エラーにはアドレスを出さない。

- 「必須」は、鍵を設定したときの話である。足りない、または形が違うときは、設定の名前だけを書いて起動を止める。
- `ACTIO_SERVICE_LINK_CERNERE_KEYS` が無ければ、前の名前の `ACTIO_SERVICE_LINK_CERNERE_KEY` を同じ書き方で読む。両方あれば前者だけを使う。
- Cernere の鍵を替えるときは、先に Actio の設定へ新しい指紋を足して起動し直す。Cernere が替わった後に、古い指紋を消す。
- 同じ PC の中の接続だけを受け、名前は `actio`。別の PC からは受けない。
- 起動の記録に、Actio 自身の鍵の指紋を出す。Cernere に登録するときに、これと見比べる。
- Cernere につながるまでは、だれも認めない。止まるときは、受けた要求に答え終えるのを 1 秒まで待って接続を閉じ、その後も、動いている処理の終わりを待つ。

## 許可

1. 接続の相手と、要求ごとの資格は、Cernere の仕様の「受ける側の確かめ方」どおりに確かめる。違えば `ACTIO_UNAUTHENTICATED`。
2. 相手の登録に、操作の表の scope が無ければ、`params` の中身を見る前に `ACTIO_FORBIDDEN` で断る。
3. ローカルモードでは、同じ PC のプロセスが利用者の証明なしで HTTP の口を呼んだときと同じに扱い、PC の持ち主として動く。
4. 公開モード (`ACTIO_LOCAL_MODE=0`) では、scope ごとに次のとおり動く。サービスが、持ち主やほかの利用者として動くことはない。

| scope | 公開モードでできること |
|---|---|
| `actio-task:read` | `task.list`、`task.read`、`task.category.list`。サービス自身 (`service:<名前>`) として読む |
| `actio-task:write` | なし。`ACTIO_FORBIDDEN` |
| `actio-team:read` | なし。`ACTIO_FORBIDDEN` |
| `actio-chat:read` | `chat.command.admit`。動きはローカルモードと同じ |

scope が決めるのは、頼んでよい操作だけである。どのタスクが見えるかは、人と同じ[閲覧の範囲](../feature/task-visibility.md)で要求ごとに決める。
サービスに見えるのは、自分が作ったタスク、担当のタスク、自分が入っているチームのタスクで、ほかは見えない。

- チームのタスクを見せるには、Actio の管理者がサービスをチームに足す:
  `PUT /api/teams/{teamId}/members/service:<名前>` に `{"role":"member"}`。外せば、次の要求から見えない。
- チームに入ったサービスも、人が決める操作 (`X-Decided-By` の判断者など) はできない。
- `task.list` は、`scope` を省くと自分が作ったものだけを返す。見えるもの全部を読むには `scope=all`、一つのチームなら `team_id` を付ける。
- `task.category.list` は、サービス自身の分類だけを返す。

利用者の証明 (`subjectAuth`) は受けない。付いていれば `ACTIO_UNAUTHENTICATED` で断る。

書き込みも読み取りも、相手の名前、操作の名前、通したか断ったかを記録に残す。`params` と資格は残さない。

## 共通の形

`params` と応答は CBOR の map で、`contractVersion` は 1。要求に知らない key があれば `ACTIO_INVALID_ARGUMENT` で断る。

| 操作 | `params` |
|---|---|
| `auth.me`、`team.list`、`project.list`、`task.category.list` | 空の map |
| `task.list` | HTTP の口の query と同じ名前。すべて任意で、値は文字列か整数 |
| `task.read`、`task.delete` | `id` (文字列、必須) |
| `task.create` | `task` (map、必須)。中身は HTTP の本文と同じ |
| `task.update` | `id` (文字列、必須) と `changes` (map、必須)。`changes` は HTTP の本文と同じ |
| `task.category.register`、`task.category.unregister` | `name` (文字列、必須) |
| `chat.command.admit` | `guildId` と `channelId` (文字列、必須) |

応答は HTTP の口の JSON と同じ項目を持つ。違いは次の二つ。

- `task.create` には `created` (真偽) が付く。同じ `source` と `source_ref` の組のタスクが前からあって、それを返したときは `false`。
- 整数でない数と、2^53 − 1 を超える数は、10 進の文字列になる。CBOR の規則で運べないためで、プラグインのデータのほかには出ない。

### error

| 番号 | `code` | `retryable` | 条件 | 復旧 |
|---|---|---|---|---|
| `0x0b01` | `ACTIO_VERSION_UNSUPPORTED` | 0 | `contractVersion` が違う | 部品を上げる |
| `0x0b02` | `ACTIO_UNAUTHENTICATED` | 0 | 資格が違う、期限切れ、または利用者の証明が付いている | 資格を取り直す。続くなら登録を確かめる |
| `0x0b03` | `ACTIO_INVALID_ARGUMENT` | 0 | 項目が足りない、型や値域が違う、知らない項目がある。HTTP の 400 など | 要求を直す |
| `0x0b04` | `ACTIO_FORBIDDEN` | 0 | scope が無い。公開モードで、できない操作か、見えないタスク。HTTP の 401 と 403 | 管理者が scope を足すか、サービスをチームに足す |
| `0x0b05` | `ACTIO_NOT_FOUND` | 0 | 対象が無い。HTTP の 404 | 一覧を読み直す |
| `0x0b06` | `ACTIO_CONFLICT` | 0 | 今の状態とぶつかる。HTTP の 409 と 410 | 読み直してから決める |
| `0x0b07` | `ACTIO_TOO_LARGE` | 0 | HTTP の 413。または答えが 1 つのメッセージ (1 MiB) に入らない | 要求を小さくする。一覧は `limit` を下げる |
| `0x0b08` | `ACTIO_BUSY` | 1 | 接続ごとの要求の上限 | 時間を置く |
| `0x0b09` | `ACTIO_UNAVAILABLE` | 条件による | データベースなどが使えない (HTTP の 502、503、504) なら 1。内部の失敗は 0 | 時間を置く。書き込みは、結果を読み直してから決める |

`message` は HTTP の口の `error` の文と同じで、内部の失敗では `internal error` だけを返す。

- 書き込みの答えを受け取れなかったときは、済んでいることがある。`task.create` は `source` と `source_ref` の組を変えなければ、もう一度送っても増えない。
- 接続が切れても、受けた書き込みは止めない。

## 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 鍵の設定が無い | 口が開かず、HTTP と WebSocket は今までどおり動く |
| 鍵があり、Cernere の指紋が無い、または形が違う | 起動が止まり、記録に設定の名前だけが出る |
| 登録に無い鍵 | 接続が成り立たず、要求は届かない |
| `actio-task:read` を持つ相手の `task.list` | `GET /api/tasks` と同じ項目 |
| `actio-task:read` だけの相手の `task.delete` | `ACTIO_FORBIDDEN`。タスクは残る |
| 公開モードで、`actio-task:read` を持つ相手の `task.list` | 見えるタスクだけ。無ければ空の一覧 |
| 公開モードで、サービスが入っていないチームや、ほかの人のタスクの `task.read` | `ACTIO_FORBIDDEN` |
| 公開モードで、サービスをチームから外した後の要求 | そのチームのタスクは見えない |
| 公開モードの、書き込みとチームの操作 | scope があっても `ACTIO_FORBIDDEN`。何も書かない |
| ほかのサービス宛て、ほかの鍵、前の世代、期限切れの資格 | どれも `ACTIO_UNAUTHENTICATED` |
| 利用者の証明が付いた要求 | `ACTIO_UNAUTHENTICATED` |
| 動いている間に、相手の登録が消える | 張ってある接続が切れ、次の要求は届かない |
| 本文の形が違う `task.create` | `ACTIO_INVALID_ARGUMENT` と、HTTP と同じ文 |

試験は `cpp/tests/service_link.cpp`。Cernere の代わりと鍵は、試験のたびにその場で作る。

## まだしていないこと

- 公開モードでの書き込みと、チームとプロジェクトの一覧。だれの名前で書くか、どこまで見せるかを決めてから開ける。
- 利用者の証明を受けること。証明が取り消されたことを知る仕組みと一緒に足す。
- 別の PC からの接続と、変化を送り続ける操作。
- Actio からほかのサービスを呼ぶこと。使うのは [Concordia への委託](delegation.md)だけで、ほかは今の口のまま変えない。
- 今の HTTP の口をやめること。使う側が全部移ってから、別に決める。
