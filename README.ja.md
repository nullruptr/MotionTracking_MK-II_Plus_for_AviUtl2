# MotionTracking MK-II Plus for AviUtl2

<table>
	<thead>
		<tr>
			<th style="text-align:center"><a href="README.md">English</a></th>
			<th style="text-align:center">日本語</th>
		</tr>
	</thead>
</table>

AviUtl ExEdit2 でオブジェクトトラッキングを行うプラグイン

## 必要動作環境

- AVX2をサポートしたCPU
- Windows 10以降のOS
- DirectX11.3 が利用できる環境
- AviUtl ExEdit2 version 2.1.18b 以降
- AviUtl ExEdit2 version 2.1.18b にて動作確認済み。

## インストール

zip内の.aux2ファイルを`AviUtl ExEdit2 が汎用プラグインを読み込むお好きなディレクトリ`に置いてください。
MotionTracking_modelディレクトリは、`MotionTrackingMKIIPlusforAviUtl2.aux2`と同じディレクトリ内に新規作成してください。

AviUtl ExEdit2 の`表示`メニューに"MotionTracking MK-II Plus for AviUtl2"が追加されていたら成功です。

また、機械学習を用いたトラッキングアルゴリズムであるDaSiamRPN, Nano, Vitを使用する場合、追加で作業が必要です。(学習データを同梱することが困難であるため)

### DaSiamRPN 用

[こちらのURL](https://github.com/opencv/opencv/blob/4.x/samples/dnn/dasiamrpn_tracker.cpp)のソースコードにコメントアウトとして記載されているURLより

- dasiamrpn_model.onnx
- dasiamrpn_kernel_r1.onnx
- dasiamrpn_kernel_cls1.onnx

をダウンロードし、`MotionTracking_modelディレクトリ内`に置いてください。

### Nano 用

[こちらのURL](https://github.com/HonglinChu/SiamTrackers/tree/18b7791360acb3f6d276d47376a6f1ed516f1628/NanoTrack/models/nanotrackv2)より

- nanotrack_backbone_sim.onnx
- nanotrack_head_sim.onnx

をダウンロードし、`MotionTracking_modelディレクトリ内`に置いてください。

### Vit 用

[こちらのURL](https://github.com/opencv/opencv_extra/blob/4.x/testdata/dnn/onnx/models/vitTracker.onnx)より

- vitTracker.onnx

をダウンロードし、`MotionTracking_modelディレクトリ内`に置いてください。

## Pre-track

解析の前処理を行います。メイン画面の `▶ Legacy Flow` 内の Pre-track ボタン、または、Edit Result 画面の Pre-track ボタンより利用可能です。

1. Pre-track: HSV Cvt
   RGB画像をHSVに変換し、それをRGB画像の様に表示させます。また、HSVチャンネルの一つのみを表示させることができます。

2. Pre-track: BGSubtraction  
   背景から動く物体を分離することを目的とする機能です。分離したRGB画像を出力するか、グレースケールのマスクを出力することができます。Rangeの値を大きくしすぎた場合、メモリ不足を引き起こす可能性がありますので、ご注意ください。

## ヘルプ

### MotionTracking MK-II Plus

#### 使用方法

1. Range より、選択区間を選びます。選べるものは、以下の通りです。

- All：全区間
- Selected Range：選択区間
- Selected Object：選択中オブジェクトの区間

2. Set で範囲を確定します。(Set しなかった場合、Edit Result を押すと自動で Set されます)
3. Edit Result を開きます。
4. 結果を編集し終えたら、x で閉じます。
5. Insert Object で、結果をタイムラインに挿入します。

##### Edit Result の操作

操作に必要なボタンの説明を行います。

| ボタン                | ショートカット | 内容                                                     |
| --------------------- | -------------- | -------------------------------------------------------- |
| `[`                   | Alt + ↓        | 現在のフレームを解析区間の開始点にする                   |
| `[-`                  | なし           | 開始点を先頭に戻す                                       |
| `]-`                  | なし           | 終了点を末尾に戻す                                       |
| `]`                   | Alt + ↑        | 現在のフレームを解析区間の終了点にする                   |
| `\|◀◀`                | なし           | 開始点へ移動する                                         |
| `\|◀T`                | Alt + ←        | 結果がある区間の、前の端へ移動する                       |
| `◀`                   | なし           | 逆方向に再生する。もう一度押すと停止                     |
| `◀\|`                 | Ctrl + ←       | 1 フレーム戻る                                           |
| `\|▶`                 | Ctrl + →       | 1 フレーム進む                                           |
| `▶`                   | Space          | 順方向に再生する。もう一度押すと停止                     |
| `T▶\|`                | Alt + →        | 結果がある区間の、次の端へ移動する                       |
| `▶▶\|`                | なし           | 終了点へ移動する                                         |
| `->` / `<->` / `Loop` | なし           | 再生方法を切り替える。端で停止 / 端で折り返し / 繰り返し |
| `◀T`                  | `<`            | 開始点に向かって連続で解析する。もう一度押すと停止       |
| `◀T\|`                | `:`            | 前の 1 フレームを解析する                                |
| `\|T▶`                | `;`            | 次の 1 フレームを解析する                                |
| `T▶`                  | `>`            | 終了点に向かって連続で解析する。もう一度押すと停止       |
| `Result List`         | なし           | 解析結果の一覧を表示する                                 |
| `Pre-track`           | なし           | Pre-track の設定画面を表示する                           |

ボタンのない操作は、以下の通りです。

| 操作                         | ショートカット   | 内容                                                   |
| ---------------------------- | ---------------- | ------------------------------------------------------ |
| 矩形の移動                   | ← → ↑ ↓          | 1 ピクセル移動する。Shift を併用すると 10 ピクセル移動 |
| 削除                         | Delete           | 結果を削除する                                         |
| 切り取り / コピー / 貼り付け | Ctrl + X / C / V | 結果を切り取り、コピー、貼り付けする                   |
| 元に戻す                     | Ctrl + Z         | 直前の編集を取り消す                                   |
| やり直し                     | Ctrl + Shift + Z | 取り消した編集をやり直す                               |
| ドラッグの取り消し           | Esc              | マウスで編集中の結果を元に戻す                         |

- 解析は、現在のフレームに成功した結果があり、解析区間内にいるときに実行できます。追跡に失敗するか、区間の端に着くと停止します。
- Result List にフォーカスがあるとき、↑ ↓ は行の選択になります。

##### Result List の操作

Edit Result 画面の `Result List` ボタンで表示します。
解析結果をフレームごとに一覧表示し、数値で確認する画面です。

**列の意味**
| frame | x | y | width | height |
| --- | --- | --- | --- | --- |
| フレーム番号 | 矩形のx座標 | 矩形のy座標 | 矩形の幅 | 矩形の高さ |

矩形がないフレームは、`frame` 以外が空欄になります。
行をクリックすると、Edit Result がそのフレームへ移動します。Shift や Ctrl を併用すると、複数の行を選択できます。

**行の色**

| 色   | 意味                       |
| ---- | -------------------------- |
| 黄   | 解析区間の開始点及び終了点 |
| 水色 | Edit Result で表示中の行   |
| 緑   | 解析成功                   |
| 赤   | 解析失敗                   |
| 白   | 未解析または削除           |

黄色の行以外は、選択すると Windows の選択色で表示されます。

**右クリックメニュー**

| 項目          | ボタン | ショートカット | 内容                                       |
| ------------- | ------ | -------------- | ------------------------------------------ |
| Cut           | なし   | Ctrl + X       | 選択行の結果をコピーして削除する           |
| Copy          | なし   | Ctrl + C       | 選択行の結果をコピーする                   |
| Paste         | なし   | Ctrl + V       | コピーした結果を貼り付ける                 |
| Delete        | なし   | Delete         | 選択行の結果を削除する                     |
| Set In Point  | `[`    | Alt + ↓        | 選択した先頭の行を、解析区間の開始点にする |
| Set Out Point | `]`    | Alt + ↑        | 選択した末尾の行を、解析区間の終了点にする |

- `[`、`]` とそのショートカットは、選択行ではなく、Edit Result で表示中のフレームを使います。
- 1 行だけコピーした場合は、選択したすべての行に貼り付けます。
- 複数行をコピーした場合は、選択した先頭の行から、コピー元と同じ並びで貼り付けます。
- 結果がない行をコピーして貼り付けると、貼り付け先の結果は削除されます。
- Cut、Delete、Paste は、Ctrl + Z で元に戻せます。

##### 旧処理フロー

> [!IMPORTANT]
> MotionTracking MK-II Plus 及び MotionTracking MK-II Plus for AviUtl2 version r114_5 まででの使い方で利用する方法です。
> `▶ Legacy Flow` の中に格納されています。
> Edit Result をはじめ、様々な機能の実装により、UX が大きく変わりました。
> AviUtl 版から移行した方が混乱しないように、従来の処理も残しています。

0. トラッキングしたいフレームの範囲を選択する。
1. 「Select Object」ボタンをクリックし、ポップアップウィンドウ内で追跡するオブジェクトをドラッグして指定する。ポップアップウィンドウをxまたはF3で閉じる。
2. 「Analyze」ボタンをクリックし、解析終了まで待つ。解析を中断するには、x ボタンをクリックする。
3. 「View Result」ボタンをクリックし、結果を確認。もし結果が良かった場合は、「Invert Position」オプションを用途によって有効化し、「Insert Object」をクリックしてInsert Object または、Object ファイルを保存する。よくなかった場合は、「Edit Result」で結果を編集するか、「Clear Result」をクリックして、結果を削除し、ステップ0か1に戻る。

> [!NOTE]
> **旧処理フローとEdit Result の解析データ取り扱いについて**
>
> - Range を Set せずに Select Object をしても特に問題なく利用可能です。Range は、デフォルトで、Selected Range を選択しており、Select Object を押し、解析対象を選択したら自動で Range は Set されます。
> - Analyze での解析結果は、Edit Result で編集可能です。
> - Edit Result で編集した結果は、View Result で閲覧可能です。
> - Select Object で選択した矩形は、Edit Result に反映されません。
> - Edit Result で、最初のフレームに矩形を描いていても、Select Object には反映されません。従って、Analyze ボタンを押しても、Nothing Selected となります。
> - Analyze を実行すると、Edit Result で編集した内容は上書きされます。

#### Export Object File

正常な結果に1フレームのみ挟まれたエラーの自動補正機能が搭載されています。
CJKファイル名もサポートされています。
`Type` の Update Selected Object と Create New from Selected Object には対応していません。

#### オプション

##### プルダウンメニューのオプション

###### Method

解析で使用するアルゴリズムを指定します。

1. Multi Instance Learning
2. KCF
3. CSRT
4. DaSiamRPN
5. Nano
6. Vit

###### Hue

Edit Result、Object Selection、View Resultで表示される矩形の色相を指定します。

##### Wnd Scale

Edit Result / Select Object / View Result で表示されるウィンドウの表示倍率を設定します。0.00~1.00 の範囲で指定できます。一番右(--)で無効になります。
外部から強制的に画面サイズを変更している関係上、View Result でトラックバーが極端に小さくなる不具合があります。View Result で利用する場合は、お気を付けください。

##### Insert Object のオプション

- Type：結果の出力タイプ
    1. Graphic
       図形オブジェクトを挿入します。
    2. Sub-Filter
       部分フィルタを挿入します。
    3. Filter effect
       フィルタ効果(座標)を挿入します。
    4. Update Selected Object
       X, Y を持つ選択中のオブジェクトを更新します。
       入力されている中間点は、上書きされますので、ご注意ください。
       選択オブジェクトが動画のときは、「座標」エフェクトを追加して X, Y を設定します。
    5. Create New from Selected Object
       X, Y を持つ選択中のオブジェクト情報を照会し、その複製に結果を適用します。
- Invert Position : トラッキング結果の座標を反転させるか
- Ignore Aspect Ratio : アスペクト比を無視し、拡大率で出力するか
- Smooth (Savitzky–Golay filter)
  チェックを入れると、解析結果の震えを抑制します。
  `▶ Smooth Settings`に設定項目があります。基本的にデフォルトの設定の`Medium`で問題ありません。
  Window と Polyorder は、`Custom` のときに変更できます。
    - Strength : Weak / Medium / Strong / Custom からフィルタの強さを選択する。`Window > Polyorder` が必須条件のため、これを満たさないとエラーになる。
    - Window : 計算に使用するデータ点数を指定する。`3, 5, 7, 9, 11`の中から指定可能。大きすぎる場合、数値の細かな特徴が失われる。小さすぎる場合、ノイズが十分に除去されない。
    - Polyorder : 近似に用いる多項式の次数。`2, 3, 4`の中から指定可能。高すぎる場合、過剰なフィッティングに伴い、新たなノイズが生じる可能性がある。低すぎる場合、平滑化されすぎるため、大きな動きに追従できない可能性がある。

### Pre-track:BGSubtraction

#### 共通パラメータ

- Range : 現在のフレームの前後何フレームを解析に使用するか [30]
- Shadow : 1= 影の検出を有効化 [0]

#### MOG2のみ

- NMix : 背景モデルのガウス成分の数 [5]
- BG% : 背景比率 [70%]

#### KNNのみ

- d2T : あるピクセルがそのサンプルに近いかどうかを判断するための、ピクセルとサンプルの距離の2乗のしきい値 [400]

## ソースからのビルド

[HOWTOBUILD.ja.md](.github/HOWTOBUILD.ja.md) をご覧ください。

## バグ報告

- [GitHub](https://github.com/nullruptr/MotionTracking_MK-II_Plus_for_AviUtl2)
