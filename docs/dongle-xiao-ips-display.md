# ドングル用の0.96インチIPSディスプレイ（検討メモ）

Seeed XIAO 0.96'' IPS Display (nRF52840) には XIAO nRF52840 Plus が付属します。既存の `seeeduino_xiao_ble` 向けドングルUF2を使い、まずUSB入力と左右のBLE接続を確認する想定です。Plusでの起動と液晶表示は実機未確認です。 [ドングルのビルド設定](../build.yaml#L32) [Plusのボード資料](https://nrfconnectdocs.nordicsemi.com/ncs/latest/zephyr/boards/seeed/xiao_nrf52840_plus/doc/index.html)

液晶はSPI接続のST7789（80×160、BGR）です。現在のZMK v0.3とZephyr 3.5系で対応する場合、ドングルのoverlayで `&xiao_spi` を有効にし、`sitronix,st7789v` のノードを `zephyr,display` に指定します。バックライト制御とパネルの初期化設定（表示オフセット、向き、色順）を追加し、ドングルのconfで `CONFIG_ZMK_DISPLAY=y` を設定します。 [overlay](../boards/shields/rokibo_rev2/rokibo_rev2_dongle.overlay) [conf](../boards/shields/rokibo_rev2/rokibo_rev2_dongle.conf) [固定しているZephyrのドライバー定義](https://github.com/zmkfirmware/zephyr/blob/dacab4875df72109b96cc8977547a0dc04875bcd/dts/bindings/display/sitronix%2Cst7789v.yaml)

| 液晶信号 | XIAOピン | nRF52840 GPIO | overlayでの指定 |
| --- | --- | --- | --- |
| SCK | D8 | P1.13 | `&xiao_spi` の既存pinctrl |
| MOSI | D10 | P1.15 | `&xiao_spi` の既存pinctrl |
| CS | D2 | P0.28 | `&xiao_d` の2 |
| DC | D3 | P0.29 | `&xiao_d` の3 |
| RESET | D17 | P1.03 | `&gpio1` の3 |
| バックライト | D18 | P1.05 | `&gpio1` の5 |

v0.3で使う `&xiao_d` の定義はD0〜D10までなので、D17とD18はGPIOを直接参照します。SeeedのArduino例にある `RST=38` と回路図の `P1.03` には食い違いがあり、表にはLCD基板とPlus本体の回路図を照合した値を記載しています。 [Seeedのピン表とArduino例](https://wiki.seeedstudio.com/ja/getting_started_0.96_inch_display_nrf52840/) [LCD基板の回路図](https://files.seeedstudio.com/wiki/Display_Gadgets/resources/schematic/XIAO%200.96%27%27%20IPS%20Display%20%28nRF52840%29%20Schematic.pdf#page=4) [Plus本体の回路図（ZIP）](https://files.seeedstudio.com/wiki/XIAO-BLE/Seeed_Studio_XIAO_nRF52840_Plus_SCH_PCB_v1.1.zip) [ZephyrのXIAOコネクタ定義](https://github.com/zmkfirmware/zephyr/blob/dacab4875df72109b96cc8977547a0dc04875bcd/boards/arm/seeeduino_xiao_ble/seeed_xiao_connector.dtsi)
