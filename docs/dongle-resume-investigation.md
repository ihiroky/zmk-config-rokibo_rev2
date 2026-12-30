# ドングル構成でスリープ復帰後に入力が止まる事象

左右をリセットして両方の青LEDを確認したあとも、キーとトラックボールが無反応だった。
現時点では、**ドングルの分割BLE入力処理と、ドングルからWindowsへのUSB HID出力**を優先して調べる。
発生時のドングルログとWindowsのUSB状態を採取できていないため、原因は未特定。

DYA移行後に確認した右側の上3段での起床不良とその修正は、[右側のディープスリープ復帰不良](right-deep-sleep-wake.md)を参照してください。

## DYA移行後に右が赤く2回点灯した事象

左の電池残量表示が0%になっていたとき、キーを押さずに右のトラックボールを回してもカーソルが動かなかった。
操作中に右のXIAOで赤色の点灯を2回確認し、どちらも目視で約1秒だった。
点灯の間隔、間に青が出たかどうか、発生時のドングルログは記録できていない。

右がディープスリープに入っておらず、点灯したのがステータス用RGB LEDだったとすると、約1秒の赤は分割BLEの未接続表示と一致する。
右はリンクが切れたときと、再接続を待つアドバタイズがタイムアウトしたときの両方で未接続を通知するため、一度の切断から赤が2回出ることがある。
電池残量を示す赤は約2秒間点灯する。
右のLEDが示すのは右から見たリンクの状態までで、ドングルのスキャン、接続処理、ファームウェア全体のうち、どこで処理が止まったかは未特定。 [固定版の右側BLE処理](https://github.com/cormoran/zmk/blob/e5c9b6915b56801193e359dd9bad4a167ce0d1b8/app/src/split/bluetooth/peripheral.c#L79-L120) [LEDの色と点灯時間](https://github.com/caksoylar/zmk-rgbled-widget#configuration-details) [DYA向け再接続パッチ](../patches/zmk-dya-split-reconnect.patch)

ボールの移動イベントは、右を通常のアイドル状態からアクティブに戻し、移動量をドングルに送る。
ディープスリープに入る際はセンサーのモーション割り込みを止める。
ボール操作中に赤が出たという観測からは、操作と切断の因果関係までは分からない。 [活動状態の処理](https://github.com/cormoran/zmk/blob/e5c9b6915b56801193e359dd9bad4a167ce0d1b8/app/src/activity.c) [ボール入力の転送設定](../boards/shields/rokibo_rev2/rokibo_rev2_trackball_split.overlay) [右側のディープスリープ調査](right-deep-sleep-wake.md#試験条件と関連する記録)

ドングルは、左とのBLEリンクが切れたときにも左の残量を0%として報告する。
左の表示だけでは、実際に電池が切れたか、右の不調と同じ原因で切断されたかは分からない。
ディスプレイ付きドングルは既定で送らないが、電池のUSB HIDは直近の値を約5秒ごとに再送するため、同じ値を受信し続ける場合に確認できるのはUSBレポート送信が動作していることまで。 [切断時の残量報告](../patches/zmk-dya-split-reconnect.patch#L246-L265) [残量のUSB送信](../src/dongle_battery_hid.c#L57-L89)

### 再現時のログ採取

1. 再現前からドングルのログを連続で保存する。
   発生時刻、PCのスリープ復帰の有無、左右の残量表示、右の赤の点灯時間と順序を控える。
   赤の間に青が出れば、右のリンクがいったん成立したと分かる。
2. リセット前に、DYA Studioが使える構成ならUSB経由でドングル自身の情報を読み直す。
   読み直しに応答すれば、その時点でドングルのUSBとRPCは動作している。
3. 右の赤が出た時刻の前後で、左右それぞれの切断理由、スキャン再開の成否、右の検出と接続、GATT探索と入力通知の購読を順に確認する。
   右の移動量を受信している場合は、続けてUSB HID送信の結果を確認する。 [スキャン再試行と接続後の確認](../patches/zmk-dya-split-reconnect.patch#L152-L244)

現行のドングルでは、USBシリアルをStudio RPCが使っている。
Studioを開かずに再現する場合は、ドングルだけの診断用ビルドで、このUSBシリアルをログ出力に使う。
Studio利用中の再現を調べる場合は、RPCを残せる別のログ出力経路を用意する。 [現行のUSBシリアル設定](../snippets/rokibo-studio-usb/rokibo-studio-usb.overlay) [ZMKのUSBログ手順](https://zmk.dev/docs/development/usb-logging)

## 構成と観測結果

左右はBLEでドングルに入力を送り、ドングルはキーとトラックボールの入力をWindowsにUSB HIDで送る。
この調査時点ではZMK v0.3系の `acfd8e5` とZephyr 3.5系の `dacab48` に固定していた。 [入力経路](../README.md#キーとトラックボールの処理) [調査時点の依存バージョン](https://github.com/ihiroky/zmk-config-rokibo_rev2/blob/04004d4/config/west.yml#L9-L17)

| 観測 | 確認した挙動 |
| --- | --- |
| 右だけ無反応 | PCのスリープ復帰後とみられるタイミングで、右のキーを押しても反応しなかった。左を操作すると緑から青へ点灯し、そのタイミングで右も青くなって復帰した。右の緑点灯は観測できていない。 |
| 左右とも無反応 | 左右をリセットすると両方で緑、赤、青の順に点灯したが、左右のキーもトラックボールも反応しなかった。この回の発生条件と、ドングルだけをリセットした結果は未記録。 |
| Windowsのイベントログ | システムログに電源関連のメッセージがあった。イベントソース、イベントID、本文、症状との時刻差は未確認。 |

左右のRGB LEDは、起動時に電池残量に応じて緑、黄、赤のいずれかを表示し、分割BLEの接続状態を赤（切断）または青（接続）で示す。
右の緑を見ていないことだけでは、ディープスリープに入っていたかは判定できない。
青はBLEリンクの成立を示すため、入力通知の購読やWindowsへのHID送信の成否は別途確認する。 [LEDモジュールの仕様](https://github.com/caksoylar/zmk-rgbled-widget#features) [RokiboのLED設定](https://github.com/ihiroky/zmk-config-rokibo_rev2/blob/f91840e/boards/shields/rokibo_rev2/rokibo_rev2.conf#L18-L22)

## 入力が止まり得る箇所

### ドングルのUSB HID出力

ZMK v0.3は `USB_DC_SUSPEND` でもUSB HID接続ありと判定する。
ホスト復帰後にUSB側が実際にレポートを送れる状態へ戻らなければ、左右のBLEリンクが成立していてもキーとボールが同時に止まり得る。
左右のリセットではドングルのUSB状態を初期化しないため、PCの復帰直後に再現する場合はこの経路を優先する。 [ZMK v0.3のUSB状態判定](https://github.com/zmkfirmware/zmk/blob/v0.3/app/src/usb.c) [USB出力先の選択](https://github.com/zmkfirmware/zmk/blob/v0.3/app/src/endpoints.c) [MicrosoftのUSB電源管理資料](https://learn.microsoft.com/en-us/windows-hardware/drivers/usbcon/usb-etw-and-power-management)

### ドングルの分割BLE入力処理

BLE接続成立後、ドングルはGATTで分割サービスを探索し、キー位置やポインティング入力の通知を購読する。
探索や購読が途中で失敗すると、青LEDが点いていても入力が届かない状態になり得る。
両側とも青だった回は、この接続後の処理やUSB HID出力まで調べる必要がある。 [固定版のBLE接続処理](https://github.com/zmkfirmware/zmk/blob/acfd8e5ea76cf23ad1c9b6b99848f97a95224257/app/src/split/bluetooth/central.c#L688-L719) [接続後のエラー処理を追加するフォークの差分](https://github.com/youknowfred/zmk/commit/d62e565c8bf0d09512cd1d63775cdffb7d75cb59)

### 右だけ止まった回の起床と再接続

左右ではディープスリープが有効で、無操作タイムアウトはZMK v0.3既定の15分。
右のキーマトリクスはウェイクアップ元として設定されており、起床後のBLE再接続には数秒かかることがある。 [スリープ設定](../boards/shields/rokibo_rev2/rokibo_rev2_right.conf) [キーマトリクス設定](../boards/shields/rokibo_rev2/rokibo_rev2-matrix.dtsi#L4-L8) [ZMK v0.3の低電力状態](https://v0-3-branch.zmk.dev/docs/features/low-power-states) [タイムアウトの既定値](https://v0-3-branch.zmk.dev/docs/config/power)

ドングルは片側に接続したあと、未接続の側があればスキャンを再開する。
右が先に起きて接続を待っていたなら、左に接続した直後のスキャンで右も見つかった可能性がある。
右を押した時点のLEDやログがないため、右がいつ起きたかと、左の接続が右の復帰を引き起こしたかは未確認。 [固定版のスキャン再開処理](https://github.com/zmkfirmware/zmk/blob/acfd8e5ea76cf23ad1c9b6b99848f97a95224257/app/src/split/bluetooth/central.c#L688-L719)

## 再発時に記録すること

1. 発生時刻、PCのスリープ復帰の有無、左右それぞれのキーとトラックボールの反応、左右のLEDの順序を記録する。
   イベントビューアーのシステムログで、近い時刻のイベントソース、イベントID、本文、対象デバイスを控える。
2. リセット前に `SETTING` レイヤーの電池表示キー（`&ind_bat`）を押す。
   LEDが反応すれば、そのキーがドングルに届き、キーマップが処理されたと分かる。
   この状態で通常のキーとボールがWindowsに届かなければ、USB HID出力を優先して確認する。
   LEDが反応しなければ、分割BLEの入力処理とレイヤーに入れたかどうかが候補に残る。 [キーマップ](../config/rokibo_rev2.keymap#L123-L129) [LED表示の呼び出し方](https://github.com/caksoylar/zmk-rgbled-widget#showing-status-on-demand)
3. Windowsでドングルが認識されているかを確認し、可能ならZMK StudioがUSB経由で応答するか試す。
   Studioが応答すればUSB通信の一部は機能していると分かるため、通常入力用のHID経路をさらに調べる。 [ドングルのUSBとStudio設定](../boards/shields/rokibo_rev2/rokibo_rev2_dongle.conf#L8-L17)
4. 記録後、左右には触れずドングルだけをリセットして、何が戻るか確認する。
   ここで復旧した場合も、ドングルのリセットは分割BLEとUSBの両方を再初期化するため、どちらで止まったかの判定にはリセット前の記録を使う。

再現を試すときは、PCを起こしたまま左右を20分ほど放置し、LEDを撮影しながら右、左の順に間隔を空けてキーを押す。
別の試行では、左右が動いている状態からPCだけを短時間スリープさせる。
前者で右を押した直後に電池残量色が出て、左を押すまで右が青くならなければ、右の起床後の分割BLE再接続に絞れる。

ドングルのログを採取できる場合は、左右の `Connected` の順序、`Scanning failed to start`、GATT探索や購読のエラー、キー位置イベントの受信、`FAILED TO SEND OVER USB` を同じ時系列で確認する。
キー位置イベントが届いた直後にUSB送信エラーが出ていれば、入力が止まった箇所をUSB出力まで絞れる。 [分割BLEのログ出力](https://github.com/zmkfirmware/zmk/blob/acfd8e5ea76cf23ad1c9b6b99848f97a95224257/app/src/split/bluetooth/central.c) [USB送信エラーのログ出力](https://github.com/zmkfirmware/zmk/blob/v0.3/app/src/endpoints.c)

## 関連するIssueとフォークの修正

| 参照 | 今回との関係 |
| --- | --- |
| [ZMK #2686](https://github.com/zmkfirmware/zmk/issues/2686) | XIAO BLEのUSBドングル構成で、ディープスリープ復帰直後の約1〜2秒に入力が落ちるという報告。無反応が続いて左の接続を機に戻る挙動とは、観測された時間経過が異なる。 |
| [ZMK #718](https://github.com/zmkfirmware/zmk/issues/718) | 片側が切断後に自動再接続しない報告。調査時点でOpen。元のログではスキャン開始に成功しており、今回の原因やフォークが直す経路との一致は未確認。 |
| [ZMK #2408](https://github.com/zmkfirmware/zmk/issues/2408) / [PR #3288](https://github.com/zmkfirmware/zmk/pull/3288) | 左右のスリープ時刻の同期と、BLE接続中のディープスリープ抑止に関する提案。#3288は調査時点で未マージ。 |
| [ZMK #2904](https://github.com/zmkfirmware/zmk/issues/2904) | peripheralが眠ったあとにcentral側の入力が止まり、peripheralのキーを押すと戻るというXIAO BLEの報告。投稿者の原因仮説は未確定。 |
| [ZMK #3207](https://github.com/zmkfirmware/zmk/issues/3207) | Zephyr 4.1へ移行したcentralがディープスリープから復帰しない別件。Rokiboの固定版はZephyr 3.5系で、右はperipheral。 |

[フォークの比較ブランチ](https://github.com/zmkfirmware/zmk/compare/main...youknowfred:zmk:skinner39-split-reconnect)には、次の修正とUSBログなどの変更が含まれる。

- 親コミット [`e96a20c`](https://github.com/youknowfred/zmk/commit/e96a20c6afa891250cffdfae2112e7c15d06df49) は、ドングルのスキャン開始が失敗して「スキャン中」のフラグが残る経路に再試行を加える。
  この経路は調査時点のZMK `main` とRokiboの固定版で確認した。 [固定版のスキャン処理](https://github.com/zmkfirmware/zmk/blob/acfd8e5ea76cf23ad1c9b6b99848f97a95224257/app/src/split/bluetooth/central.c#L813-L844) [ZMK `main` のスキャン処理](https://github.com/zmkfirmware/zmk/blob/main/app/src/split/bluetooth/central.c)
- [`d62e565`](https://github.com/youknowfred/zmk/commit/d62e565c8bf0d09512cd1d63775cdffb7d75cb59) は、スキャン停止に失敗したときに接続枠を解放して500 ms後に再スキャンする。
  GATT探索や購読開始に失敗したリンクは切断して再接続し、接続後10秒を目安に必要なハンドルがそろったかも確認する。
  peripheral側では、アドバタイズ開始に失敗すると1秒後に再試行し、切断時にも2秒後の再開を予備として予約する。

## 再接続パッチのローカルビルド

この節の手順は ZMK v0.3 系の調査を再現するためのもの。現在の DYA 対応版には Zephyr 4.1 向けに移植したパッチを適用する。 [現在のローカルビルド](dya-studio-migration.md#ローカルビルド)

比較ブランチの先頭2コミットを、Rokiboの固定版であるZMK `acfd8e5` とZephyr `dacab48` に適用する。
1件目の `e96a20c` と2件目のcentral側はそのまま適用できる。
2件目のperipheral側は、Zephyr 3.5に `bt_conn_cb.recycled` がないため、v0.3と同じく切断直後に再広告し、開始に失敗した場合は1秒後に再試行する形に移植した。 [適用用の2コミット](../patches/zmk-v0.3-split-reconnect.mbox)

### 適用とビルド

このリポジトリから Linux 側の `../zmk-firmware-build` へ移動して実行する。
このワークスペースの `zmk/` はコンテナのrootが所有しているため、Gitの操作もコンテナ内で行う。

```bash
cd ../zmk-firmware-build
compose=docker-compose-rokibo_rev2.yml
base=acfd8e5ea76cf23ad1c9b6b99848f97a95224257

docker compose -f "$compose" up -d
zmk_git() {
  docker compose -f "$compose" exec -T zmk-rokibo_rev2 git -C /workspaces/zmk/zmk "$@"
}

zmk_git status --short --branch
zmk_git rev-parse HEAD
```

`HEAD` が `$base` と一致し、作業ツリーがクリーンであることを確認する。
比較と書き戻しに使う適用前のUF2は、次のビルドで同じパスに上書きされるため、先に別の場所へコピーしておく。

```bash
(
  set -e
  git_name=$(git config user.name)
  git_email=$(git config user.email)
  test "$(zmk_git rev-parse HEAD)" = "$base"
  test -z "$(zmk_git status --porcelain)"
  zmk_git switch -c rokibo-reconnect-test "$base"
  zmk_git -c user.name="$git_name" -c user.email="$git_email" am \
    < ../zmk-config-rokibo_rev2/patches/zmk-v0.3-split-reconnect.mbox
  zmk_git log --oneline "$base"..HEAD
)
```

`git log` に2コミット並んだことを確認してから、ドングルと左右peripheralをビルドする。
`git am` が途中で止まった場合は `zmk_git am --abort` で適用前に戻せる。
`west update` を実行すると、`config/west.yml` が指定する固定版にチェックアウトが戻る。
その場合はビルド前に `zmk_git switch rokibo-reconnect-test` で検証用ブランチに切り替える。

```bash
(
  set -e
  for target in rokibo_rev2-dongle rokibo_rev2-left rokibo_rev2-right-peripheral; do
    ./scripts/zmk-build.sh --compose "$compose" --target "$target"
  done
)
```

UF2はそれぞれ `../zmk-config-rokibo_rev2/build/<ターゲット>/zephyr/zmk.uf2` に出力される。
固定版の依存関係と同じDockerイメージを使い、3ターゲットすべてでUF2が生成されることを確認した。Windows実機での効果は未確認。

### 実機での比較と書き戻し

最初はドングルだけを書き換えるとcentral側の変更を比較できる。
左右の `rokibo_rev2-left` と `rokibo_rev2-right-peripheral` も書き換えると、peripheral側の再広告の修正も試せる。
各段階で「PCを起こしたまま左右をスリープさせる試行」と「左右が動いている間にPCだけをスリープさせる試行」を繰り返し、LEDと入力の復帰を比較する。
変更の対象は分割BLEで、WindowsのUSB HID復帰は引き続き切り分けの対象になる。

実機を元に戻すには、書き換えた機器に退避した適用前のUF2を書き込む。
通常のビルドに戻すには、コンテナを起動した状態で `zmk_git switch --detach "$base"` を実行する。
適用前のUF2を再生成する場合も、その状態で同じ3ターゲットをビルドする。

## 送信出力を上げる回避策

[AroundFortyRBのPR](https://github.com/Ken8712/zmk-config-AroundFortyRB/pull/1/changes)は、症状が出ていた左peripheralの送信出力を上げ、BLE接続間隔の希望範囲と監視タイムアウトを変更した。
Rokiboの設定ファイルでは、左右とドングルのいずれにも送信出力の明示指定がない。
右のアドバタイズが届きにくいケースを試す候補として、ドングル構成の右専用ファイルに次の設定だけを追加して比較できる。 [右peripheral専用の設定](../boards/shields/rokibo_rev2/rokibo_rev2_trackball_split.conf) [ZMKの接続ガイド](https://zmk.dev/docs/troubleshooting/connection-issues#unreliableweak-connection)

```ini
CONFIG_BT_CTLR_TX_PWR_PLUS_8=y
```

nRF52840の無線送信時電流の典型値は、3 VのDC/DC条件で0 dBmが4.8 mA、+8 dBmが14.8 mA。
電池持ちへの影響は送信している時間の割合で変わり、Rokiboでの平均電流や駆動時間への影響は未計測。 [NordicのnRF52840製品仕様](https://docs.nordicsemi.com/r/bundle/ps_nrf52840/page/radio.html?section=register.PCNF1)

Rokiboの分割BLEでは、ドングルが接続時に `CONFIG_ZMK_SPLIT_BLE_PREF_*` を指定し、peripheral側の接続パラメーター自動更新は既定で無効。
そのためPRの `CONFIG_BT_PERIPHERAL_PREF_*` をそのままコピーしても、分割リンクの初期接続条件を変える効果は見込みにくい。
監視タイムアウトは成立済みのリンクを切断と判定する時間で、アドバタイズを発見するまでの待ち時間とは別。 [ZMK v0.3の分割BLE設定](https://github.com/zmkfirmware/zmk/blob/v0.3/app/src/split/bluetooth/Kconfig) [固定版の接続パラメーター指定](https://github.com/zmkfirmware/zmk/blob/acfd8e5ea76cf23ad1c9b6b99848f97a95224257/app/src/split/bluetooth/central.c#L744-L757)
