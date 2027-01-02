# Actio のセットアップ

## 要るもの

- CMake 4.2 以上
- C++23 のコンパイラ (Windows は Visual Studio 2026、Linux は GCC 13 以上と Ninja)
- PostgreSQL (libpq を含む)、OpenSSL 3。Linux は ICU も要る
- [Portus](https://github.com/LUDIARS/Portus) と [Lorica](https://github.com/LUDIARS/Lorica) の clone
- `ui.js` のテストを流すなら、Chromium、Chrome、Edge のどれか

Portus と Lorica は、`LUDIARS_WORKSPACE` の下から探す。既定は、Windows が `E:/Document/Ars`、ほかはこのリポジトリの隣。
別の場所なら `PORTUS_SOURCE_DIR` (`Portus/cpp`) と `LORICA_SOURCE_DIR` で渡す。

## 1. 取得

```bash
git clone https://github.com/LUDIARS/Actio.git
cd Actio
git submodule update --init   # 非公開の部品。権限が無ければ飛ばしてよい
```

## 2. ビルドとテスト

```bash
cmake -P scripts/check.cmake
```

## 3. 設定

`DATABASE_URL` などを環境変数で渡すか、暗号化した config に保存する。

```bash
# ACTIO_CONFIG_KEY (32 バイト以上) を環境に入れてから、JSON を標準入力で渡す
bin/actio_admin seal < local-settings.json
```

| 名前 | 中身 |
|---|---|
| `DATABASE_URL` | PostgreSQL の接続先 |
| `ACTIO_PORT` | `actio_backend` のポート |
| `ACTIO_WEB_PORT` | `actio_web` のポート |
| `ACTIO_URL` | `actio_web` から見た `actio_backend` の場所 |
| `FRONTEND_URL` | 画面を開くアドレス。通知のリンクなどに使う。無いと起動しない |
| `ACTIO_LOCAL_MODE` | `1` で、この PC からの接続を持ち主として扱う |
| `ACTIO_BACKGROUND_JOBS` | `1` で定期処理を動かす。1 つの DB に対して 1 つのプロセスだけで `1` にする |
| `JWT_SECRET` | ログインの確認の鍵。ローカルモードでは無くてよい |
| `VESTIGIUM_LOGS_DIR` | ログのファイルを置く場所。無ければ `./logs` |

## 4. 配置と起動

```bash
cmake -P scripts/deploy.cmake   # ビルドし、DB の表を最新にし、bin/ に置く
bin/actio_backend
bin/actio_web
```

ブラウザで `http://127.0.0.1:<ACTIO_WEB_PORT>/` を開く。
常用の PC では、Excubitor が `excubitor.catalog.yaml` のとおりに配置と起動を行う。

## 困ったとき

- **`Actio startup failed`:** 続く文に、足りない設定の名前が出る。
- **DB の表が足りない:** `bin/actio_admin db-check cpp/sql` が、足りないものを 1 行ずつ出す。
- **`Terpsichore C++ not found`:** 非公開の部品が無い。スプリントの段階の判断など、それを使う経路だけが外れる。
