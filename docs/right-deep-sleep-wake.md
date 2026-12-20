# 右側のディープスリープ復帰不良

2026年12月20日、ドングル構成の右側で、ディープスリープから起こせるキーが最下段に限られることを実機で確認した。
XIAOのボード定義にある未使用の `xiao_spi`（`spi2`）が、スリープ直前に上3段の行ピンを再設定し、GPIOの起床検出を解除していた。
左右共通のマトリクス定義で `xiao_spi` を無効にすると、右側がキーで復帰するようになった。
修正は `81eff50` としてコミットし、[PR #16](https://github.com/ihiroky/zmk-config-rokibo_rev2/pull/16) で `main` にマージした。

## 症状と初期の切り分け

最初の報告では、しばらく放置すると左はキーで復帰する一方、右はキーを押しても反応せず、右のリセットで復帰した。
ドングルの抜き差し後に右が復帰した試行もあったが、その前後に右キーも操作していたため、どの操作が復帰を起こしたかは分からなかった。
以前のZMK v0.3系の調査には、左右が青く点灯してもPCに入力が届かない例もある。
DYA移行時には分割BLEの再接続パッチをZephyr 4.1向けに移植し、通常の入力と再接続を確認していたが、ディープスリープからの復帰はその時点で未確認だった。 [以前のドングル調査](dongle-resume-investigation.md) [DYA移行時の検証](dya-studio-migration.md#手順2のビルド基盤)

DYA移行中には、Custom Settingsの中継をきっかけにドングルが停止し、左右のキー、ボール、Studio RPCが同時に使えなくなる事象も確認した。
この停止は中継の実装と設定を修正して解消しており、今回の右側の試験では、Studioを閉じた状態や中継を外した状態でも起床不良が再現した。 [中継まわりの修正](dya-studio-migration.md#中継まわりの修正)

12月20日の別のCodexセッションでは、電池残量色の点灯までが遅いという観測から、起床後のBLE再接続より前を調べた。
修正前の生成済みDevicetreeで、PMW3610用の `spi0` に加え、`spi2` も有効であることを確認し、上3段と最下段の起床可否を比較する案が出た。
別の初期仮説には、`spi0_sleep` とPMW3610の起動処理の競合、2 MHzのSPI通信、起動時のNVS読み込みに時間がかかる可能性があった。
並行する試行では `spi0_sleep` を外した右側用ファームも書き込んだが、復帰結果を記録する前に元に戻した。
SPIクロックの変更や `settings_reset` は提案にとどまり、修正には含めていない。

## 動画と起動時の診断LED

| 記録 | 観測 |
| --- | --- |
| `IMG_3156.MOV` | 右は0:05ごろから操作したが、黄橙色は1:40.85ごろ、青は1:43.4ごろに点灯した。黄橙色の点灯時にはボールにも指が触れていた。 |
| `IMG_3157.MOV` | 右は0:01ごろから操作し、4:49.0ごろに黄橙色、4:51.6ごろに青が点灯した。左は先に1:53.2ごろ青になっていた。 |
| `IMG_3158.MOV` | 右キーでは点灯せず、右のリセットボタンから指を離した約1.2秒後に黄橙色、その約2.5秒後に青が点灯した。撮影後に右キーの文字入力も確認した。 |
| `IMG_3159.MOV` と撮影後の確認 | 診断ファームを書き込んだ右をキーで操作しても、撮影中は診断点灯も通常の起動表示も出なかった。その後、リセットボタンでは短い赤が点灯した。 |

黄橙色から青までの約2.5秒は、電池残量表示に2秒、表示間隔に0.5秒を取ってから接続状態を表示する右側の設定と一致した。
青を観測した時刻からBLE接続成立の瞬間は特定できない。
また、複数のキーやボールを操作した動画では、最初の操作から点灯までの間隔に、実際に起床するまでの時間も含まれる。 [RGB LEDの起動処理](https://github.com/caksoylar/zmk-rgbled-widget/blob/e6b467792a1dabef8cfa5c9fd26bfefc9c16662b/src/widget.c#L397-L427)

診断ファームは、GPIOの初期化後、SPIとPMW3610の初期化より前にリセット理由を読み、オンボードLEDを約150 ms点灯させた。
低電力状態からの復帰は緑、リセットピンは赤、両方のフラグが立っていれば黄、どちらも読み取れなければ紫とした。
この試行では、リセット時に診断処理まで到達することを確認できた。
キー操作で点灯しなかった時点では、起床信号が届かなかった場合と、ZMKの診断処理より前で止まった場合が残っていた。
緑の判定に押下からの時間制限は設けていない。 [Zephyrのリセット理由の取得](https://github.com/cormoran/zephyr/blob/63363d92c475ad203b35e9047cef7ecd8706a6fc/drivers/hwinfo/hwinfo_nrf.c#L95-L116)

## 行ごとの試験と原因

Claude Codeセッション `0703cf8d-7b6e-421f-a9d9-e8b0ee77b31b` では、DYA Studioを開かない状態でも右側が復帰せず、ドングルを挿し直しても右は接続しなかった。
ドングルでは `CONFIG_ZMK_STUDIO_LOCKING=n` のため、ロック状態を変える比較は成立しなかった。
右側のトラックボールを無効にした試験でも再現し、PMW3610用の `spi0`、センサーのRPC中継、Custom Settingsも外した最小構成でも再現した。
最小構成には `CONFIG_SPI=y` とボード標準の `spi2` が残っていた。 [ドングルのStudio設定](../boards/shields/rokibo_rev2/rokibo_rev2_dongle.conf)

右の複数のキーを押すうちに復帰したため、試行ごとにスリープさせ直して、押すキーの行と列を変えた。
右は最下段のどのキーでも起床でき、上3段では起床しなかった。
左はどの段からも起床できたと報告された。

| 右側の段 | 共通マトリクスの行ピン | XIAO標準 `spi2` の割り当て | 修正前の起床 |
| --- | --- | --- | --- |
| 1段目 | D10（P1.15） | MOSI | 不可 |
| 2段目 | D9（P1.14） | MISO | 不可 |
| 3段目 | D8（P1.13） | SCK | 不可 |
| 4段目 | D7（P1.12） | なし | 可 |

### XIAOの既定設定

`xiao_spi` はXIAO BLEのコネクタ定義が `spi2` に付けたノードラベルで、`&xiao_spi` と `&spi2` は同じノードを参照する。
このビルドで使うZephyrのXIAO BLEボード定義では、`spi2` は既定で `status = "okay"` になっている。
通常時の `spi2_default` とサスペンド時の `spi2_sleep` はどちらもD8〜D10を使い、ROKIBO Rev2の上3段の行入力と重なる。 [XIAOのコネクタ定義](https://github.com/cormoran/zephyr/blob/63363d92c475ad203b35e9047cef7ecd8706a6fc/boards/seeed/xiao_ble/seeed_xiao_connector.dtsi#L22-L30) [XIAO BLEのボード定義](https://github.com/cormoran/zephyr/blob/63363d92c475ad203b35e9047cef7ecd8706a6fc/boards/seeed/xiao_ble/xiao_ble_common.dtsi#L106-L112) [SPI2のピン設定](https://github.com/cormoran/zephyr/blob/63363d92c475ad203b35e9047cef7ecd8706a6fc/boards/seeed/xiao_ble/xiao_ble-pinctrl.dtsi#L84-L98) [行ピンの設定](../boards/shields/rokibo_rev2/rokibo_rev2-matrix.dtsi#L4-L15)

右側ではPMW3610を `spi0` で使うために `CONFIG_SPI=y` を指定しており、ボード定義で有効な `spi2` のデバイスも生成されていた。
左側では `CONFIG_SPI` が無効で、同じ行ピンを使っていても `spi2` のデバイスは生成されなかった。 [右側のSPI設定](../boards/shields/rokibo_rev2/rokibo_rev2_right.conf#L6) [PMW3610用SPIの定義](../boards/shields/rokibo_rev2/rokibo_rev2_right.overlay#L59-L76)

### System OFF直前のGPIO設定

キー待ちのとき、キースキャンは全列をHighにし、キーを押した行のHighをGPIOの `SENSE` で検出できるようにする。
ZMKは起床元のキースキャンをサスペンド対象から外す。
一方、`spi2` のサスペンド処理は、実際にSPI転送を行ったかにかかわらず `spi2_sleep` を適用する。
この状態の `low-power-enable` により、ZephyrのNordic pinctrlはD8〜D10の入力バッファを切断し、同時に `SENSE` を `NOSENSE` に上書きする。
その3本はSystem OFF中に押下を検出できなくなり、`spi2_sleep` の対象外であるD7の最下段だけが起床に使えた。 [ZMKのサスペンド処理](https://github.com/cormoran/zmk/blob/e5c9b6915b56801193e359dd9bad4a167ce0d1b8/app/src/pm.c#L38-L53) [SPIのサスペンド](https://github.com/cormoran/zephyr/blob/63363d92c475ad203b35e9047cef7ecd8706a6fc/drivers/spi/spi_nrfx_spi.c#L361-L372) [Nordic pinctrlのGPIO設定](https://github.com/cormoran/zephyr/blob/63363d92c475ad203b35e9047cef7ecd8706a6fc/drivers/pinctrl/pinctrl_nrf.c#L432-L439)

## 修正と実機での確認範囲

共通の `rokibo_rev2-matrix.dtsi` に次の設定を追加した。
右をcentralとして使うビルドにも同じ設定が適用される。

```dts
&xiao_spi {
    status = "disabled";
};
```

`status = "disabled"` を指定すると、`CONFIG_SPI=y` のビルドでも `spi2` のデバイスが生成されなくなり、サスペンド時に `spi2_sleep` が行ピンを上書きしなくなる。

右 peripheral の30秒確認版では、PMW3610用の `spi0` と `spi0_sleep`、センサーのRPC中継、Custom Settingsを通常どおり有効に戻した状態で修正を適用した。
この版を右側に書き込んでスリープ後の復帰を試し、利用者から復帰が直ったとの報告があった。
その後、短縮設定を外して既定の15分に戻し、右側を再ビルドして書き込んだ。
生成済みの設定で15分と `spi2` の無効化を確認した。
セッション終了時点で、15分版の実機でのスリープ復帰と、右central構成での起床は未確認だった。 [修正コミット](https://github.com/ihiroky/zmk-config-rokibo_rev2/commit/81eff507d019678aac430a1330879d529e509ba6) [PMW3610用SPIの設定](../boards/shields/rokibo_rev2/rokibo_rev2_right.overlay#L59-L76)

## 試験条件と関連する記録

ZMKのアイドルは既定で無操作30秒、ディープスリープは無操作15分で、どちらも最後の入力から数える。
右をUSB接続すると、ZMKがUSB接続ありと判定している間はディープスリープに入らないため、試験は右をバッテリー駆動にして行った。
確認版の `CONFIG_ZMK_IDLE_SLEEP_TIMEOUT=30000` はビルド時の既定値で、NVSの `activity/s` に値が保存されていれば、そちらが優先される。 [タイムアウトと保存値の読み込み](https://github.com/cormoran/zmk/blob/e5c9b6915b56801193e359dd9bad4a167ce0d1b8/app/src/activity.c#L49-L77) [System OFFへ入る条件](https://github.com/cormoran/zmk/blob/e5c9b6915b56801193e359dd9bad4a167ce0d1b8/app/src/activity.c#L141-L161)

System OFF中のキー起床にはGPIOの検出が必要で、起床するとnRF52840はリセットを経て動作を再開する。
一方、右のPMW3610ドライバはサスペンド時にモーション割り込みを止めるが、センサーのシャットダウン命令は送らない。
センサーのRESTモードや、ディープスリープを無効にした場合の電池寿命は別途検討した。今回の調査では右側全体の消費電流を実測していない。 [nRF52840の電源仕様](https://docs.nordicsemi.com/r/bundle/ps_nrf52840/page/power.html) [PMW3610のサスペンド](https://github.com/cormoran/zmk-driver-pmw3610-with-custom-studio-rpc/blob/5c34ea0eec246a1c986111417cd779b53144629a/src/pmw3610.c#L873-L896) [電池持ちの試算](../README.md#ドングル構成での右側の電池持ち)

| セッション | 確認した内容 |
| --- | --- |
| Codex `01a28485-8dbc-76d0-a846-0e4cc2fc98ec` | ZMK v0.3系の分割BLE再接続パッチと、キーボード側のスリープとPC側のスリープを別々に試す手順。 |
| Codex `01a289e5-9cef-7360-a20d-49aeeeed326d` | DYA向けのビルド基盤と再接続パッチの移植。通常の入力を確認し、ディープスリープ試験は省略。 |
| Claude Code `f7a358e6-23e1-4afb-8752-c7c53e64af38` | DYAのCustom Settings中継で発生したドングルの停止と、その修正の実機確認。 |
| Codex `01a28e32-7bc7-77c2-bb99-92d4d659629a` | DYA移行後の右側の症状報告と、起床、BLE再接続、入力転送をLEDで見分ける手順。 |
| Codex `01a2923f-ec79-7cc3-aeae-e3497666f1b0` | 生成済みDevicetreeから `spi2` と行ピンの競合を特定し、上3段と最下段の比較を提案。 |
| Codex `01a2926e-c3b6-71c1-9e31-79d5ac514fc0` | 初期仮説の評価、動画4本、リセットとの比較、診断ファームの作成と赤点灯の確認。 |
| Codex `01a2931c-ce22-7931-9ece-0989f4425c32` | `spi0_sleep` の試作、30秒の確認版、USBの判定、保存済みタイムアウト、消費電流の検討。 |
| Claude Code `0703cf8d-7b6e-421f-a9d9-e8b0ee77b31b` | 機能を外す試験と行ごとの試験、`xiao_spi` の無効化による実機での復帰、15分版への書き戻し。 |
