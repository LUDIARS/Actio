# cpp/areas — 移植の担当ごとの置き場所

1 つのディレクトリが 1 つの area。CMake が `*/register.cpp` を見つけて組み込むので、経路を足すために
`main.cpp`・`CMakeLists.txt`・ほかの area を変える必要はない。API は [`actio/area.hpp`](../include/actio/area.hpp)、
分担と共通の決まりは [設計書](../../spec/feature/portus-migration-design.md)。

```
<name>/register.cpp            void register_<name>(actio::Area& area) を actio 名前空間に定義する (必須)
<name>/**/*.cpp                実装。tests/ 以外は自動で拾う
<name>/include/actio/<name>/   ほかの area に見せるヘッダ
<name>/tests/*.cpp             1 ファイル = 1 CTest (actio_area_<name>_<file>)
<name>/contracts/*.hpp         契約の述語 (1 ファイルに 1 つ)。登録は cpp/augur.contracts.json
<name>/NOTES.md                Node と違う所、未決事項
<name>/terpsichore/**/*.cpp    判定の部品 (lib/terpsichore) を使う実装。部品が無い環境ではビルドから外れる
<name>/tests/terpsichore/*.cpp 同じく、そのテスト
```

判定の部品は非公開の submodule にあり、取得できない環境がある。`register.cpp` は、部品を使う経路の登録と include を
`#if ACTIO_HAS_TERPSICHORE` で囲む。公開の API は `#include "terpsichore/….hpp"`。部品は Actio のヘッダを使わないので、
DB・HTTP・権限の確認は area の側に置く。別の場所の部品で試すときは `ACTIO_TERPSICHORE_DIR` にそのパスを入れて
`scripts/cpp-cloud.sh golden` を流す。

C++ のファイルは、必ず 1 つの Anatomia のドメインに入れる。正本は `spec/domains/*.domain.json` の `membership` で、1 行目の
`// Domain: <name>` はその写し (AIFormat §C8.7)。area の外のファイルを足すときは、両方を同じ PR で書く。

`<name>` は英小文字・数字・下線。経路は具体的な区切りが変数より先に一致し、同じ method と path を 2 か所で
登録すると起動時に失敗する。定期処理は `ACTIO_BACKGROUND_JOBS=1` のときだけ動く。1 つの DB に対して
1 つのプロセスだけで動かす。

middleware の order (小さいほど外側):

| order | 中身 |
|---:|---|
| 100 | request id |
| 200 | access log |
| 240 | 画面を開く移動 (screens)。よそのリンクから開けるようにする |
| 250 | ローカルモードの境界 (access)。通さない要求はここで 403 |
| 300 | CORS |
| 400 | セキュリティヘッダー |
| 500 | スクラムマスターの境界 |
| 600 | acting-for の記録 |
| 650 | タスク・グループ・PM の変更を WebSocket で知らせる (screens) |
