# Rokibo の ZMK ファームウェア

rightをcentralにする構成と、USBに挿したXIAO nRF52840をcentralにするドングル構成を、同じキーマップでビルドできます。
**Central**は左右のキー位置をキーマップで解釈し、アクティブレイヤーを管理して、USBまたはBluetoothでホストにキーやポインターの入力を送ります。
**Peripheral**はキー位置やセンサーの入力をBLEでcentralに送ります。

## 使い方

組み立て済みの本体の使い方は、[スタートガイド](docs/user-guide.md)を参照してください。
ドングルを使う場合は、[ドングルガイド（作成中）](docs/user-guide-dongle.md)も参照してください。

## 構成と書き込むUF2

| 書き込み先 | right central構成 | ドングル構成 |
| --- | --- | --- |
| right | `rokibo_rev2-right.uf2` | `rokibo_rev2-right-peripheral.uf2` |
| left | `rokibo_rev2-left.uf2` | `rokibo_rev2-left.uf2` |
| XIAO nRF52840 ドングル | — | `rokibo_rev2-dongle.uf2` |
| XIAO nRF52840 Plus + 0.96インチIPS | — | `rokibo_rev2-dongle-plus-ips.uf2` |

GitHub Actionsは、[build.yaml](build.yaml)の6ターゲットをまとめてビルドします。
表の5ファイルに加え、設定消去用の`rokibo_rev2-reset.uf2`が生成されます。
配布版の6ファイルは、[GitHub Releases](https://github.com/ihiroky/zmk-config-rokibo_rev2/releases/latest)からダウンロードできます。
すべてのターゲットは、Zephyr 4.1 の ZMK 用 XIAO BLE バリアント `xiao_ble//zmk` を使います。
ローカルでも GitHub Actions と同じコンテナでビルドできます。 [ローカルビルド手順](docs/dya-studio-migration.md#ローカルビルド)

Plus への移行手順と画面表示の読み方は、[0.96インチIPS付きドングル](docs/dongle-xiao-ips-display.md)を参照してください。

## リリースする

バージョンは`vMAJOR.MINOR.PATCH`の形で付け、最初のリリースは`v1.0.0`とします。
上げる桁は、使っている人が更新するときの影響で決めます。

| 桁 | 上げるとき |
| --- | --- |
| MAJOR | 設定の消去、左右とドングルの再ペアリング、PCのBluetooth登録のやり直しのどれかが必要になる |
| MINOR | それらが不要で、機能の追加や既定の動作の変更がある |
| PATCH | それらが不要で、不具合の修正だけを含む |

1. リリースする`main`のコミットにタグを付けてpushします。

   ```bash
   git tag v1.0.0
   git push origin v1.0.0
   ```

   GitHub Actionsが全ターゲットをビルドし、6ファイルを添付したReleaseを下書きで作ります。
   タグを付けたコミットのメッセージに`[skip ci]`があると、タグをpushしてもビルドは始まりません。
   その場合は`gh workflow run build.yml --ref v1.0.0`で開始します。
2. [Releases](https://github.com/ihiroky/zmk-config-rokibo_rev2/releases)で下書きを開き、変更点と、設定の消去や再ペアリングの要否を記入します。
   下書きの本文は[テンプレート](.github/release-notes-template.md)と、マージしたPRの一覧から作られます。
3. 内容を確認して公開します。
   公開するまで、下書きは一般の利用者には見えません。

## キーとトラックボールの処理

| 機能 | right central構成 | ドングル構成 |
| --- | --- | --- |
| キーの読み取り | rightとleftがそれぞれ担当 | rightとleftがそれぞれ担当 |
| キーマップとレイヤーの管理 | right | ドングル |
| PMW3610の読み取り | right | right |
| カーソル移動とスクロール | right | rightが移動量をBLEで送り、ドングルが処理 |
| 修飾キー付きのボール操作 | right | — |
| USB/Bluetooth HIDとZMK Studio | right | ドングル |
| RGBステータス表示 | rightとleft | rightとleft |

ドングル構成では、rightの`zmk,input-split`がPMW3610のX/Y移動量を転送します。
ドングルの入力リスナーは、その移動量をカーソル移動または`SCROLL_MACRO`レイヤーでの横・縦スクロールに変換します。
right central構成では、ベースレイヤーでの修飾キー付きのボール操作でワークスペース操作、ズーム、コピーと貼り付けを実行できます。
左右のRGB LEDはバッテリーや接続状態の表示に使われます。
ドングル構成では、レイヤー状態はドングルが管理するため、左右のLEDにレイヤー色は表示されません。

復帰後に入力が止まる場合の観測結果と切り分け手順は、[ドングル構成のスリープ復帰調査](docs/dongle-resume-investigation.md)を参照してください。
右側の上3段でディープスリープから起床できなかった事象は、[右側のディープスリープ復帰不良](docs/right-deep-sleep-wake.md)にまとめています。
ボールをしばらく触らなかった後の動き出しの遅れと消費電流の兼ね合いは、[PMW3610のREST3サンプリング間隔の検討](docs/pmw3610-rest3-sampling.md)にまとめています。

DYA Studio の拡張機能を導入する方針と実機での確認手順は、[DYA Studio への移行計画](docs/dya-studio-migration.md)にまとめています。
Rokibo 専用の設定画面 [Rokibo Studio](https://ihiroky.github.io/rokibo-studio/)（[ソース](https://github.com/ihiroky/rokibo-studio)）については、[Rokibo Rev.2 向け Studio の要件と設計](docs/rokibo-studio-design.md)を参照してください。

## Studio のロックを解除する

Studio は起動時にロックされています。キーマップの読み書きなどを行う前に、キーボードで解除します。

1. central を USB で接続します。
2. `Tab` キー、`Backspace` キーの順に押したままにして、`C` または `,` キーを押します（Settings レイヤーの `&studio_unlock`）。
3. Studio で接続します。

Studio の操作がないまま10分経つか、出力先が USB から Bluetooth に切り替わると、再びロックされます。ブラウザで接続を切っただけではロックされません。
解除キーの隣には `&bootloader` があり、押し間違えると書き込みモードに入ります。左手側ではもう一方の隣に `&central_reset` があり、押し間違えると central が再起動します。

## DYA Studio でランタイムマクロを使う

1. [構成表](#構成と書き込むuf2)で使う central の UF2 を確認し、書き込んでから USB で接続し、[ロックを解除](#studio-のロックを解除する)します。 [DYA Studio](https://studio.dya.cormoran.works/)
2. DYA Studio の「マクロ&コンボ」でマクロを作成し、実行するキー操作を設定して保存します。作成時に割り当てられたスロット番号を確認します。
3. キーマップ画面で使いたいキーに「Runtime Macro」を割り当て、そのスロット番号を指定してキーマップを保存します。ソースで割り当てる場合は `&rmacro 0` のように記述し、`0` を対象のスロット番号に置き換えます。 [Runtime Macro の使い方](https://github.com/cormoran/zmk-feature-runtime-macro#user-guide)

## USB接続時に左右の電池残量を表示する

[zmk-split-battery-tray](https://github.com/bogamie/zmk-split-battery-tray)を使うと、GNOMEのトップバーに左右の電池残量を表示できます。
拡張とudevルールをインストールし、`rokibo_rev2-dongle.uf2`を書き込んだドングルをUSBで接続します。
ディスプレイ付きドングルでは、後述の設定を変えたビルドが必要です。
左右の表示が逆の場合は、拡張の設定で `Swap left and right` を有効にします。

左右の電池残量をPCに送るかどうかは、`CONFIG_ROKIBO_HOST_BATTERY_REPORT`で決まります。
USBとBluetoothの両方に効きます。

| UF2 | 既定 |
| --- | --- |
| `rokibo_rev2-dongle.uf2` | 送る |
| `rokibo_rev2-dongle-plus-ips.uf2` | 送らない（画面に残量が出るため） |

ディスプレイ付きドングルでこの拡張を使うには、[rokibo_rev2_xiao_ips.conf](boards/shields/rokibo_rev2_xiao_ips/rokibo_rev2_xiao_ips.conf)に`CONFIG_ROKIBO_HOST_BATTERY_REPORT=y`を追加してビルドします。
標準のドングルで送らないようにするには、[rokibo_rev2_dongle.conf](boards/shields/rokibo_rev2/rokibo_rev2_dongle.conf)に`CONFIG_ROKIBO_HOST_BATTERY_REPORT=n`を追加します。
どちらの設定でも、ドングルの画面とLEDの残量表示は変わりません。
送らない設定でも、Bluetoothで接続したPCにはドングル自身の電池残量が表示されることがあります。ドングルに電池はないので、この値に意味はありません。

## ドングル構成での右側の電池持ち

right centralをホストにBLE接続する場合、rightはleftとの分割接続とホストとの接続を維持します。
ドングル構成ではrightのBLE接続先はドングル1台です。
ZMKのnice!nano測定データでは、接続中の待機電流のうち通信分は、ホスト1台と接続したcentralが約0.51 mA、peripheralが約0.02 mAで、差は約0.49 mAです。 [ZMKの電流データ](https://github.com/zmkfirmware/zmk/blob/main/docs/src/data/power.js)

RokiboのPMW3610は、ボールの動きが止まってから約0.13秒（128 ms）でRUNからREST1へ移るのが既定です。
センサー単体の典型電流は1.8 V側でRUNが600 µA、REST1が36 µA、REST2が16 µA、REST3が7 µAです。
両構成でセンサーが休止すると、右側全体の待機電流に占めるBLEの割合が大きくなり、ドングル化による電池持ちの差が出やすくなります。
ボール操作中は両構成でセンサーが動作し、ドングル構成のrightは移動量をBLEで送ります。 [右側のセンサー設定](boards/shields/rokibo_rev2/rokibo_rev2_right.conf#L16) [PMW3610データシート](https://www.alldatasheet.com/html-pdf/899003/PIXART/PMW3610DM-SUDU/1597/7/PMW3610DM-SUDU.html)

ZMK Power Profilerでnice!60、split、250 mAh、ホスト1台、ディープスリープ50%、照明とディスプレイなしを指定すると、平均電流はcentralが約263 µA、peripheralが約37 µAです。
電池持ちは約34日と約238日で、約7.1倍の差になります。
この50%は、BLE接続を切るキーボード全体のディープスリープに入っている時間の割合です。
Rokiboのrightでは両構成ともディープスリープを有効にしており、無操作のタイムアウトはZMK既定の15分です。 [ZMK Power Profiler](https://zmk.dev/power-profiler) [計算式](https://github.com/zmkfirmware/zmk/blob/main/docs/src/components/power-estimate.js) [Rokiboのスリープ設定](boards/shields/rokibo_rev2/rokibo_rev2_right.conf#L7) [ZMK v0.3の電源管理設定](https://v0-3-branch.zmk.dev/docs/config/power)

センサー、電源回路、RGBステータスLEDなどの影響を見るため、nice!60の試算にバッテリー側の平均電流を両構成で同じだけ足すと、20 µAの追加で電池持ちの差は約4.9倍、100 µAの追加で約2.6倍になります。
これらは共通の消費電流を仮定した計算例です。
Rokiboの実際の倍率を求めるには、右側のバッテリー端子で、BLE接続中の待機、ボール操作中、ディープスリープ中の平均電流を構成ごとに測り、各状態の時間割合で重み付けします。

## 設定ファイルの担当

| ファイル | 担当 |
| --- | --- |
| [config/rokibo_rev2.keymap](config/rokibo_rev2.keymap) | 両構成のキー配列、レイヤー、ボール操作の割り当て |
| [rokibo_rev2.dtsi](boards/shields/rokibo_rev2/rokibo_rev2.dtsi) | 左右を合わせたキー位置変換、物理レイアウト、分割ポインティング入力のID |
| [rokibo_rev2-matrix.dtsi](boards/shields/rokibo_rev2/rokibo_rev2-matrix.dtsi)と左右のoverlay | 左右のマトリクス配線と、rightのPMW3610の配線 |
| [rokibo_rev2_trackball_split.overlay](boards/shields/rokibo_rev2/rokibo_rev2_trackball_split.overlay)と[対応するconf](boards/shields/rokibo_rev2/rokibo_rev2_trackball_split.conf) | ドングル構成のrightをperipheralに変更し、トラックボール入力の転送を有効化 |
| [rokibo_rev2_dongle.overlay](boards/shields/rokibo_rev2/rokibo_rev2_dongle.overlay)と[対応するconf](boards/shields/rokibo_rev2/rokibo_rev2_dongle.conf) | キーのないドングルのスキャン設定、2台のperipheralとのBLE接続、ポインティング入力の受信、ZMK Studio |
| [zmk-module-runtime-input-processor](https://github.com/ihiroky/zmk-module-runtime-input-processor) | 両centralで `SCROLL_MACRO` 中の移動量を縦横のスクロールに変換し、Rokibo Studio から設定を変更 |
| [zmk-module-runtime-behaviors](https://github.com/ihiroky/zmk-module-runtime-behaviors) | Hold-Tap、Mod-Morph、Tap Dance の判定ルールを Rokibo Studio から変更 |
| [zmk-module-virtual-touchpad](https://github.com/ihiroky/zmk-module-virtual-touchpad) | 両centralで、USB接続中に `&vtp` を押している間のボール操作をタッチパッドのスクロール、ズーム、3本指・4本指のスワイプに変換し、Rokibo Studio から設定を変更（[設定とビルド](docs/virtual-touchpad.md)） |

## Centralを切り替えるときの書き込み

UF2を書き込むときは、USBでつないだ対象機器のリセットボタンを素早く2回押し、表示された外部ドライブにUF2をコピーします。

1. right、left、ドングルに`rokibo_rev2-reset.uf2`を書き込み、以前のBLEボンドを消去します。
   ドングルからright centralに戻す場合は、切り替え後に使うrightとleftをリセットし、ドングルの電源を切ります。
   設定リセットではZMK Studioで保存したキーマップも消えるため、必要な変更は先にソースのキーマップに反映してください。
2. 表に従って、使う機器それぞれに通常のUF2を書き込みます。
3. 新しいcentralと左右のperipheralを起動します。
   ドングル構成ではドングルをホストのUSBポートに挿します。
   ドングルは起動時にUSB出力を優先します。USB HIDが使えないときは、接続済みのBLEホストに出力できます。
4. 左右のキーとトラックボールの動作を確認します。
   ホストとの接続にBluetoothを使う場合は、ホストに残っている古い`rokibo`（以前のファームウェアでは`rokibo_rev2`）の登録を削除してから、新しいcentralとペアリングします。

書き込みとペアリングの詳細は[ZMK v0.3のドングル設定ガイド](https://v0-3-branch.zmk.dev/docs/development/hardware-integration/dongle)を参照してください。
