# chat — Node 版と違う所、写した動作、残り

対象: `/api/teams/chat/*`・`/api/teams/{teamId}/chat/*`・`/api/chat/commands/*` の 12 経路と、30 秒ごとの定期処理 `chat`。

## 07 (スプリント) を待っている部分

- フェーズの状態を読む `actio/sprint/gates.hpp` は、宣言だけが PR #155 にあり、いまの実装は常に 503 を返す。
  つなぐと定期処理のその接続の回が毎回失敗になるので、実装が入るまで `runtimeHooks` は `phases.view` を空にしている。
  つなぐときは `runtime.cpp` の `runtimeHooks` に 1 行足す (要求ごとに新しい `Call` を作り、`actio::sprint::gateView` を呼ぶ)。
- 空の間、終わっていないスプリントか保管前のチャンネルがあるチームでは、スプリントの投稿と「活動中のスプリントはありません」の
  投稿の両方を止める。あるのに「ない」と投稿しないため。取り込み・審査・配送・議論はそのまま動く。
- 投稿の本文と状態の進み方 (`sprint_publication.cpp`) は実装済みで、`tests/delivery.cpp` が Node 版の `sprintSummary` の出力と比べている。
  つないだ後の parity は未実施。

## Node 版と違う所 (応答の status と本文は同じ)

| 場所 | Node | C++ | 理由 |
|---|---|---|---|
| `GET state`・`GET logs` | 部分ごとに別のトランザクション | 1 つのトランザクション | 途中で変わった行が混ざらない。ロックのキーは同じ |
| 定期処理の `surface`・`intake`・`outbox` の読み取り | 全チームを読んでから絞る | 対象のチームだけを読む | 1 クエリ 1,024 行の上限。ロックは Node と同じ `chat-catalog` |
| 配送の失敗の理由 (`lastError`) | 相手の応答が JSON でないとき V8 の文言 | Portus の文言 | 画面の `error` に出る。通信の失敗と時間切れは Node の文言に合わせた |
| Discord の権限の値 | 桁数に上限なし | 64 ビットまで。超えたら処理を失敗にする | いまの Discord の権限は 64 ビットに収まる |
| 記録 1 件の大きさ | 上限なし | 1 MiB (Portus の 1 値の上限)。超えると 503 か処理の失敗 | スレッドの全文を持つ受付が、およそ 35 万字を超えたとき |
| 本文が上限を超えた要求 | 503 を返す | 503 を返して、本文を読まずに接続を閉じる | Portus の動作。送り終える前に切れるので、クライアントによっては通信の失敗に見える |

## 写した Node 版の動作 (直していない)

- 審査で目的・変更・完了条件が無いと、`reviewer.ts` と `intake-requirements.ts` の両方が質問を足し、同じ趣旨の質問が 2 つずつ並ぶ。
- 自分で処理を決めていない失敗は、Bot の token の未設定なども含めてすべて 503 になる。
- `POST local-project` は `team_members` の `leader` だけを見る。ローカルの持ち主でも、Cc から同期したチームでは 403 になる。
- 接続の `joinDiscussion` は保存されるが、どの処理も読まない。議論参加は `discussion-setting` だけで決まる。

## 確かめたこと、確かめていないこと

- parity: `chat` (経路)、`chat_discord` (署名と応答)、`chat_cycle` (定期処理の 1 回分。Discord・Slack は Concordia の中継の代役、Discutere も代役)。
- 直接の Discord (`https://discord.com`) と LLM の審査 (`ACTIO_INTAKE_LLM_*`) は接続先を代役にできない、または独立モード専用なので parity に無い。
  Discord は `tests/` の代役だけで確かめた。LLM の審査は、応答の検査を Concordia の審査と共有しているほかは未確認。
- 本物の Discord・Slack・Concordia・Discutere・LLM には、どれも接続していない。
- Node 版と C++ を同じ DB で同時に動かし、投稿が重ならないことを手元で 1 度確かめた。suite には入っていない。

## 土台への要望

- 定期処理に停止の合図が無い。Node は停止時に実行中の要求を打ち切るが、C++ は終わるまで待つ (Discutere の 1 要求で最長 100 秒)。
  `Call` に取り消しの印があれば、`Remote::cancel` にそのまま渡せる。
