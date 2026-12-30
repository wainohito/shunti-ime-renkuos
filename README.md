# shunti IME for RenkuOS（テスト版）

[shunti IME](https://github.com/shuntilettuce/Japanese-IME-for-HarmonyOS-next)（shuntilettuce さん作）を RenkuOS に移植した日本語入力です。小さなニューラルモデル（shuntelligence S9）と、CC BY-SA のデータを含まない「クリーン辞書」で変換します。

- 変換はすべてパソコンの中で行います。通信はしません。
- 64 ビット版（x86_64）と 32 ビット版（x86_gcc2h）があります。
- 非公式の移植です。**不具合は上流の shunti IME ではなく、このリポジトリの [Issues](https://github.com/wainohito/shunti-ime-renkuos/issues) へ**お願いします。

## インストール

[Releases](https://github.com/wainohito/shunti-ime-renkuos/releases) から、お使いの RenkuOS に合うファイルをダウンロードします。

| RenkuOS | ファイル |
|---|---|
| 64 ビット | `shunti_ime-0.1.0-3-x86_64.hpkg` |
| 32 ビット | `shunti_ime-0.1.0-3-x86_gcc2.hpkg` |

どちらかわからないときは、ターミナルで `getarch` を実行すると `x86_64` か `x86_gcc2` と表示されます。

ダウンロードしたフォルダーで、ファイルを指定して入れます（再起動は不要です）。

    pkgman install ./shunti_ime-0.1.0-3-x86_64.hpkg

アンインストールは `pkgman uninstall shunti_ime` です。学習データも消すときは `~/config/settings/shunti-ime` フォルダーを削除してください。

32 ビット版の変換には SSE2 のある CPU（Pentium 4、Pentium M、Atom 以降）が必要です。

## 使い方

Deskbar の入力方式のアイコンから「shunti IME」を選びます（または Alt+Space で切り替え）。選ばれているときは**緑色の「あ」**が出ます。Mozc も入っている場合は、Alt+Space で先に Mozc が選ばれることがあるので、アイコンの色で見分けてください。

| キー | 動作 |
|---|---|
| スペース | 変換、次の候補 |
| Enter | 確定 |
| ← → | 文節の移動 |
| Shift + ← → | 文節の長さを変える |
| 1〜9 | 候補を番号で選ぶ |
| F7 | カタカナにする |
| Esc | 取り消し |
| 半角/全角 | ひらがなと直接入力の切り替え |

アイコンを右クリックして「shunti IME」のメニューを開くと、ライブ変換、全角スペース、句読点、「学習しない」を設定できます。

## 知っておいてほしいこと

- **入力した語を学習し、`~/config/settings/shunti-ime` に保存します。** パスワード欄かどうかは区別しません。パスワードなどを打つときは直接入力にするか、「学習しない」をオンにしてください。
- 標準のターミナルでは、変換中の文字がカーソル位置ではなく画面下の別ウィンドウに出ます。カーソル位置で変換したいときは [TerminalJ+](https://github.com/wainohito/terminalj-plus) を使ってください。
- 単語登録の画面はまだありません。
- 変換のプロセスが落ちても、次のキー入力で自動的に起動し直します。直後に半角/全角キーを押すと入力方式が Roman に切り替わることがありますが、もう一度押せば戻ります。

## テストのお願い

仮想マシンの RenkuOS で、StyledEdit と TerminalJ+ の動作を確認しています。次のことはまだ試せていないので、結果を教えてもらえると助かります。

- 実機での動作と、特に古いパソコンでの変換の速さ
- Qt アプリ、WebPositive、Firefox などでの入力
- 長く使ったときの安定性

Issue には次のことを書いてください。**スクリーンショットやログに、見られて困る文章が入っていないか確認してから**貼ってください。

- RenkuOS のバージョン（`uname -a` の結果）と 64/32 ビットの別
- パソコンの機種か CPU
- 使ったアプリと、打ったキー、起きたこと

## ビルド

Linux でのクロスビルドです。ビルド済みの RenkuOS のソースツリーが必要で、`GEN` にその `generated` フォルダーを指定します。

    ./fetch-data.sh                                  # 辞書とモデル（77 MB）を取得
    make GEN=~/renku/generated                       # x86_64
    make ARCH=x86_gcc2h GEN=~/renku/generated.x86_gcc2h

- `src/relay.cpp`：input_server に入るアドオン。キーを `shunti_im` に渡すだけの小さなもの（gcc 2 でもビルド可能）
- `src/` のその他：変換と候補ウィンドウを受け持つ別プロセス `shunti_im`。[Mozc の RenkuOS 移植](https://github.com/wainohito/mozc)の入力部分をもとにしています
- `upstream/`：shunti IME の変換エンジン（無改変、元のコミットは `upstream/UPSTREAM`）

## ライセンス

- 移植部分：BSD-3-Clause（[LICENSE](LICENSE)）
- 変換エンジンとモデル：MIT、Copyright (c) 2026 shuntilettuce（[upstream/LICENSE](upstream/LICENSE)）
- クリーン辞書：MIT、BSD-3-Clause（Mozc）、IPAdic、パブリックドメイン（[data/LICENSE.txt](data/LICENSE.txt)）
