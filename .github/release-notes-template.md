<!-- 「要／不要」はどちらかを残し、このコメントを消してから公開する。 -->

## 変更点

- （記入する）

## 更新に必要な作業

| 作業 | 要否 |
| --- | --- |
| 設定の消去（`rokibo_rev2-reset.uf2`） | 要／不要 |
| 左右とドングルの再ペアリング | 要／不要 |
| PCのBluetooth登録のやり直し | 要／不要 |

設定を消去すると、Rokibo Studioで変えた割り当てとペアリング情報も消えます。

## 書き込むファイル

使う機器すべてに、同じバージョンのファイルを書き込んでください。

| 書き込み先 | ドングルなし | ドングルあり |
| --- | --- | --- |
| 右手側 | `rokibo_rev2-right.uf2` | `rokibo_rev2-right-peripheral.uf2` |
| 左手側 | `rokibo_rev2-left.uf2` | `rokibo_rev2-left.uf2` |
| 標準のドングル | — | `rokibo_rev2-dongle.uf2` |
| ディスプレイ付きドングル | — | `rokibo_rev2-dongle-plus-ips.uf2` |
