---
title: Concordia への委託
type: interface
service: actio
domain: planning-support
status: implemented
updated: 2026-12-26
---

# Concordia への委託

計画の画面で選んだタスクを、[サービス間の接続](service-link.md)を使って Concordia に任せるための決まり。Actio は頼む側で、
操作の形は Concordia の定義 (契約 `0x0c`) に従う。画面の使い方と、対象のタスクの選び方は [テルプシコラ](../feature/terpsichore.md) にある。

実装: `cpp/src/wire/concordia_desk.cpp` (接続)、`cpp/areas/plansupport/delegation/` (委託の追いかけ)、
`cpp/areas/plansupport/terpsichore/execution_routes.cpp` (画面の口)

## いつ使うか

| `ACTIO_SERVICE_LINK_CONCORDIA` | 委託の送り方 |
|---|---|
| 無い | 今までどおり HTTP で送る。この文書の決まりは効かない |
| `local` | 同じ PC の Concordia へ、サービス間の接続で送る |
| `wss://…` | 別の PC の Concordia へ、サービス間の接続で送る |

- `ACTIO_SERVICE_LINK_KEY` が無ければ読まない。鍵があって、値が上のどれでもなければ起動を止める。
- Cernere に、Actio が Concordia を呼んでよい組が要る。
- 設定を変えても、前の送り方で始めた委託は、前の送り方のものとして扱う。もう一方の口へ送り直すことはない。

## 使う操作

| 番号 | `operation` | 使い方 |
|---|---|---|
| `0x0c01` | `delegation.submit` | 頼む。答えを 5 秒まで待つ。`requestKey` は `terpsichore:<委託の ID>` |
| `0x0c02` | `delegation.watch` | 変わったことを知るためだけに使う。状態は読まない |
| `0x0c03` | `delegation.read` | 状態を読む。一度に 50 件まで |

- 受付の応答は `created` が真偽値で `delegation.requestKey` が要求と一致することを確かめる。
- 読み取りでは要求した番号が `delegations` (要求順) と `missing` に合わせてちょうど一度ずつ現れることを確かめる。応答に不整合があれば、その組の状態を確定せず再照会する。
- 同じ委託の要求は、いつ送っても同じ中身になる。委託の行に書いた値だけから作る。
- Actio は `delegation.withdraw` を使わない。取り下げは Concordia の画面で行う。
- `CONCORDIA_UNAUTHENTICATED` のときは、資格を取り直して一度だけやり直す。

## 委託の行

新しい表や列は足さない。`terpsichore_runs` の `run_id` に、この送り方の印を付ける。

| `run_id` | 意味 |
|---|---|
| `delegation:` | 頼む前か、受け付けた答えをまだ見ていない |
| `delegation:<番号>` | Concordia が受け付けた。番号は Concordia が付けたもの |
| ほか、または null | HTTP で送った委託 |

印は、最初に送る前に書く。送る途中で止まっても、起動した後に同じ `requestKey` で送り直せるので、委託は一つのまま残る。
API の応答の `runId` には、印を除いた番号だけを出す。

| Concordia の委託 | 行の `state` |
|---|---|
| `final` が真で `done` | `completed` |
| `final` が真で、ほか | `failed` |
| `final` が偽で `unknown` | `unknown` |
| `final` が偽で、ほか (知らない語を含む) | `running` |

`completed` と `failed` になった行は、後から変えない。

## 画面の口への影響

どれも `/api/teams/{teamId}/planning/terpsichore/execution` の下にある。

| 口 | サービス間の接続を使うとき |
|---|---|
| `GET /templates` | `templates` は空で、`chosenOnApproval` が真。任せる AI は、持ち主が Concordia で承認するときに選ぶ |
| `POST` | 行を控え、一度だけ送って答える。受け付けたら 202 |
| `GET` | データベースと、最後に聞いた様子だけで答える。Concordia を待たない。`remoteStatus` は委託の `state`、`remoteReason` は Concordia の説明 |

`POST` の失敗:

| 状態 | 条件 | 行 | 復旧 |
|---|---|---|---|
| 409 | Concordia が断った。プロジェクトが登録に無い、Actio からの委託を認めていない、形が合わない | `failed` | 登録を直して、もう一度始める |
| 502 | 届いたか分からない、または Concordia が混んでいる | `unknown` | 何もしなくてよい。つながり次第、同じ委託を自動で送り直して確かめる |

`remoteStatus` と `remoteReason` は、このプロセスが最後に聞いた値で、データベースには残さない。再起動した直後は null になる。

## 追いかけ

- 起動したときと、その後は 1 分ごとに、終わっていない委託を全部見直す。番号の無いものは送り直し、あるものは読んで、見守りの無いものを
  見守る。1 分ごとの仕事は `ACTIO_BACKGROUND_JOBS=1` のときだけ動く。動かさないときは、`GET` で様子を見たときに見直す。
- 見守りから知らせが来たら、すぐに読む。
- 見守りは 24 時間で終わる。委託が続いていれば、次の見直しで新しく見守る。見守りの終わりを、委託の失敗とはみなさない。
- 送り直しを断られても、行を `failed` にしない。前に送った分が届いていることがあるため。
- Concordia が番号を知らないと答えたら、行はそのままにして、記録に残す。

## 状態と受け入れケース

| 入力・状況 | 期待結果 |
|---|---|
| 設定が無い | 今までと同じ要求が HTTP で出る |
| 委託を始め、持ち主がまだ承認していない | 202。画面に「Concordia で承認を待っています」と出る |
| 受け付けた後に答えが消える | 502。次の見直しで同じ委託を見つけ、二つ目はできない |
| 委託の途中で Actio が再起動する | 見守り直し、結果が一つに決まる |
| 委託の途中で Concordia が再起動する | 見守りが切れ、次の見直しで続ける |
| 承認を待って 24 時間を超える | 行は `running` のまま。見守りだけが新しくなる |
| 人が決めないと進めない (`needs-human`) | 行は `failed`。`remoteReason` に理由 |
| プロジェクトが Concordia に無い | 409。もう一度始められる |

試験は `cpp/areas/plansupport/tests/delegation.cpp` (追いかけ)、`cpp/tests/delegation_link.cpp` (接続)、
`cpp/areas/plansupport/tests/terpsichore/execution.cpp` (画面の口。判断機を含めてビルドしたときだけ)。

## まだしていないこと

- 委託の変化を、画面へ push で送ること。今は「実行状態と残件を確認」で読む。
- 自律スプリントの委託。今までどおり HTTP で送る。
- 今の HTTP の送り方をやめること。
