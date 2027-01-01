# 0.96インチIPS付きドングル

Seeed XIAO 0.96'' IPS Display (nRF52840) と付属の XIAO nRF52840 Plus を、Rokibo Rev.2 のドングルとして使えます。
Plus には `rokibo_rev2-dongle-plus-ips.uf2` を書き込みます。
左右には通常のドングル構成と共通の `rokibo_rev2-left.uf2` と `rokibo_rev2-right-peripheral.uf2` を使います。 [Seeed の製品資料](https://wiki.seeedstudio.com/getting_started_0.96_inch_display_nrf52840/) [ビルド設定](../build.yaml)

## Plus への移行

1. 旧ドングルで Studio を使って設定を変更している場合は、必要な内容を控えます。
   設定と BLE のペアリング情報はドングル本体に保存されています。
2. Plus のリセットボタンを素早く2回押し、`XIAO-BOOT` に `rokibo_rev2-dongle-plus-ips.uf2` をコピーします。
3. 旧ドングルの電源を切り、左右と Plus をペアリングします。
   左右が旧ドングルとペアリング済みの場合は、[README の設定リセット手順](../README.md#centralを切り替えるときの書き込み)に従って左右のボンドを消去し、左右の通常ファームウェアを書き戻します。
   左を先に起動して接続を待ち、その後に右を起動すると、初回のペアリング順を左、右に揃えられます。 [Seeed の UF2 書き込み手順](https://wiki.seeedstudio.com/getting_started_0.96_inch_display_nrf52840/#what-if-the-upload-fails-or-the-board-is-not-detected)

## 画面の読み方

横向き160×80ピクセルの画面に、入力の行き先と左右の状態を表で表示します。
起動時は Rokibo のマークとロゴ文字を、横向きで画面いっぱいに約3秒表示します。
通常画面のヘッダーには、絵柄とロゴ文字、入力の送信先、キー表示の配列（JIS／US）を並べます。
ロゴは Rokibo リポジトリの `rokibo-logo-transparent.svg` を液晶向けに変換したものです。

| 表示 | 意味 |
| --- | --- |
| ヘッダー右側 | `USB` は入力の送信先が USB。`BT 2` は入力の送信先が BLE プロファイル2。`BT 2 OPEN` は未登録、`BT 2 OFF` は登録済みホストに未接続。 |
| `L` / `R` | 左側と右側の行。右側をまだ判別できていない間は、BLE のスロット番号 `1` / `2` を表示。 |
| `BAT` | 電池残量の棒グラフと値。50%以上は緑、20%以上は黄、20%未満は赤。`--` は未接続か、残量をまだ取得できない状態。ZMK の残量キャッシュは初期値と切断時に0を使うため、0%も `--` と表示します。 |
| `RSSI` | ドングルが受信した電波の強さ（dBm）と4段階の棒グラフ。0に近いほど強い。-60以上は4本、-70以上は3本で緑、-80以上は2本で黄、それより弱いと1本で赤。約1秒ごとに測り、直近の値をならして表示します。 |
| `DROP` | ドングル起動後の切断回数。 |
| 下段の左 | 現在アクティブな最上位レイヤーの番号と名前。既定の Base は0。 |
| 下段の中央と右 | 中央は現在有効な修飾キー。右は最後に押した通常キーの文字や名前（`a`、`Enter`、`F10` など）。キー名を表示していない間にトラックボールを動かすと、向きの矢印と移動量を表示。 |

画面に残量が出るため、このファームウェアは既定で左右の電池残量をPCに送りません。
PCでも表示する場合は、[READMEの手順](../README.md#usb接続時に左右の電池残量を表示する)で有効にします。

左右の判別には、トラックボールの設定の問い合わせを使います。
応答したほうを右側とし、結果はドングルに保存します。
判別には、更新版の `rokibo_rev2-right-peripheral.uf2` が右側に必要です。
切断回数には、接続した後の電源オフやスリープによる切断も含まれます。
再接続後も回数は残り、100回以上は `99+` と表示します。
ドングルを再起動すると0に戻ります。

キー表示は、短いタップでも読めるよう、通常キーを離してから約0.7秒残します。
修飾キーが3種類以上ある場合は、`C`（Ctrl）、`S`（Shift）、`A`（Alt）、`G`（GUI）の略号を使います。
文字表示は、ボタンで選んだ JIS／US 配列と Shift の状態に従います。
選択中の配列はヘッダーの右端に出ます。
この選択は画面上の文字表示に使い、送信するキーコードとホスト側の配列設定はそのままです。
Caps Lock や IME でホスト側が変換した結果は表示に反映されません。

トラックボールの移動量は、画面の更新間隔（約0.1秒）ごとにセンサーのカウントを合計した値です。
止めてから約0.7秒で消えます。
CPI を上げると、同じ動きでも値が大きくなります。
Rokibo Studio で設定した倍率、回転、軸の反転を適用する前の値なので、回転や反転を設定している場合は矢印とカーソルの向きが異なります。
スクロール中も同じ値を表示します。

## ボタンとトラックボール設定

**KEY1 の短押し**で通常画面、`TRACKBALL`、センサー画面の順に切り替えます。
**KEY1 を約0.7秒以上押して離す**と、文字表示を JIS／US で切り替えて通常画面に戻ります。
初期値は JIS で、選択はドングルを再起動しても保持されます。
**KEY2 の短押し**でバックライトを点灯または消灯します。
**KEY2 を約0.7秒以上押して離す**と、バックライトが 100% → 75% → 50% → 25% → 100% の順に切り替わります。
切り替え時は `BL 75%` のように設定値を表示します。
パーセントは PWM のオン時間の割合で、100% は連続点灯です。
消灯中に KEY1 または KEY2 を短押しすると、同じ画面が選択済みの明るさで点灯します。
消灯中に KEY2 を長押しすると、次の明るさで点灯します。
明るさの初期値は 100% で、選択は再起動後も保持されます。
両ボタンはドングル内の画面操作に使います。 [Seeed のボタン配置](https://wiki.seeedstudio.com/getting_started_0.96_inch_display_nrf52840/#pin-map)

### 自動消灯

画面焼けを防ぐため、最後の操作から15秒たつと液晶の表示とバックライトを切ります。
消灯までの時間は [Rokibo Studio で変更](#設定の変更)できます。
自動消灯した画面は、キー入力、トラックボール、KEY1／KEY2 のどれかを操作すると点灯します。

画面の ON と OFF は、KEY2 の短押しか `&ips IPS_TOG` で切り替えます。
画面が点いていれば消して OFF にし、消えていれば点けて ON にします。
選択はドングルを再起動しても保持されます。初期値は ON です。

OFF の間は、キー入力やトラックボールの操作では点灯しません。
画面の切り替え、ロゴの表示、明るさの変更をしたときは、OFF のまま一時的に点灯します。
一時的な点灯は、文字を入力していても15秒で消えます。その前に消すには、KEY2 の短押しか `&ips IPS_TOG` を使います。
起動時のロゴは OFF でも表示し、表示が終わると消灯します。

自動消灯中に `Settings` レイヤーのキーを押すと、その時点で画面が点灯します。
続けて `&ips IPS_TOG` を押すと、点いている画面を消す操作になり、OFF に切り替わります。

### キーボードからの操作

`&ips` ビヘイビアをキーに割り当てると、キーボードから画面を操作できます。
既定では `Settings` レイヤーの右側に割り当てています。 [キーマップ](../config/rokibo_rev2.keymap)
Studio では `Dongle Display` という名前で、ほかのキーにも割り当てられます。

| 割り当て | 動作 | 既定のキー（`Settings` レイヤー） |
| --- | --- | --- |
| `&ips IPS_LOGO` | ロゴを全画面に表示。KEY1 の短押しか、ほかの画面のキーで戻る | Y |
| `&ips IPS_STATUS` | 通常画面を表示 | U |
| `&ips IPS_BALL` | `TRACKBALL` 画面を表示 | I |
| `&ips IPS_SENSOR` | センサー画面を表示 | O |
| `&ips IPS_BRI` | 明るさを切り替え | P |
| `&ips IPS_TOG` | [ON と OFF](#自動消灯) の切り替え | J |
| `&ips IPS_ON` / `&ips IPS_OFF` | 点灯して ON にする／消灯して OFF にする | なし |
| `&ips IPS_NEXT` / `&ips IPS_PREV` | 次／前の画面を表示。消灯中は点灯だけする | なし |

画面のないドングルや right central 構成では、`&ips` キーを押しても何も起きません。

### 設定の変更

次の値は、Rokibo Studio の「ディスプレイ」で変更できます。
変更はドングルに保存され、ロゴの表示時間は次の起動から、ほかの項目はすぐに反映されます。
Studio のサブシステムは `rokibo__display` で、全項目の読み取りと一括保存に対応しています。 [要求の定義](../proto/rokibo/display/display.proto)

| Studio の項目 | キー | 範囲 |
| --- | --- | --- |
| 自動消灯までの時間（秒） | `auto_off_seconds` | 0〜86400 |
| 起動ロゴの表示時間（ミリ秒） | `logo_ms` | 0〜60000 |
| 緑で表示する下限（%） | `battery_good` | 1〜100 |
| 黄で表示する下限（%） | `battery_low` | 1〜100 |
| キー表示の配列 | `layout_us` | `false`（JIS）／`true`（US） |

緑の下限は黄の下限以上にします。小さい値は保存できません。
DYA Studio などで1項目ずつ変更して逆転した場合は、黄の下限を緑の下限としても使います。
配列は KEY1 の長押しで切り替える値と共通です。
以前のファームウェアで選んだ配列は、更新後の初回起動時に引き継ぎます。

Studio で保存する前の既定値は、`config/rokibo_rev2_xiao_ips.conf` を作って書くと変更できます。
変更後はビルドし直して Plus に書き込みます。Studio で保存した値がある項目は、そちらを使います。 [設定の定義](../boards/shields/rokibo_rev2_xiao_ips/Kconfig.defconfig)

| 設定 | 既定値 | 内容 |
| --- | --- | --- |
| `CONFIG_ROKIBO_DISPLAY_AUTO_OFF_SECONDS` | `15` | 自動消灯までの秒数。OFF の間の一時的な点灯にも使う。`0` で自動消灯しない。同じ画面を長時間表示すると、画面焼けのおそれがある。 |
| `CONFIG_ROKIBO_DISPLAY_LOGO_MS` | `3000` | 起動時にロゴを表示する時間（ミリ秒）。`0` で省略する。 |
| `CONFIG_ROKIBO_DISPLAY_BATTERY_GOOD` | `50` | 電池残量を緑で表示する下限（%）。`BATTERY_LOW` 以上にする。 |
| `CONFIG_ROKIBO_DISPLAY_BATTERY_LOW` | `20` | 電池残量を黄で表示する下限（%）。これより低いと赤になる。 |
| `CONFIG_ROKIBO_DISPLAY_DEFAULT_LAYOUT_US` | `n` | `y` にすると、キー表示の初期値が US になる。KEY1 の長押しか Studio で選んだ配列が保存されていれば、そちらを使う。 |

### トラックボール設定の表示

| 表示 | Rokibo Studio で対応する項目 |
| --- | --- |
| `CPI` | 右側の PMW3610 に適用された CPI |
| `Move` | カーソル感度の倍率 |
| `Scroll` | スクロール量の倍率 |
| `Min` | トラックボールの最短レポート間隔（ms） |
| `Scroll layers` | スクロールに切り替わるレイヤーの番号 |

最下段の `X` と `Y` は、通常画面と同じ[移動量](#画面の読み方)を軸ごとに表示したものです。
右と下が正の値で、止めてから約0.7秒で0に戻ります。

値の変更と保存は Rokibo Studio で行います。
ドングルにある設定値は画面を開いている間に追従します。
CPI と最短レポート間隔は、点灯中に `TRACKBALL` 画面を表示している間だけ右側へ約2秒ごとに問い合わせます。
右側にも更新版の `rokibo_rev2-right-peripheral.uf2` を書き込むとこの2項目が表示されます。
右側が未接続か、値を取得できない場合は `--` と表示します。
すでにペアリング済みの機器を更新するときは、通常の UF2 を上書きできます。

## センサー画面

出荷時ダッシュボードの `MOTION` と `MIC` を参考に、XIAO のディスプレイ基板にある IMU とマイクの値を1枚に表示します。 [Seeed の出荷時ダッシュボード](https://github.com/Seeed-Projects/Display-Gadgets/blob/main/code/example/096_nRF52840/0715_DashBoard_096_nRF52840/0715_DashBoard_096_nRF52840.ino)

| 表示 | 値 |
| --- | --- |
| `ACC g` | X、Y、Z の加速度。静止中も重力が含まれる。 |
| `GYR d/s` | X、Y、Z の角速度（度毎秒）。 |
| `MIC` | 音の振幅の RMS に応じて伸びる段階式のバー。 |
| `Peak` | 直近の読み取りで得た PCM サンプルの、平均値からの振れ幅の最大値。 |

センサー画面が点灯している間だけ計測し、マイクの PCM サンプルは画面用の値に集約した後で破棄します。
値を取得できない場合は `--` と表示します。
IMU の I2C 配線は D4／D5、マイクの PDM 配線は D0／D1 です。 [Seeed の配線資料](https://wiki.seeedstudio.com/getting_started_0.96_inch_display_nrf52840/#pin-map)

## 液晶の接続

現在の Zephyr 4.1 の固定リビジョンには Plus 専用のボード定義がないため、ZMK の `xiao_ble//zmk` に IPS 用シールドを組み合わせています。
Zephyr の Seeed 0.96 インチ用シールドに合わせ、4線 SPI の ST7735R ドライバーを使います。
MADCTL の MY と MV で横向きにし、表示オフセットは x=0、y=24 です。
基板の色順は MADCTL で指定し、LVGL の RGB565 データは上位バイトから送ります。 [IPS シールドの設定](../boards/shields/rokibo_rev2_xiao_ips/rokibo_rev2_xiao_ips.overlay) [Zephyr の Seeed XIAO Display Gadgets](https://docs.zephyrproject.org/latest/boards/shields/seeed_xiao_display_gadgets/doc/index.html)

| 液晶信号 | XIAO ピン | nRF52840 GPIO |
| --- | --- | --- |
| SCK | D8 | P1.13 |
| MOSI | D10 | P1.15 |
| CS | D2 | P0.28 |
| DC | D3 | P0.29 |
| RESET | D17（基板パッド21） | P1.03 |
| バックライト | D18（基板パッド22） | P1.05 |

Seeed の Arduino 例は RESET を `38` と指定しています。
この構成では LCD 基板のパッド21と Plus 基板のパッド21を照合し、P1.03 を指定しています。 [LCD 基板の回路図](https://files.seeedstudio.com/wiki/Display_Gadgets/resources/schematic/XIAO%200.96%27%27%20IPS%20Display%20%28nRF52840%29%20Schematic.pdf#page=4) [Plus 基板の回路図（ZIP）](https://files.seeedstudio.com/wiki/XIAO-BLE/Seeed_Studio_XIAO_nRF52840_Plus_SCH_PCB_v1.1.zip)

## コードの構成

`src/ips/` は液晶基板の制御と共通の画面部品、`src/dongle_ui/` は Rokibo 固有の画面です。

| ファイル | 役割 |
| --- | --- |
| [`ips/display.h`](../src/ips/display.h) | ボタン、自動消灯、画面の切り替え。表示する画面は `ips_ui` で受け取る。 |
| [`ips/behavior.c`](../src/ips/behavior.c) | `&ips` ビヘイビア。画面のないファームウェアにも入る。 |
| [`ips/backlight.h`](../src/ips/backlight.h) | 点灯、消灯、明るさと、その保存。 |
| [`ips/metrics.h`](../src/ips/metrics.h) | 項目名と値を並べる画面。 |
| [`ips/split_link.h`](../src/ips/split_link.h) | 左右の接続状態、電池残量、RSSI、切断回数。 |
| [`ips/board_sensors.h`](../src/ips/board_sensors.h)、[`ips/sensor_page.h`](../src/ips/sensor_page.h) | 液晶基板の IMU とマイク、その画面。 |
| [`dongle_ui/ui.c`](../src/dongle_ui/ui.c) | 画面の一覧と順番、起動ロゴ。 |
| [`dongle_ui/status_page.c`](../src/dongle_ui/status_page.c)、[`dongle_ui/trackball_page.c`](../src/dongle_ui/trackball_page.c) | 通常画面と `TRACKBALL` 画面。 |
| [`dongle_ui/key_display.h`](../src/dongle_ui/key_display.h)、[`dongle_ui/motion.h`](../src/dongle_ui/motion.h) | 押したキーの文字と、トラックボールの移動量。 |
| [`dongle_ui/settings.h`](../src/dongle_ui/settings.h) | Studio で変更できる画面の設定。 |

### 項目を追加する

`TRACKBALL` 画面の項目は、[`dongle_ui/trackball_page.c`](../src/dongle_ui/trackball_page.c) の `metrics` で決めています。
値を文字列にする関数を書き、この配列に加えます。
関数が `false` を返すと `--` と表示します。

```c
static bool read_uptime(char *text, size_t size, const void *data) {
    snprintk(text, size, "%u s", k_uptime_get_32() / 1000);
    return true;
}

{.title = "Up", .read = read_uptime},
```

1画面は4行で、1行に2項目が入ります。`.wide = true` の項目は1行を使います。
入りきらない項目は表示せず、ログに警告を出します。
現在の `TRACKBALL` 画面は4行とも埋まっているため、項目を増やすときは既存の項目と入れ替えるか、画面を追加します。

### 画面を追加する

[`dongle_ui/ui.c`](../src/dongle_ui/ui.c) の `pages` に加えます。
KEY1 で切り替える画面は `IPS_LOGO` より前に置きます。
画面を直接開く `IPS_*` の番号は、[`display.h`](../include/dt-bindings/rokibo/display.h) に未使用の値で追加し、Studio で選べるよう [`ips/behavior.c`](../src/ips/behavior.c) の `commands` にも加えます。
既存の番号は Studio で保存したキーマップに残っているため、変更しません。

## 実機での確認項目

- USB 接続後に画面が点灯し、文字の向き、色、画面端の欠けを確認できる。
- 起動時に Rokibo のロゴが表示され、自動で通常画面に切り替わる。
- 左右のキー、トラックボール、USB Studio が使える。
- 左右を順に切断すると、対応する `L` / `R` の行が `--` になり、`DROP` が1増える。再接続すると回数はそのままで電池残量と RSSI が表示される。
- 出力先とレイヤーを切り替えると表示が追従する。
- Shift を押しながら `2` を押すと、下段の中央に `Shift`、右に JIS では `"`、US では `@` が出る。`F10` はどちらの配列でもそのまま表示される。
- 通常画面でトラックボールを動かすと、下段の右に動かした向きの矢印と移動量が出て、止めると消える。キーを押すとキー名が優先される。
- `TRACKBALL` 画面でトラックボールを動かすと、最下段の `X` と `Y` が変わり、止めると0に戻る。スクロールレイヤーでも変わる。
- KEY1 の長押しで JIS／US が切り替わり、ドングルの再起動後も選択が保持される。
- Studio の「ディスプレイ」で5項目を変更すると、ロゴの表示時間は次の起動から、ほかはすぐに反映され、再起動後も保持される。KEY1 で切り替えた配列は、Studio で読み直すと表示される。
- 以前のファームウェアで US を選んでいた場合、更新後も US のまま表示され、その後の切り替えも再起動後に保持される。
- KEY1 で画面が切り替わり、KEY2 でバックライトが切り替わる。
- KEY2 を長押しするたびに明るさが変わり、再点灯や再起動で選んだ明るさに戻る。
- Studio で倍率と CPI を変更すると、`TRACKBALL` 画面の表示が追従する。
- センサー画面で基板を傾けたり回したりすると `ACC` と `GYR` が変わり、マイクの近くで音を出すとバーが伸びる。
- 15秒操作しないと消灯し、キー入力で点灯する。`&ips IPS_TOG` で消した後は、文字を入力しても消えたままになる。
- `&ips IPS_TOG` で消してからドングルを再起動すると、ロゴの表示後に消灯し、文字を入力しても消えたままになる。もう一度 `&ips IPS_TOG` で点灯して再起動すると、ロゴの後に通常画面が出る。
- `&ips IPS_TOG` で消した後に Y でロゴを表示すると、文字を入力し続けても15秒で消灯する。その前に `&ips IPS_TOG` を押すとすぐ消え、もう一度押すと点灯する。
- `Settings` レイヤーの U、I、O で画面が切り替わり、Y でロゴが表示される。J で点灯と消灯が切り替わる。
