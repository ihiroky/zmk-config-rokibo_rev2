# Rokibo Rev.2 向け Studio の要件と設計

Rokibo Rev.2 の設定をブラウザで編集できる専用の Studio を作る。
DYA Studio のキーマップと接続画面を取り込み、トラックボール、キー動作、マクロとコンボを独立したメニューとして追加する。
メニューはファームウェアのモジュールに合わせ、キー動作は zmk-module-runtime-behaviors、マクロとコンボは DYA Studio の「Macro&Combo」と同じく Runtime Macro と Runtime Combo を1つの画面で扱う。
トラックボールは日常的に変える5項目を先に示し、センサーの休止設定は折りたたんで表示する。
キー動作は対象を4系統に絞った上で、個々の動作を細かく調整できるようにする。

実装は専用リポジトリ [`ihiroky/rokibo-studio`](https://github.com/ihiroky/rokibo-studio) に置く。
トラックボール設定を先行して実装し、キーマップ、接続設定、コンボ、キー動作の編集を追加した。
現行ファームウェアの構成と実機での検証結果は、[DYA Studio への移行記録](dya-studio-migration.md)を参照する。

## メニュー構成

| メニュー | 役割 |
| --- | --- |
| キーマップ | DYA Studio の構成を参考に、実機の物理配置上でレイヤーと各キーの割り当てを編集する。文字配列を選び、Shift 付きの割り当てを入力文字で表示できるようにする。キー動作で作成した定義も割り当てられるようにする。 |
| トラックボール | CPI、カーソル感度、スクロールするレイヤー、スクロール倍率を編集する。 |
| キー動作 | Hold-Tap、Mod-Morph、Tap Dance の定義を作成、編集する。 |
| マクロとコンボ | マクロの手順と、コンボの発動するキー位置の組み合わせ、対象レイヤー、判定時間、発動時の動作を編集し、まとめて保存する。 |
| ディスプレイ | IPS 付きドングルの自動消灯、起動ロゴ、電池残量の色、キー表示の配列を編集する。 |
| タッチパッド | 仮想タッチパッドの感度、向き、慣性などを編集する。 |
| 接続 | DYA Studio の接続画面を取り込む。Rokibo Rev.2 の初期対応は、右側 central と USB ドングルへの USB 接続とする。 |

## トラックボール

| 項目 | 画面での操作 | ファームウェアでの処理 |
| --- | --- | --- |
| CPI | センサーが対応する値から選ぶ。 | PMW3610 の既存の Custom Settings RPC を使う。現在のファームウェア既定値は 600 CPI。 |
| カーソル感度 | カーソル移動の倍率を指定する。 | `mouse` プロセッサーの scaling を使う。既定値は 1 倍。 |
| スクロールするレイヤー | 接続中のキーマップから取得したレイヤー名を表示し、チェックボックスで複数選択できるようにする。 | Rokibo の `trackball_motion` が参照する `scroll-layers` を実行時設定にする。初期値は `SCROLL_MACRO`。 |
| スクロール倍率 | スクロール量の倍率を指定する。 | `scroll` プロセッサーの scaling を使う。既定値は 1 倍。 |

スクロールするレイヤーは、名前や表示順に依存しないレイヤー ID で保存する。
既存の「最上位の有効レイヤーを基準に判定する」動作を維持し、選択が空なら通常のカーソル移動にする。
選択されたレイヤーで `trackball_motion` が X/Y 移動をホイール入力へ変換し、その出力を `scroll` プロセッサーが調整する。
既存のスクロール閾値と軸方向は、この変換処理で維持する。
[キーマップの既定値](../config/rokibo_rev2.keymap) · [トラックボールモジュール](https://github.com/ihiroky/zmk-module-runtime-input-processor)

最小報告間隔と、休止までの時間・休止中の読み取り間隔も、CPI と同じ Custom Settings RPC で編集する。
休止1と休止2へ移る時間は、センサーが読み取り間隔に応じた範囲に収める。
保存値がこの範囲を外れる場合は、画面に補正後の値を示す。

## ディスプレイ

IPS 付きドングルが公開する `rokibo__display` サブシステムの設定を、Custom Settings RPC で編集する。
このサブシステムがない構成では、対応していないことを表示する。
[設定項目](dongle-xiao-ips-display.md#設定の変更)

## タッチパッド

両 central が公開する `ihiroky__virtual_touchpad` サブシステムの設定を、Custom Settings RPC で編集する。
このサブシステムがないファームウェアでは、対応していないことを表示する。
[設定の変更](virtual-touchpad.md#設定の変更)

## キー動作

**Behavior 定義**は、キーやコンボから呼び出せる動作と、その判定条件をまとめた設定である。
キー動作の一覧では名前と挙動の概要を表示する。
編集画面では割り当てる動作などを先に示し、判定条件、時間、引数の受け渡しは種類ごとの詳細設定で調整できるようにする。

| 種類 | ZMK の定義 | 編集項目 |
| --- | --- | --- |
| Hold-Tap | `zmk,behavior-hold-tap` | タップ時と長押し時の動作、`flavor`、`tapping-term-ms`、`quick-tap-ms`、押下や他キー入力による判定条件。 |
| Mod-Morph | `zmk,behavior-mod-morph` | 通常時の動作、条件となる修飾キー、その条件を満たしたときの動作。 |
| Tap Dance | `zmk,behavior-tap-dance` | タップ回数ごとの動作と判定時間。 |
| Macro | Runtime Macro（`&rmacro`） | 実行順、タップ・押下・解放、待ち時間。引数の受け渡しは未対応（後述）。 |

既存の `&mt` と `&lt` は、それぞれのキーで指定するタップ先や長押し先をキーマップ画面で編集する。
同じ Behavior を割り当てたすべてのキーに効く判定ルールは、キー動作で編集する。
Rokibo の既定値は両方とも `hold-preferred`、判定時間と連続タップの猶予は 200 ms である。
押下中に値が更新された場合、その押下には押した時点の判定ルールを使う。

たとえば通常は右クリック、左 Ctrl を押していれば進む（MB5）とする Mod-Morph は、一覧にそのとおりの文で表示できる。
編集時は通常時の動作、条件となる修飾キー、条件成立時の動作を個別に指定する。
[既存の Hold-Tap 設定](../config/rokibo_rev2.keymap) · [予備の定義](../config/runtime_hold_taps.dtsi)

## コンボと Behavior の参照

コンボはマクロと同じメニューで、発動条件と発動先を設定する。
発動先の選択肢には、ファームウェアが公開する既存 Behavior と、キー動作で保存した定義を含める。
キーマップの割り当てでも同じ定義を選べるようにする。
再接続や名称変更後も定義を参照できるよう、内部では表示名と区別できる識別子を使う方針とする。
参照中の定義の削除や、他の定義を呼び出す場合の参照制約は、永続化の方式と合わせて設計する。

## 配信、接続、保存

Web アプリのソースと配信設定は、専用リポジトリ `ihiroky/rokibo-studio` で管理する。
GitHub Pages のプロジェクトサイトとして、`https://ihiroky.github.io/rokibo-studio/` に静的サイトを配信する。
ビルド工程は持たず、アセットを相対パスで参照して `/rokibo-studio/` と `localhost` のルートの両方で同じファイルを配信する。
ファームウェアと Studio RPC を公開する側の実装は、`ihiroky/zmk-config-rokibo_rev2` で管理する。
[GitHub Pages のプロジェクトサイト](https://docs.github.com/en/pages/getting-started-with-github-pages/what-is-github-pages#types-of-github-pages-sites)

ブラウザが Web Serial で central の USB CDC ポートに接続し、既存の ZMK Studio RPC と DYA の拡張 RPC を使って設定を読み書きする。
ホスティング先は画面を配信し、設定値は機器側に保存する。
[DYA Studio のソース](https://github.com/cormoran/dya-studio) · [Web Serial API](https://developer.mozilla.org/en-US/docs/Web/API/Web_Serial_API)

| 設定 | 右側 central 構成 | ドングル構成 |
| --- | --- | --- |
| CPI | 右側で適用、保存する。 | ドングルが既存の split relay で中継し、右側 peripheral が適用、保存する。 |
| カーソル感度、スクロールするレイヤー、スクロール倍率 | 右側 central で適用、保存する。 | USB ドングルで適用、保存する。 |
| キーマップ、Behavior、コンボ | 右側 central を設定の管理先とする。 | USB ドングルを設定の管理先とする。 |

接続時に、実機の現在値と利用可能な機能を取得する。
保存操作では変更分を書き込み、保存後に値を読み戻して結果を表示する。
ドングルだけが接続されて右側 peripheral が応答しない場合は、CPI の結果を個別に表示する。

右側のファームウェアは通常の移動量読み取り、CPI 書き込み、センサーの初期化と診断読み取りを PMW3610 専用ワークキューで処理する。キーのスキャンはシステムワークキューで処理する。報告間隔と休止設定は CPI と同じく Custom Settings で変更でき、ビルド時の値を既定値にする。軸反転、スクロール閾値と方向はビルド時の値を使う。センサー診断とレジスタ読み取りは引き続き利用できる。画像キャプチャ・ストリーミングと生レジスタ書き込みの要求にはエラーを返す。
機能の対応状況は接続先のファームウェアに合わせて画面に反映する。

## ファームウェアの対応範囲

現行構成では、キーマップ、CPI、カーソル感度、スクロール倍率の読み書きに既存 RPC を使える。
ランタイムマクロも導入済みで、現在は `&rmacro` とスロット番号でキーマップから呼び出せる。
[現行のランタイムマクロ利用手順](../README.md#dya-studio-でランタイムマクロを使う) · [両 central の実機検証](dya-studio-migration.md)

### Rokibo 固有の機能のモジュール

Rokibo 固有のファームウェア機能は、DYA Studio の Level 3 の構成に合わせて独立した ZMK モジュールに分ける。
各モジュールは protobuf で定義した Custom Studio RPC のサブシステムを持ち、設定の保存には zmk-feature-custom-settings を使う。
この2つのモジュールのために ZMK 本体へパッチは当てない。
モジュールはそれぞれ専用リポジトリに置き、`config/west.yml` でコミットを固定して読み込む。
画面は各モジュールに付けず、Rokibo Studio が各サブシステムの RPC を呼び出す。
[DYA Studio Level 3](https://studio.dya.cormoran.works/developer-guide/level-3)

| モジュール | サブシステム | 内容 |
| --- | --- | --- |
| [zmk-module-runtime-input-processor](https://github.com/ihiroky/zmk-module-runtime-input-processor) | `rokibo__trackball` と `cormoran_rip` | スクロールへの変換、スクロール対象レイヤー、カーソル感度とスクロール倍率。閾値と横方向は Devicetree で指定する。 |
| [zmk-module-runtime-behaviors](https://github.com/ihiroky/zmk-module-runtime-behaviors) | `ihiroky__runtime_behaviors` | 判定ルールを実行時に変更できる Hold-Tap、Mod-Morph、Tap Dance の Behavior と、その設定。 |

スクロール対象レイヤーはスクロール倍率と一緒に `cormoran_rip/scroll` に保存する。以前の倍率は読み込める。旧ファームウェアで設定した対象レイヤーは Devicetree の既定値から設定し直す。
変更は RAM 上で行い、保存要求でまとめてフラッシュに書き込む。
書き込み系の要求は Studio のロックが解除されているときだけ受け付ける。
ファームウェアが保存値を読み出して既存の変換処理に反映し、設定の初期値は Devicetree から取る。
コンボは DYA Studio と同じ Runtime Combo モジュールを両 central で使う。設定は本体のフラッシュに保存し、対象レイヤーはモジュールがレイヤーの並び順で判定するため、レイヤーを並べ替えたときはコンボの対象レイヤーを選び直す。発動時の動作は Studio RPC が公開する既存の Behavior から選べる。
[Runtime Combo モジュール](https://github.com/cormoran/zmk-feature-runtime-combo) · [Rokibo Studio のコンボ操作](https://github.com/ihiroky/rokibo-studio#マクロとコンボ)

### キー動作

Hold-Tap、Mod-Morph、Tap Dance は、zmk-module-runtime-behaviors の Behavior で実行時に変更できるようにした。
モジュールは ZMK の各ドライバーを元に、判定ルールを RAM 上で書き換えられる Behavior を `zmk,behavior-runtime-hold-tap` などの compatible で提供する。
押下時に判定ルールを複製するため、押下中に値が更新されても、その押下は押した時点の判定ルールで処理される。
ZMK はイベントのリスナーをリンク順に呼ぶため、モジュールは自分のソースを ZMK 本体のドライバーと同じ位置に並べる。
ZMK の Hold-Tap、Mod-Morph、Tap Dance のテストを compatible だけ替えてモジュールに移植し、同じ結果になることを確かめる。
[モジュール](https://github.com/ihiroky/zmk-module-runtime-behaviors) · [protobuf の定義](https://github.com/ihiroky/zmk-module-runtime-behaviors/blob/main/proto/ihiroky/runtime_behaviors/runtime_behaviors.proto)

キーマップでは、編集したい定義の compatible をモジュールのものに替える。
`&mt` と `&lt` は、モジュールの `behaviors/runtime_mt_lt.dtsi` を読み込んで載せ替える。
Hold-Tap の設定は Devicetree の各インスタンスにつき1件の Custom Settings に保存し、保存値が空のときは Devicetree の定義を使う。
Tap Dance と Mod-Morph は、モジュールの `behaviors/runtime_definitions.dtsi` が用意する `&rtd <ID>` と `&rmm <ID>` で呼び出す。定義は ID ごとの Custom Settings だけに保存し、Devicetree には書かない。定義のない ID を割り当てたキーは何もしない。
RPC は Behavior のローカル ID と定義の ID で対象を指定し、Studio はこの組み合わせでキーマップの割り当てと対応付ける。

| 種類 | 実行時に変更できる項目 |
| --- | --- |
| Hold-Tap | 判定方式、判定時間、連続タップの猶予、直前の入力による長押しの無効化、retro-tap、判定中の押下、他キーを離すまでの判定の遅延、長押しとタップの Behavior。 |
| Mod-Morph | 通常時と条件成立時の動作、条件となる修飾キー、条件成立後も送る修飾キー。 |
| Tap Dance | 判定時間、タップ回数ごとの動作。回数は最大5まで。 |

`&mt` と `&lt` は `fixed-bindings` を指定し、長押しとタップの Behavior を固定して判定ルールだけを変更できる。
Tap Dance と Mod-Morph は、それぞれ16件まで Studio から作成、削除できる。
Hold-Tap は2つの引数を長押しとタップに使い、定義の ID を渡せないため、予備の定義 `&rht1`〜`&rht8` を `config/runtime_hold_taps.dtsi` に置いた。1つの定義を引数の異なる複数のキーで使い回せる。
`&mt` と `&lt` は動作を変更できないため、空き枠に数えない。
キー動作の画面の「追加」は、空いている ID か、予備の Hold-Tap に中身と名前を設定する。どこかに割り当てたままの ID は、新しい定義に使わない。
名前は Behavior ごとに別の設定として保存し、Rokibo Studio はキーマップ、コンボ、キー動作の画面で Devicetree の `display-name` の代わりに表示する。
キーマップ、コンボ、マクロのどれからも参照されず、ルールも名前も保存していない定義は表示しない。
キーマップの選択肢からは、このうち動作を変更できる空き枠だけを隠し、Mod-Tap と Layer-Tap は常に表示する。
参照の一部を読めなかったときは、すべての定義を表示する。
再帰的な呼び出しを防ぐため、実行時に変更する Behavior の動作には、ほかの実行時変更の対象を指定できない。
[予備の定義](../config/runtime_hold_taps.dtsi)

Macro は「マクロとコンボ」の画面で、既存の Runtime Macro モジュールの RPC により作成、編集、削除する。
キーマップとコンボからは `&rmacro` とスロット番号で呼び出す。
Runtime Macro は引数を受け取らないため、0〜2個の引数を受け渡すマクロは扱わない。
名前の変更でスロット番号が変わる場合があるため、保存後に変わったスロットを画面に表示する。
削除はフラッシュに即時反映されるため、ほかの変更を保存した後に実行する。

## 実機で確認する動作

- 右側 central と USB ドングルの両方で接続し、トラックボール設定を読み出して変更、保存し、再起動後に読み戻せる。
- スクロール対象を複数選んだ場合、選択を解除した場合、レイヤー名や表示順を変更した場合に、保存したレイヤー ID に従ってカーソル移動とスクロールが切り替わる。
- `&mt` と `&lt` の判定ルールを個別に調整でき、カスタム Behavior を作成してキーまたはコンボに割り当て、保存して再接続した後も呼び出せる。
- ドングル構成で右側 peripheral が切断されている場合、CPI の取得や保存結果をカーソル感度などの結果と区別して確認できる。
