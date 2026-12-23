# screens

画面の HTML を組み立てて返す area。方針と分け方は [撤廃の設計](../../../spec/feature/node-removal.md) 3.4。

- `html.hpp`: HTML のひな形。Portus の `portus/markup.hpp` に置き換える予定 (同 3.8)。Actio の名前を持ち込まない。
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

## ログイン無しの画面

- `plain`: メニュー、名前、JavaScript の無い枠。だれが開いても同じ HTML になる。`Screens` はログインを求めるので、`Area` に直に登録する。
- `/public/issues` は、`isPublicRead` (契約 C-103) に足して、ローカルモードの境界の外に置く。いまの画面は `actio-web` がファイルとして返すので境界を通らないが、新しい画面は `actio_backend` が返すため。境界の外では持ち主とみなさない。
- 境界の外に出すのは `/public/issues` ちょうどだけ。末尾に `/` が付くと断る。
