# Flappy Bird for AuroraOS

[English](README.en.md)

ニンテンドー3DS用カスタムOS **AuroraOS**（[TeamAuroraOS/AuroraOS](https://github.com/TeamAuroraOS/AuroraOS)）で動く、Flappy Bird 風のゲームです。`FlappyBird.bin` 1ファイルで動きます。

> 非公式のファンメイドです。原作の画像・音声・ソースは一切使っていません。ドット絵はコードで描き、効果音もアプリ自身が生成します。

| タイトル | Get Ready | プレイ中 | Game Over |
|---|---|---|---|
| ![title](preview/title.png) | ![ready](preview/ready.png) | ![play](preview/play.png) | ![over](preview/over2.png) |

（上が上画面、下がタッチ画面）

## 概要

タップして羽ばたき、土管の隙間を抜けていくゲームです。土管を1本抜けるごとに1点、土管か地面に当たるとゲームオーバーです。
**10 / 20 / 30 / 40点でブロンズ・シルバー・ゴールド・プラチナ**のメダルがもらえます。ベストスコアは保存されます。

上画面は本家に近い見た目（水色の空、街並み、流れるストライプの地面、緑の土管、縁取り付きのスコア、オレンジの文字、メダル付きスコアボード）でゲームを表示し、下画面はタッチボタンです。

## インストール

[Releases](../../releases) の `FlappyBird.bin` を SDカードの `SD:/Aurora/Apps/C/` に置き、Home Menuから **FlappyBird** を起動します。

## 操作

| 画面 | 操作 |
|---|---|
| タイトル | **A** または **PLAY** で開始 ／ **SCORE** でベストスコアとメダル ／ **SETTINGS** で設定 ／ **B**・**START** で終了 |
| 設定 | 行をタップ（または ↑↓ で選んで **A**・←→）で切り替え ／ **BACK**・**B**・**START** で戻る |
| プレイ中 | **A・B・X・Y・↑・L・R** または **下画面をタップ** で羽ばたく ／ **START** または **PAUSE** で一時停止 |
| Game Over | **A** または **OK** でタイトルへ |
| いつでも | **HOME** でHome Menuへ |

## 設定

* **BIRD**: RANDOM / YELLOW / BLUE / RED
* **BACKGROUND**: RANDOM / DAY / NIGHT
* **SOUND**: ON / OFF

設定とベストスコアは `SD:/Aurora/Apps/C/FlappyBird/` に保存されます。効果音は初回起動時にここへ生成され（`wing.wav` `point.wav` `hit.wav` `die.wav` `swoosh.wav`）、好きなWAVに差し替えられます。音が出るのは、Home Menu・Files・Terminalから起動したときだけです。

## クレジット

* **Monta0127**: このアプリの作者
* **AuroraOS Team**: このアプリの土台である [AuroraOS](https://github.com/TeamAuroraOS/AuroraOS) とC SDK

## ライセンス

GPL-3.0（`LICENSE`）。SDKとOSのコードをリンクしているため、AuroraOSと同じ条件です。
原作およびその制作者とは関係ありません。
