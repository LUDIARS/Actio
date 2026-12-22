# cpp/areas — 移植の担当ごとの置き場所

1 つのディレクトリが 1 つの area。CMake が `*/register.cpp` を見つけて組み込むので、経路を足すために
`main.cpp`・`CMakeLists.txt`・ほかの area を変える必要はない。API は [`actio/area.hpp`](../include/actio/area.hpp)、
分担と共通の決まりは [設計書](../../spec/feature/portus-migration-design.md)。

```
<name>/register.cpp            void register_<name>(actio::Area& area) を actio 名前空間に定義する (必須)
<name>/**/*.cpp                実装。tests/ 以外は自動で拾う
<name>/include/actio/<name>/   ほかの area に見せるヘッダ
<name>/tests/*.cpp             1 ファイル = 1 CTest (actio_area_<name>_<file>)
<name>/contracts/, contracts.json   契約の述語と登録の断片
<name>/NOTES.md                Node と違う所、未決事項
```

`<name>` は英小文字・数字・下線。経路は具体的な区切りが変数より先に一致し、同じ method と path を 2 か所で
登録すると起動時に失敗する。定期処理は `ACTIO_BACKGROUND_JOBS=1` のときだけ動く。Node 版と同じ DB に対して
両方で動かさない。

middleware の order (小さいほど外側):

| order | 中身 |
|---:|---|
| 100 | request id |
| 200 | access log |
| 250 | ローカルモードの境界 (access)。通さない要求はここで 403 |
| 300 | CORS |
| 400 | セキュリティヘッダー |
| 500 | スクラムマスターの境界 |
| 600 | acting-for の記録 |
