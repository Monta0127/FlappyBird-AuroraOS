# Flappy Bird for AuroraOS

ニンテンドー3DS用カスタムOS **AuroraOS**（[TeamAuroraOS/AuroraOS](https://github.com/TeamAuroraOS/AuroraOS)）で動く、
Flappy Bird 風のゲームです。C SDK（`AURC`形式）で書かれていて、`FlappyBird.bin` 1ファイルで動きます。

> 非公式のファンメイドです。原作の画像・音声・ソースは一切使っていません。ピクセルアートは本家の雰囲気に似せて
> **すべてコードで一から描き**、効果音も初回起動時にアプリ自身が合成します。

| タイトル | Get Ready | プレイ中 | Game Over |
|---|---|---|---|
| ![title](preview/title.png) | ![ready](preview/ready.png) | ![play](preview/play.png) | ![over](preview/over2.png) |

（上が3DSの上画面、下がタッチ画面。画像はPC上のテスト環境で出したものです）

## 使い方

1. `FlappyBird.bin` を SDカードの `SD:/Aurora/Apps/C/` に置く（ビルドは下記）
2. Home Menuから **FlappyBird** を起動する（Files/Terminalからでも可）

| 画面 | 操作 |
|---|---|
| タイトル | **A** または **PLAY** ボタン（タッチ）で始める ／ **SCORE** ボタンでベストスコアとメダル ／ **SETTINGS** ボタンで設定 ／ **B**・**START** で終了 |
| 設定 | 行をタップ（または ↑↓ で選んで **A**・←→）で値を切り替え ／ **BACK**・**B**・**START** で戻る（自動で保存） |
| Get Ready / プレイ中 | **A・B・X・Y・↑・L・R** または **下画面をタップ** で羽ばたく |
| プレイ中 | **START** または **PAUSE** ボタンで一時停止（もう一度 START か RESUME ボタンで再開） |
| Game Over | **A** または **OK** ボタンでタイトルへ |
| いつでも | **HOME** でHome Menuへ戻る |

遊び方は本家と同じで、土管の隙間を通るたびに1点です。**10 / 20 / 30 / 40点でブロンズ・シルバー・ゴールド・プラチナ**のメダルがもらえます。
昼か夜か、鳥の色（黄・青・赤）は初期設定ではタイトルに戻るたびにランダムに変わります（設定で固定できます）。

ベストスコアは `SD:/Aurora/Apps/C/FlappyBird/best.txt` に保存されます（消すとリセット）。

### 設定

タイトルの **SETTINGS** から変更でき、`SD:/Aurora/Apps/C/FlappyBird/settings.txt` に保存されます。

* **BIRD**: RANDOM / YELLOW / BLUE / RED（鳥のスキン）
* **BACKGROUND**: RANDOM / DAY / NIGHT
* **SOUND**: ON / OFF（効果音）

RANDOM はタイトルに戻るたびに選び直します。設定画面の下にクレジット（Monta0127）を表示しています。

### 効果音

初回起動時に `SD:/Aurora/Apps/C/FlappyBird/` へ `wing.wav` `point.wav` `hit.wav` `die.wav` `swoosh.wav` を作ります。
好きなWAV（8/16bit PCM）に**差し替えれば**そちらが鳴り、**消せば**次の起動で作り直します。
音が出るのはHome Menu・Files・Terminalから起動したときだけです（SDKの仕様）。

## 画面の作り

3DSの画面は横長（上400×240・下320×240）で、本家の縦長とは形が違うため、次のようにしました。

* **上画面**: ゲーム本体（空・街並み・植え込み・土管・地面・鳥・スコア・Get Ready・Game Over・スコアボード・メダル）
* **下画面**: タッチ用のボタン（PLAY / SCORE / OK / PAUSE / RESUME）。背景は上画面と同じ景色

本家の見た目の特徴（水色の空、ストライプの地面、緑の土管、羽ばたく鳥、白い縁取り付きの大きなスコア、
オレンジの太字ロゴ、ヒット時の白フラッシュ、画面切り替えのフェード、落下時の鳥の回転、
Game Overのスコアボードの「NEW」やメダルのきらめき）は再現してあります。「Rate」ボタンと広告はありません。

## ビルド

`FlappyBird.bin` を作るには **devkitARM**（`arm-none-eabi-gcc`）が必要です（FTPServerと同じです）。

```sh
export DEVKITPRO=/opt/devkitpro
export DEVKITARM=$DEVKITPRO/devkitARM
export PATH=$DEVKITARM/bin:$PATH
./build.sh
```

AuroraOSのSDKは隣の `../AuroraOS` を使います（`AURORA_ROOT=/path ./build.sh` で変更可）。
`git clone https://github.com/TeamAuroraOS/AuroraOS ../AuroraOS` で取得できます。

## 作りの要点

```
src/
  main.c        ゲーム本体（状態機械、物理、描画、効果音の合成）
  art.h         ドット絵データ（7x9のフォント、鳥、翼、手のアイコン）
  FlappyBird.icon  Home Menuのアイコン
host/           PCでのテスト環境（下記）
preview/        スクリーンショット
```

* **固定60Hzのロジック**: 描画が遅れてもゲームの速さが変わらないよう、`sys_micros()` で経過時間を測り、
  1コマに必要な回数だけ1/60秒ぶんの更新を行います。
* **描画の軽量化**: 3DSのARM9は134MHzで、400×240の画面全体をアルファ合成するのは重いので、
  動かない背景（空・街・植え込み）は起動時に画面メモリの形で保存して `memcpy` で戻し、地面は8ピクセル周期の
  柱8本をコピーして流しています。下画面は内容が変わったときだけ描き直します。
* **文字**: ロゴ・数字・ボタンの文字は `art.h` の7x9ドットのフォントから、縁取り付きの画像として起動時に作ります
  （OSのフォントファイルには依存しません）。

## PCでのテスト

`host/` に、`src/main.c` をそのまま PC（macOS/Linux の `cc`）で動かすための小さなSDK代役（`shim.c`）があります。
画面はメモリ上の配列で、時間は1フレーム=1/60秒、入力はテストが与えます。

```sh
host/build.sh
host/build/harness shots 1 /tmp/fb      # 画面を /tmp/fb_*.ppm に保存（host/ppm2png.py でPNGに）
host/build/harness bot 1 36000          # 自動プレイ（遅延なし）。何点まで行くかを表示
host/build/harness human 1 36000 3      # 人間らしい反応遅延（フレーム数）つき
host/build/harness fuzz 1 100000        # ランダム入力で長時間動かす（ASAN/UBSAN付き）
```

## 確認できていること／いないこと

PC上（上記のテスト環境）で確認したこと:

* 全画面の見た目（タイトル／Get Ready／プレイ／ヒット／Game Over／スコア／一時停止、昼夜・鳥3色）を目で確認
* 遅延なしの自動プレイは36000フレーム（10分）死なずに遊べた＝**クリア不能にはなっていない**。
  反応が3フレーム（50ms）遅れるボットの平均が約130点、4フレームで約20点、6フレームで約2点
* ランダム入力を約40万フレーム（ASAN/UBSAN付き）流して、クラッシュ・メモリ違反・状態の固まりなし
* 生成したWAVが標準的な16bit PCM（22.05kHz）としてPythonの `wave` で読めること
* devkitARMで警告なしにビルドでき、`AURC` コンテナになること

**まだ実機（3DS）では動かしていません。** 次の点は実機での確認待ちです:

* 60fpsで動くか（描画を軽くしてあるが、実測はしていない）。足りない場合も、ゲームの速さは変わらずコマ数だけ減る作りです
* 効果音の音量・音色、タッチの反応、ボタンの位置
* AuroraOSの上画面を直接書き換える描画（`gfx_framebuffer`）の挙動

実機で動かして問題があれば、まず上の3点を疑ってください。

## ライセンス

**GPL-3.0**（`LICENSE`）。このアプリはAuroraOSのSDKとOSのコード（GPL-3.0、一部GPL-2.0）をリンクしているため、
AuroraOSと同じ条件で公開しています。非公式のファンメイドで、原作・AuroraOSの開発元とは関係ありません。
クレジット: Monta0127
