# 仮想タッチパッドの設定とビルド

トラックボールのジェスチャーに使う[zmk-module-virtual-touchpad](https://github.com/ihiroky/zmk-module-virtual-touchpad)の、Rokiboでの設定と確認状況をまとめる。
ジェスチャーの設計と実測値は、モジュールの[ジェスチャーの設計](https://github.com/ihiroky/zmk-module-virtual-touchpad/blob/main/docs/gesture-plan.md)にある。

## キー割り当て

レイヤー6（`/`の長押し）に置く。

| キー | 割り当て |
| --- | --- |
| J | `&vtp VTP_SCROLL` |
| M | `&vtp VTP_ZOOM` |
| `,` | `&vtp VTP_3F` |
| `.` | `&vtp VTP_4F` |

右手だけで操作できるようにこの位置にした。
小指で`/`を押さえて親指でボールを回すと、人差し指の内側の列（H、N）は押しにくいので使わない。
修飾キーは、左手側最下段の`&trans`でベースレイヤーのものを使う。
Studioで保存した割り当てが優先されるため、反映されないときはStudioで設定する。

## 感度とパッドの大きさ

両centralで共通の値を[rokibo_rev2-virtual-touchpad.dtsi](../boards/shields/rokibo_rev2/rokibo_rev2-virtual-touchpad.dtsi)に置く。
値の根拠はモジュールの設計文書を参照。

## 設定の変更

感度、向き、慣性などは、[Rokibo Studio](https://github.com/ihiroky/rokibo-studio)の「タッチパッド」画面から、書き込み直さずに変更できる。
パッドの大きさ（`width`、`height`）はビルド時の値で決まり、Studioからは変えられない。

- 変更は次に`&vtp`のキーを押したときから効く。
- 設定は接続中のcentralに保存されるため、ドングルと右側では別の値になる。
- 保存した値は、ファームウェアを書き換えてもdtsiの値より優先される。

各項目の意味と範囲は、モジュールの[Parameters](https://github.com/ihiroky/zmk-module-virtual-touchpad#parameters)を参照。

## 手元のモジュールでのビルド

モジュールを変更して試すときは、[ローカルビルド](dya-studio-migration.md#ローカルビルド)の手順で、`--local-module`にモジュールのチェックアウトを指定する。
次の例は、モジュールをこのリポジトリの隣に置いた場合のもの。

```bash
docker run --rm --user "$(id -u):$(id -g)" \
  -e XDG_CACHE_HOME=/tmp/zephyr-cache -v "$PWD:/repo" -v "$PWD/..:/projects:ro" -w /repo \
  zmkfirmware/zmk-build-arm:4.1@sha256:edb1c953438c6f720ddb79c3762f3972013b7fbbaf4fff3592fc869983e7afc5 \
  python3 scripts/build-firmware.py --local-module /projects/zmk-module-virtual-touchpad
```

書き込むのはcentralだけでよい。
ドングルをbootloaderにすると`XIAO-BOOT`としてマウントされるので、UF2をコピーする。
コピー直後に出るカーネルのI/Oエラーは、ドングルの再起動によるもので問題ない。

## 未確認の項目

- 3本指、4本指のタップ（実機）
- `swipe-scale-percent`を1200にした後の、スワイプの感触
- Rokibo Studioからの設定変更（実機）
- Windowsでの動作全般
