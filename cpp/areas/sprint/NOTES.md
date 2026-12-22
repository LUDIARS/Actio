# sprint — Node 版との違いと未決事項

## 範囲

- 移した: 担当 17 行の経路 (フェーズ、スクラムマスター、自律スプリント)、名乗った要求の境界、定期処理 `sprint-gates`・`autonomous-sprint`、`actio/sprint/gates.hpp`。
- フェーズの判定は Terpsichore の C++ 版にあり、`terpsichore/store/engine.hpp` からだけ使う。判定に頼る実装は `terpsichore/` に置く。
- Terpsichore を取得できないビルドには、フェーズと自律スプリントの経路も定期処理も無い。`gateView` は 503 を返す。役の付け外しと境界は残る。
- 時刻・指紋・`request_hash`・保存する JSON は Node と同じ値。JSON のキーの順も値の一部なので、列や項目を並べ替えない。

## Node と違う所

| 場所 | Node | C++ | 理由 |
|---|---|---|---|
| 400 の文言 | zod の文言 | 固定の文 | Z1 |
| NUL を含む文字列 | DB で失敗して 500 | 400 | Z2 |
| 境界 (order 500) | `/api/*` 全体。無い経路でも 403 | 同じ。無い経路は 02 の受け皿の経路 (`/{rest:*}`) が受けるので、境界も掛かる | 受け皿が無い組み合わせでは 404 になる |
| 遮断照会の応答の読み方 | 本文を読まずに捨てる | 本文を最後まで読む | `portus::fetch` の作り。5 秒以内に本文が終わらない応答は、200 でも「確認不能」になる (安全側) |
| 判断の時刻 | 要求を受けた時 | ロックを取った後 | `Moment` を 1 回だけ作り、1 つの判断の全部の行に同じ値を入れる |
| 履歴の並び | `revision` が同じ行の順は不定 | `event_id` で決める | `Gate::all` が分けて読むため |
| Concordia の転送応答 (3xx) | `fetch` が追う | 追わず、失敗として扱う | `portus::fetch` の作り |
| 配送に失敗したときの `last_error` | `fetch failed` か時間切れの文 | どちらも `fetch failed` | `portus::FetchError` が区別しない |
| 会話の応答が壊れているときの文 | zod や JSON の文 | 固定の文 | Z1 と同じ理由 |
| 本文の片方だけのサロゲート | そのまま保存 | U+FFFD | Portus の JSON の読み取り。Concordia へ送る内容は `keep` で読むので変わらない |

## 共通の読み書き (`store/gate.hpp`)

- `transact` は Node の `GateDatabase.transaction` と同じ順でロックを取る (`lockPlanScopes`)。
- `Gate::all` は件数の上限なしに読む (`src/db/all_rows.hpp`)。渡す SQL に `LIMIT` は付けない。

## 照合

- 役の付け外しと境界は `cpp/parity/sprint_roles.mjs`。フェーズ・自律スプリント・定期処理の suite は Terpsichore の `cpp/parity/` にある。
- Cernere の本人照合が成功する場合は Node と並べて流せない (WebSocket の代役が無い)。`tests/terpsichore/dialogue.cpp` で見る。
