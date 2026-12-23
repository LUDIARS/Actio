# screens

画面の HTML を組み立てて返す area。方針と分け方は [撤廃の設計](../../../spec/feature/node-removal.md) 3.4。

- `html.hpp`: HTML のひな形。Portus への追加を提案中 (同 3.8)。Actio の名前を持ち込まない。
- `dispatch`: 同じプロセスの中で API の経路を呼ぶ。登録がすべて済んだあとの表を写すので、`configure` で経路を変える area は、名前の順でこの area より前に置く。
- `screen`: 画面の共通部分。フォームの値は `field()`、API は `get()`・`send()` で読む。
- `parts`: 選択肢、名前付きの欄、結果の知らせ。同じ見た目のものはここから使う。
- `menu`: メニュー、配色、利用者の表示。
- CSS と JavaScript は `cpp/web/public/`。画面ごとの JavaScript は作らない。

画面を足すとき:

1. `<画面>.cpp` に経路を書き、`screen.hpp` に関数を 1 つ、`register.cpp` に呼び出しを 1 行足す。
2. いまの画面の inline style は `cpp/web/public/<画面>.css` に移す。
3. `tests/<画面>.cpp` で、API に何を頼むか、断られたときに入力が残るか、値がエスケープされるかを確かめる。
4. `praesidium.json` に新しい `.cpp` を登録する。

気を付けること:

- `field()` は新しい `std::string` を返す。`portus::trim(screen.field(...))` のように、その場で `string_view` にして持ち続けない。いったん変数に入れる。
- ひな形の中に `)"` があるときは、`R"html(...)html"` と書く。`<textarea>` の直後には改行を 1 つ入れる (最初の改行はブラウザが捨てるため)。
- 部分の差し替えの対象には `id` を付け、値が空でも同じ `id` の要素を返す。
- 断られた POST は、フォームと知らせだけを返す。一覧を作り直すと、読み込んだ続きの行が消える。
- 確かめる窓は `<dialog>` を使う。`prompt()` は使わず、`<dialog>` の中のフォームで聞く。

## グループと通知 (`/groups`、`/notifications`)

いまの画面と違う所。

- 選んだグループと通知のタブがアドレスに入る。読み直しても残る。
- 作っていないもの。どれもいまの画面で押しても何も残らない: グループのモジュール設定 (API が 500)、Webhook のテスト送信 (API が 501)、
  通知設定のタブ (「保存」が API を呼ばない)、Webhook のプラットフォーム・送信方法・Bot のトークンと宛先 (PostgreSQL の表に列が無く、保存されない)。
- テンプレートの言語を空にして更新すると消える。いまの画面では前の値が残る。
- 招待の検索は「検索」ボタンか Enter でもできる。Enter はだれも招待しない。
- 終わった Webhook の Secret は、POST の応答の画面にだけ出る。アドレスにも Cookie にも入れない。
- グループの変更の知らせは、`groups.changed` (同じ人の別の窓) と、WebSocket のコマンドが送る `group.*` を聞く。
