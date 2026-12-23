# screens

画面の HTML を組み立てて返す area。方針と分け方は [撤廃の設計](../../../spec/feature/node-removal.md) 3.4。

- `html.hpp`: HTML のひな形。Portus の `portus/markup.hpp` に置き換える予定 (同 3.8)。Actio の名前を持ち込まない。
- `dispatch`: 同じプロセスの中で API の経路を呼ぶ。登録がすべて済んだあとの表を写すので、`configure` で経路を変える area は、名前の順でこの area より前に置く。
- `screen`: 画面の共通部分。フォームの値は `field()`、API は `get()`・`send()` で読む。
- `parts`: 選択肢、名前付きの欄、結果の知らせ。同じ見た目のものはここから使う。
- `menu`: メニュー、配色、利用者の表示。
- `help`: `/help` と、ほかの画面が題名の横に置く「?」(`helpButton`)。使う画面の CSS の先頭に `@import "/help.css";` を書く。文は `help_data.cpp`。
- `dashboard`: `/`。`Accept` に `text/html` があるか、`ui.js` が部分を読むときだけ画面を返す。それ以外は platform の経路が今までの JSON を返す。
- `api_keys`: 新しいシークレットは、発行のフォームの応答にだけ出す。303 で移すと、どこかに置くことになるため移さない。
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
