# Rokibo Rev.2 の DYA Studio 移行計画

右側 central と USB ドングル central の両構成で、DYA Studio からキーマップ、カーソル感度、スクロール量、PMW3610 の CPI と休止設定を編集できるようにする。現行ファームウェアは両 central で USB Studio RPC と物理レイアウトを設定済みなので、キーマップ編集の確認から始める。 [現行のビルド定義](../build.yaml) · [DYA Studio 開発者ガイド](https://studio.dya.cormoran.works/developer-guide/level-1)

## 移行時の設定と動作

- cormoran さんの PMW3610 ドライバーを使い、**CPI と省電力設定は新ドライバーの既定値**を採用する。CPI はセンサーノードの `cpi` プロパティを省略し、既定の **600 CPI** を使う。現行の 500 CPI や RUN → REST1 の 1,024 ms は移植時の設定に入れない。 [現行の右側設定](../boards/shields/rokibo_rev2/rokibo_rev2_right.conf) · [新ドライバーの既定値](https://github.com/cormoran/zmk-driver-pmw3610-with-custom-studio-rpc#runtime-settings-cormoran__pmw3610-custom-settings)
- 右側 central の Trackball Actions を廃止する。対象は修飾キーを押しながらボールを動かしたときのワークスペース操作、ズーム、コピー／貼り付けなどのキー操作。 [現行の割り当て](../config/rokibo_rev2.keymap#L22)
- 通常のカーソル移動と `SCROLL_MACRO` レイヤーの縦横スクロールを維持する。現行のスクロール閾値 16 と横方向の反転を初期動作の比較基準にする。右側 central では入力 processor へスクロール変換を移す。ドングル構成では既存の変換処理を利用し、追加する processor と変換が重複しないようにする。 [ドングルの入力リスナー](../boards/shields/rokibo_rev2/rokibo_rev2_dongle.overlay) · [既存のスクロール処理](../src/trackball_processor.c)

| PMW3610 の設定 | 現行 Rokibo Rev.2 | 移行後の初期値 |
| --- | --- | --- |
| CPI | 500 | 600 |
| RUN → REST1 | 1,024 ms | 128 ms |
| REST1 → REST2 | 9,600 ms | 5,000 ms |
| REST2 → REST3 | ドライバーによる書き込みなし | 17,000 ms |
| REST1／REST2／REST3 サンプリング間隔 | 40 ms／センサーの値／センサーの値 | 40 ms／100 ms／500 ms |

表は設定値。休止への移行時間はレジスタに書き込む際にセンサーの刻みに合わせて切り捨てられる。新ドライバーの既定値ではボールが止まった後に低電流の状態へ早く移るため、センサーの待機電流低下が見込める。短い停止後の入力再開と、マイコンや BLE を含む右側全体の消費電流は実機で比較する。 [旧ドライバーの Kconfig](https://github.com/ihiroky/zmk-pmw3610-driver/blob/dd4c3d3d509bba8430d68b6a6870bb6ed275eda8/Kconfig) · [新ドライバーの Kconfig](https://github.com/cormoran/zmk-driver-pmw3610-with-custom-studio-rpc/blob/main/Kconfig) · [モード別消費電流](https://media.tindie.com/datasheets/37410/2025-04-28-20-19-27/PMW3610DM_Data_Sheet.pdf#page=7)

## モジュールと処理の配置

| 処理 | 右側 central 構成 | ドングル構成 |
| --- | --- | --- |
| USB Studio RPC とキーマップ編集 | 右側 central | USB ドングル |
| 感度・スクロールの入力 processor | 右側の入力リスナー | ドングルの split input リスナー |
| PMW3610 の計測とセンサー設定の適用 | 右側 central | 右側 peripheral |
| Studio からの PMW3610 設定 | 右側で直接処理 | ドングルが受け、右側 peripheral へ BLE で中継 |

拡張 RPC の基盤には、作者のサンプルに合わせて `cormoran/zmk` の `main+dya` と対応する Zephyr 4.1 系を使う。感度とスクロールの編集には `zmk-module-runtime-input-processor` と、その設定保存に使う `zmk-feature-custom-settings` を追加する。センサー設定には `zmk-driver-pmw3610-with-custom-studio-rpc` と `CONFIG_ZMK_PMW3610_CUSTOM_SETTINGS` を使う。Studio RPC は central で有効化する。 [サンプルの manifest](https://github.com/cormoran/zmk-config-dya-studio-sample/blob/codex/dya-studio-sample-trackball/config/west-dependency.yml) · [入力 processor の設定例](https://github.com/cormoran/zmk-module-runtime-input-processor#setup) · [PMW3610 の設定例](https://studio.dya.cormoran.works/developer-guide/modules/trackball)

ドングルと右側 peripheral では `CONFIG_ZMK_SPLIT_RELAY_EVENT`、`CONFIG_ZMK_PMW3610_SPLIT_RPC_RELAY`、`CONFIG_ZMK_CUSTOM_SETTINGS_SPLIT_RPC_RELAY` を設定する。ドングル構成で左右を同じ split 設定でビルドし、左側のキー入力も確認する。中継のデータ長は両端で揃え、必要な値は採用するドライバーの revision の資料で確認する。 [PMW3610 の split relay](https://github.com/cormoran/zmk-driver-pmw3610-with-custom-studio-rpc#split-keyboards--multiple-sensors-source-config_zmk_pmw3610_split_rpc_relay) · [Custom Settings の split relay](https://github.com/cormoran/zmk-feature-custom-settings#split-keyboards)

## 移行順

1. **現行版を確認する。** 復旧用の UF2 を控える。Studio に保存したキーマップ変更をソースへ反映する。右側 central とドングルの両方で、それぞれを USB 接続し、キー配列の表示、割り当ての変更・保存、再起動後の復元を確認する。左右のキー入力、縦横スクロール、休止直後のボール操作も比較用に確認する。 [現行の UF2 と書き込み手順](../README.md)
2. **DYA 対応のビルド基盤へ移す。** `config/west.yml` の ZMK と Zephyr、`build.yaml` の XIAO ボード指定、CI とローカルのビルド環境を揃える。この段階は現行 PMW3610 ドライバーで検証する。ドングルの USB 優先処理の endpoint API、追加の電池残量用 USB HID、RGB LED モジュール、v0.3 用再接続パッチの移行要否を確認する。設定リセット用を含む5ターゲットをビルドし、両構成で通常入力、電池残量表示、スリープ復帰を確認する。 [現行 manifest](../config/west.yml) · [DYA2 のボード指定](https://github.com/cormoran/zmk-keyboard-dya2/blob/main/build.yaml) · [再接続の調査](dongle-resume-investigation.md)
3. **右側 central で新ドライバーを検証する。** SPI・CS・IRQ の配線を引き継ぎ、センサーノードを `cormoran,pmw3610` に合わせる。Trackball Actions を削除し、入力リスナーで通常のカーソル移動と `SCROLL_MACRO` の縦横スクロールを再現する。新ドライバーの報告間隔は旧ソフトウェア 125 Hz モードと処理方式が異なるため、細かいカーソル操作も比較する。DYA Studio から感度・スクロール量・CPI・休止設定を変更し、保存と再起動後の復元を確認する。 [現行の配線](../boards/shields/rokibo_rev2/rokibo_rev2_right.overlay) · [新ドライバーの実装](https://github.com/cormoran/zmk-driver-pmw3610-with-custom-studio-rpc/blob/main/src/pmw3610.c)
4. **ドングル構成へ展開する。** 右側 peripheral に新ドライバーとセンサー設定の中継を組み込み、ドングルで RPC と入力 processor を有効にする。右側が既存の split input で移動量を送ることと、ドングルから右センサーの設定を読み書きできることを確認する。左右のキー入力、縦横スクロール、電池残量表示、スリープからの再接続、設定の保存と復元を実機で確認する。 [現行の split input](../boards/shields/rokibo_rev2/rokibo_rev2_trackball_split.overlay) · [スリープ復帰の確認](dongle-resume-investigation.md)
5. **省電力を比較し、依存を固定する。** 同じ接続構成で、右側のバッテリー端子の電流を現行版と移行版で比較する。BLE 接続中の無操作、ボール操作中、ディープスリープ中を測る。書き込み直後の初期値を比較する場合は、Studio に保存済みの値が既定値を上書きしていないことも確認する。検証に使った ZMK・Zephyr・モジュールの revision をコミット SHA で固定する。 [測定条件](../README.md#ドングル構成での右側の電池持ち)

マクロ・コンボ、BLE プロファイル管理、追加の診断機能は、上記の移行後に必要なものを追加できる。 [機能別モジュール](https://studio.dya.cormoran.works/developer-guide/modules/keymap) · [接続管理](https://studio.dya.cormoran.works/developer-guide/modules/connection) · [診断](https://studio.dya.cormoran.works/developer-guide/modules/diagnostics)

## 手順1の確認結果

復旧用 UF2 は、`main` のコミット `ad0df065a81d98104f711894cfcac0606d19ccab` のビルドから、設定リセット用を含む5種類を `build/dya-studio-baseline/firmware/` に保存した。同じディレクトリの `SHA256SUMS` でファイルを照合できる。 [GitHub Actions のビルド](https://github.com/ihiroky/zmk-config-rokibo_rev2/actions/runs/50324745472)

| 確認項目 | USB ドングル central | 右側 central |
| --- | --- | --- |
| USB Studio RPC での配列取得とソースとの差分 | 40キーの物理配置と7レイヤーの全280件の割り当てが一致 | 同じ40キー・280件が一致 |
| キー割り当ての変更・保存・再起動後の復元 | `FUNCTION_CURSOR` の F1 を一時的に F24 に変更。USB を挿し直した後も残ることを確認し、F1 に戻して保存 | 同じ変更がリセットボタンによる再起動後も残ることを確認し、F1 に戻して保存 |
| 左右のキーとトラックボール | Q と Y、縦横スクロール、約2秒静止した後のカーソル移動を USB 入力で確認 | Y、縦横スクロール、約2秒静止した後のカーソル移動を確認。左側の Q は右側 central との再ペアリング前のため判定対象外 |

配列の取得と変更には Studio RPC クライアントを使用した。ブラウザ版 DYA Studio での配列表示は、ブラウザに接続できず未確認。

左側の `rokibo_rev2-left.uf2` は両構成で共通。今回の一時切り替えでは左側のドングル構成の BLE ボンドを保持し、右側 central との再ペアリングを省いた。この状態で左側の入力が届かないことは想定の範囲内。 [Central 切り替え手順](../README.md#centralを切り替えるときの書き込み)

検証前に右側から読み出した peripheral ファームウェアを書き戻した。ドングルを接続して右側を再起動した後、左右のキー入力とボール移動が復帰し、ドングルのキーマップも検証前と一致した。設定の消去は行っていない。

## 手順2のビルド基盤

- ZMK は `cormoran/zmk` の `main+dya`、Zephyr は DYA Studio のサンプルと同じ 4.1 系フォークを使用する。XIAO BLE の指定を `xiao_ble//zmk` に変更し、RGB LED モジュールを ZMK main 対応版に更新した。 [使用する revision](../config/west.yml)
- この段階では旧 PMW3610 ドライバーの Devicetree 識別子を `rokibo,pmw3610` に変更し、Zephyr 4.1 の内蔵ドライバーとの衝突を避けた。右側 central と peripheral はいずれも旧ドライバーを使った。手順4で両方を新ドライバーへ移したため、旧ドライバー、互換パッチ、peripheral 用のスタブ `src/pmw3610_peripheral.c` は削除した。
- ドングルは設定読み込み後に新しい endpoint API で USB を優先する。左右の電池残量は従来と同じ USB HID インターフェースで送る。
- USB Studio RPC は XIAO BLE が持つ CDC ポートを使う。ディープスリープは左右のシールドで有効にし、USB ドングルでは無効にする。
- Studio の送信中に CDC のバッファが満杯になった場合は、USB の処理を継続できるよう送信コールバックから戻り、次の通知で再開する。 [Studio UART の修正](../patches/zmk-dya-studio-uart.patch)
- Studio から設定を初期化するときは、現在の割り当てが初期値と同じキーの保存データも削除する。元の実装では残り、後のファームウェアで初期キーマップを変えたときに古い割り当てが優先される。あわせて未保存の変更を破棄し、レイヤー名も再起動を待たずに初期値へ戻す。現在のレイヤー数やキー数の範囲外にある保存データは読み飛ばし、削除はしない。 [キーマップ初期化の修正](../patches/zmk-keymap-reset.patch)
- Studio から設定を初期化した後、保存済みの設定を読み直す。NVS は消した設定の番号を次の読み込みまで再利用しないので、再起動せずに保存と初期化を繰り返すと番号が増え、初期化が遅くなる。番号を詰めるためだけに読み、値は反映しない。 [番号を詰める処理](../src/reset_release_ids.c)
- 保存したコンボの動作は、behavior の ID 表より先に読み込まれると検証に失敗し、起動のたびに捨てられていた。読み込み時は値の範囲だけを確かめるよう、上流の未マージの修正を取り込んだ。 [修正を入れたフォーク](https://github.com/ihiroky/zmk-feature-custom-settings/tree/rokibo) · [取り込み元の PR #58](https://github.com/cormoran/zmk-feature-custom-settings/pull/58)
- 再接続修正は外部ブランチの Zephyr 4 系向けコミットをもとに移植した。central はスキャンと GATT 探索・購読を復旧し、peripheral は Zephyr 4.1 の `recycled` コールバックと遅延処理で再広告する。電池残量の購読は再接続の判定から除外している。 [スキャン修正](https://github.com/youknowfred/zmk/commit/e96a20c6afa891250cffdfae2112e7c15d06df49) · [GATT・再広告の修正](https://github.com/youknowfred/zmk/commit/d62e565c8bf0d09512cd1d63775cdffb7d75cb59) · [DYA 向けの移植パッチ](../patches/zmk-dya-split-reconnect.patch)

### ローカルビルド

リポジトリのルートで次を実行する。GitHub Actions と同じコンテナとスクリプトで ディスプレイの設定のテスト（`tests/display`）と、設定の初期化のテスト（`tests/reset`、`tests/reset-ids`）を実行し、`build.yaml` の全ターゲットをビルドする。依存リポジトリは `.zmk/dya-studio/`、UF2 は `build/dya-studio/firmware/` に出力する。

```bash
docker run --rm --user "$(id -u):$(id -g)" \
  -e XDG_CACHE_HOME=/tmp/zephyr-cache -v "$PWD:/repo" -w /repo \
  zmkfirmware/zmk-build-arm:4.1@sha256:edb1c953438c6f720ddb79c3762f3972013b7fbbaf4fff3592fc869983e7afc5 \
  python3 scripts/build-firmware.py
```

`zmk-module-runtime-input-processor` と `zmk-module-runtime-behaviors` を手元のチェックアウトでビルドするときは、それらを置いた親ディレクトリもマウントして `--local-module` を指定する。指定したモジュールは `config/west.yml` の固定版の代わりに使う。

```bash
docker run --rm --user "$(id -u):$(id -g)" \
  -e XDG_CACHE_HOME=/tmp/zephyr-cache -v "$PWD:/repo" -v "$PWD/..:/projects:ro" -w /repo \
  zmkfirmware/zmk-build-arm:4.1@sha256:edb1c953438c6f720ddb79c3762f3972013b7fbbaf4fff3592fc869983e7afc5 \
  python3 scripts/build-firmware.py \
    --local-module /projects/zmk-module-runtime-input-processor \
    --local-module /projects/zmk-module-runtime-behaviors
```

### ビルド・実機の確認結果

設定リセット用を含む5ターゲットをローカルでクリーンビルドした。UF2 の書き込み範囲と、左右のスリープ、ドングルの USB HID 2系統、両 central の Studio RPC のビルド設定を確認した。

ドングル、左側、右側 peripheral に DYA 対応版を書き込み、従来の BLE ボンドで両側が再接続した。ドングルの USB を挿し直した後に Q・Y とボールによるカーソル移動を記録した。Studio UART の修正後は、USB シリアルを4回開き直し、各回でキー割り当てと物理レイアウトを4回ずつ読み取った。全280割り当てが手順1の控えと一致し、読み取りと並行して両側の USB HID 電池残量レポートを4回受信した。

右側 central の実機試験では、Studio RPC の全280割り当てと、右側の Y・カーソル移動・縦横スクロールを確認した。Studio UART 修正後の右側 central はビルドで確認した。左側との分割接続はドングル構成の既存ボンドを保持したため、右側 central では検証していない。

ディープスリープ復帰の実機確認は今回省略した。書き込み前の3台のアプリケーションは `build/dya-studio-step2/` の `*-original-application.uf2` に退避した。

## 手順3の右側 central 検証

右側 central を `cormoran,pmw3610` に切り替え、SPI、CS、IRQ の配線とカーソルの軸方向を引き継いだ。
Trackball Actions を削除し、`SCROLL_MACRO` の縦横スクロールには既存の入力 processor を使用した。
スクロール閾値は16で、横方向の反転を引き継いだ。
この時点の右側 peripheral は旧ドライバーでドングルに移動量を送っていた。手順4で新ドライバーに切り替えた。 [入力リスナーとセンサーの設定](../boards/shields/rokibo_rev2/rokibo_rev2_right.overlay)

設定リセット用を含む5ターゲットをクリーンビルドした。
右側 central で Y、カーソル移動、縦横スクロールを USB で記録し、細かくボールを動かしたときの向きと操作感を実機で確認した。

USB 経由の Studio RPC で、感度とスクロール量を1倍から2倍に、CPI を600から800に、RUN から REST1 への移行時間を128 msから256 msに変更した。
PMW3610 の診断用 RPC から、ドライバーが変更後の CPI と休止設定を使っていることを確認した。
入力 processor の変更は通常の書き込みからフラッシュ保存まで60秒待つため、即時保存に **Save All** を使った。
リセットボタンで再起動した後に4項目を読み返し、変更が保持されていることを確認してから初期値に戻した。
ブラウザ操作環境に接続できなかったため、DYA Studio の画面は未確認。

検証後は、右側のアプリケーションを `build/dya-studio-step3/right-original-application.uf2` から書き戻した。
ドングル経由で左右の電池残量、左側の Q、右側の Y、ボールによるカーソル移動を確認した。

## 手順4のドングル構成

右側 peripheral も `cormoran,pmw3610` を使い、split input ID 1 で移動量をドングルに送る。右側が CPI とセンサーの休止設定を適用・保存する。ドングルは USB Studio RPC を受け、センサー診断と設定を BLE で右側へ中継する。 [右側 peripheral の設定](../boards/shields/rokibo_rev2/rokibo_rev2_trackball_split.conf)

ドングルでは既存の processor が `SCROLL_MACRO` の縦横スクロールに変換し、その出力を runtime input processor が調整する。通常のカーソル感度とスクロール量の既定倍率は1倍。スクロール閾値16と横方向の反転は右側 central と共通。 [ドングルの入力リスナー](../boards/shields/rokibo_rev2/rokibo_rev2_dongle.overlay) · [processor の設定](../config/rokibo_rev2.keymap)

ドングルと左右の split relay は、PMW3610 の診断応答を送れるようペイロード長を240バイトに揃えた。手順4への更新ではドングルと左右の通常 UF2 を書き込む。 [ビルド定義](../build.yaml)

### 中継まわりの修正

手順4の最初のビルドでは、Custom Settings の読み出しを右側へ中継した時点でドングルが停止し、左右のキー、ボール、Studio RPC がすべて無反応になった。
USB は再列挙されず、ドングルを挿し直すと復帰した。
PMW3610 の診断の中継はこの状態になる前は正常に応答した。
原因は次の3点で、1点ずつ変更したビルドをドングルに書き込み、ボールを転がし続けながら Studio RPC を順に実行して切り分けた。

- **ドングルの system workqueue のスタックを4,096バイトに広げた。**
  既定の2,048バイトのまま Custom Settings の一覧要求を中継すると停止し、スタックだけを広げたビルドでは停止しなかった。
  一覧要求は system workqueue 上で中継され、240バイトの中継ペイロードをスタックに複数回複製する。
  ログは取得しておらず、スタックあふれは実装の読解と上記の結果からの判断。 [ドングルの設定](../boards/shields/rokibo_rev2/rokibo_rev2_dongle.conf) · [PMW3610 ドライバーのサンプルにある同種の記述](https://github.com/cormoran/zmk-driver-pmw3610-with-custom-studio-rpc/blob/main/tests/zmk-config/snippets/pmw3610-split-rpc-relay/pmw3610-split-rpc-relay.conf)
- **ドングルが接続時に ATT MTU を自動で更新する。**
  スタックを広げただけのビルドでは、Custom Settings の要求が右側に届かず、直後の PMW3610 の診断も1回応答しなかった。
  MTU の自動更新を加えたビルドでは、1件ずつの読み書きがすべて成功した。
  中継イベントは ATT MTU に合わせて分割して送られる。
  実装と設定値から計算すると、既定の MTU 23 では Custom Settings の要求1件が約15個に分かれてドングルの ATT 送信バッファ10個を超え、MTU 65 では5個に収まる。
- **Custom Settings の中継が、符号化した実データ長だけを送る。**
  元の実装は要求と通知を毎回240バイトの固定長で送る。
  MTU の更新だけでは、200 ms間隔で CPI を4回書き込むと最初の1回しか右側に反映されず、全設定の一覧を取得する間は約3秒カーソル移動が止まった。
  実データ長だけを送るパッチを右側とドングルに入れると、20 ms間隔の4回の書き込みがすべて反映され、一覧取得中もカーソル移動は途切れなかった。
  PMW3610 ドライバーの中継と同じ方式。 この修正はフォークに入れてある。 [Custom Settings のフォーク](https://github.com/ihiroky/zmk-feature-custom-settings/tree/rokibo)

間隔を空けずに6回書き込むと最後の1回が欠落した。
一覧要求を続けて送った場合、ドングルは最後の1件だけを中継する。

### ビルド・実機の確認結果

設定リセット用を含む5ターゲットをクリーンビルドした。
右側とドングルには最終版の UF2 を書き込んだ。
左側は手順4の最初のビルドのままで、その後の変更は左側の設定とソースに及ばない。
書き込み前の3台のアプリケーションは `build/dya-studio-step4/` の `*-original-application.uf2` に退避した。

ボールを転がし続けながら、ドングルの USB 経由で Studio RPC を順に実行した。
入力 processor の一覧、PMW3610 の診断、Custom Settings の CPI の読み取り、両側の全設定の一覧取得がすべて成功し、その間もカーソル移動の入力は途切れなかった。
一覧では、ドングルの入力 processor 2件と右側のセンサー設定13件を受信した。
ドングルを挿したまま右側だけをリセットボタンで再起動した後も、同じ結果になった。

感度とスクロール量を1倍から2倍に、CPI を600から800に、RUN から REST1 への移行時間を128 msから256 msに変更して保存した。
PMW3610 の診断から、右側のドライバーが変更後の値を使っていることを確認した。
右側をリセットボタンで再起動し、ドングルの USB を挿し直した後に4項目を読み返し、変更が保持されていることを確認してから初期値に戻した。
この保存と復元の確認は、中継ペイロードのパッチを入れる前のビルドで行った。

左側の Q、右側の Y、カーソル移動、縦横スクロール、2秒以上静止した後のカーソル移動、両側の USB HID 電池残量レポートを記録した。
パッチを入れた最終版でも、キー、カーソル移動、縦横スクロールを実機で確認した。

ディープスリープからの再接続は未確認。
ブラウザ版 DYA Studio の画面も未確認。

## `main+dya` を継続する判断（2026-12-26）

普段使うドングル構成と、サポートを続ける右側 central 構成の両方で、`cormoran/zmk` の `main+dya` を使い続ける。
ドングルから右側の CPI などを読み書きするには、このフォークが持つ左右間の中継（`CONFIG_ZMK_SPLIT_RELAY_EVENT`）が必要になる。
右側 central だけを本家へ移すと ZMK を2系統保守することになるため、両構成を同じ ZMK に揃える。

### 本家 `main` での試作ビルド

[zmk-feature-dya-studio](https://github.com/ihiroky/zmk-feature-dya-studio) は、本家 ZMK に DYA の拡張 Studio RPC を追加するモジュールである。
ローカルの未コミット版を使い、本家 `main` の `603bc3c` の `app/` と組み合わせてビルドした。
Zephyr、`zmk-studio-messages`、各モジュールは現行の `config/west.yml` の revision を使い、ZMK 本体へのパッチは当てていない。
中継の設定は本家に存在しないため、全ターゲットの conf から除いた。

| ターゲット | 結果 |
| --- | --- |
| 右側 central | 成功。現行の拡張 RPC 8種がすべて登録された |
| 左側 | 成功 |
| ドングル | 成功。現行の拡張 RPC 8種がすべて登録された |
| 右側 peripheral | 失敗。`src/display_sensor_settings.c` が中継用の型を参照する |

IPS 付きドングルのビルドと、実機での動作は未確認。
`zmk-dya-studio-uart.patch` は本家にそのまま適用できるが、`zmk-dya-split-reconnect.patch` は `central.c` で衝突する。

本家へ移すと、ドングル構成では次の機能を失う。

- Studio からの右側センサーの CPI と休止設定の読み書き
- 右側センサーの診断
- IPS への右側センサー設定の表示

### zmk-vial の検討

[zmk-vial](https://github.com/falbatech/zmk-vial) の導入は見送る。
`407a465` を現行構成に組み込んだ試作では、IPS の有無それぞれのドングル、右側 central、左側のビルドに成功した。
実機と Vial アプリでの動作は未確認。

- キーマップの保存先は ZMK Studio と共通だが、マクロ、コンボ、Tap Dance は現行のモジュールと重複する。
- トラックボールの数値設定は Vial アプリに画面がなく、Rokibo Studio が引き続き必要になる。
- ライセンスは GPL-3.0-or-later で、組み込んだ UF2 を配布する場合は対応するソースの提供が必要になる。
- ドングルでは電池残量の HID と `HID_1` が衝突するため、試作では電池残量を `HID_2` へ移し、HID の数を3にした。

### 今後の運用

- ZMK とモジュールは SHA で固定し、必要な修正や機能があるときに更新する。更新時は両構成で再接続、スリープ復帰、CPI の変更を確認する。
- Studio UART、Custom Settings のパッチは、上流への PR を検討して減らす。
- `zmk-feature-dya-studio` は本家へ移る場合に備えて保管し、`main+dya` とは併用しない。両方が同じ Kconfig シンボルを定義するためである。
- 本家 ZMK に左右間の汎用的な中継が入ったとき、または `main+dya` の更新停止で支障が出たときに、この判断を見直す。
