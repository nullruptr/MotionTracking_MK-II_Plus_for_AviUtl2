# ビルド方法

<table>
	<thead>
		<tr>
			<th style="text-align:center"><a href="HOWTOBUILD.md">English</a></th>
			<th style="text-align:center">日本語</th>
		</tr>
	</thead>
</table>

以下では、Windows上でMSVCを用いてビルドする手順(Release版/Debug版共通)を説明します。

### 必要なもの

- Windows 10/11
- [Visual Studio 2022](https://visualstudio.microsoft.com/ja/) (「C++によるデスクトップ開発」ワークロード。MSVC v143 ツールセット、Windows 10/11 SDK を含む)
- [Git](https://git-scm.com/)(サブモジュール取得のため)
- [Python](https://www.python.org/) 3.13 以上
- [Poetry](https://python-poetry.org/)(Pythonの依存関係・仮想環境管理。この後の手順でConanをインストールするために使用)
- [Chocolatey](https://chocolatey.org/)(make / CMake の導入に使用)
- make
- [CMake](https://cmake.org/) 3.20 以上

Python は [python.org](https://www.python.org/) のインストーラーを使うか、winget で導入できます。

```powershell
winget install --id Python.Python.3.13 -e
```

winget 版はインストール時に `py` ランチャーと PATH を自動設定します。インストール後は**新しいシェルを開いて**、`py --version` が 3.13 以上を返すことを確認してください。

> 補足: 通常は不要ですが、過去に Python を使っていた環境などで Microsoft Store のダミー(`WindowsApps\python.exe`)が優先され、`python` コマンドが Store を開いてしまう場合は、「設定 > アプリ > アプリ実行エイリアス」で `python.exe` / `python3.exe` を無効化してください。

### 1. リポジトリの取得

サブモジュール(`src/aviutl2_sdk`)を含めて取得してください。

```bash
git clone --recursive https://github.com/nullruptr/MotionTracking_MK-II_Plus_for_AviUtl2.git
cd MotionTracking_MK-II_Plus_for_AviUtl2
```

すでにサブモジュールなしでクローン済みの場合は、以下で取得できます。

```bash
git submodule update --init --recursive
```

### 2. Poetry のインストール

公式のインストーラーを使用してインストールしてください。([Poetry公式ドキュメント](https://python-poetry.org/docs/#installing-with-the-official-installer))

```powershell
(Invoke-WebRequest -Uri https://install.python-poetry.org -UseBasicParsing).Content | py -
```

インストール後、`poetry --version` が実行できることを確認してください。PATHが通っていない場合は、以下を実行して Poetry のインストール先(`%APPDATA%\pypoetry\venv\Scripts`)をユーザーの PATH に追加してください。

```powershell
$p = "$env:APPDATA\pypoetry\venv\Scripts"
[Environment]::SetEnvironmentVariable("Path",[Environment]::GetEnvironmentVariable("Path","User")+";$p","User")
```

PATH の変更は新しく開いたシェルから有効になります。シェルを再起動してから `poetry --version` を再確認してください。

### 3. Conan のセットアップ

リポジトリのルートで、以下を実行し、Poetryの仮想環境(Conanを含む)を作成します。

```bash
poetry install
```

これにより、`pyproject.toml`に記載されている`conan`(Conan 2系)が仮想環境内にインストールされます。以降のConanコマンドは`poetry run conan ...`のように実行します。

Conanを初めて使用する場合(`~/.conan2/profiles/default`が存在しない場合)は、ビルド環境用(build context用)のデフォルトプロファイルを1度だけ作成してください。

```bash
poetry run conan profile detect --force
```

なお、実際にビルドで使用するホスト側(host context)のプロファイルは、リポジトリに同梱されている以下のファイルを使用します(手動での作成は不要です)。

- Release版: [`profiles/msvc-release`](../profiles/msvc-release)
- Debug版: [`profiles/msvc-debug`](../profiles/msvc-debug)

### 4. MSVC でのビルド

依存ライブラリ(OpenCV)のビルドを含むため、初回は時間がかかります(30分以上かかる場合があります)。
ビルドは「x64 Native Tools Command Prompt for VS 2022」または「Developer PowerShell for VS 2022」から実行することを推奨します。

#### make / CMake のセットアップ

make と CMake は [Chocolatey](https://chocolatey.org/) からインストールします(CI と同じ構成)。

Chocolatey が未導入の場合は、[公式手順](https://chocolatey.org/install)に従い、**管理者権限の PowerShell** で先にインストールしてください。

その後、**管理者権限の PowerShell**(スタートメニューで「PowerShell」を右クリック →「管理者として実行」)で、以下を実行してください。

```powershell
choco install make -y
choco install cmake -y
```

インストール後は**新しいシェルを開いて**、`make --version` と `cmake --version`(3.20 以上)が実行できることを確認してください(PATH は Chocolatey が自動で設定します)。

> 補足: Visual Studio 2022 の「C++によるデスクトップ開発」ワークロードには CMake が同梱されており、「Developer PowerShell for VS 2022」から実行する場合はそちらが PATH に入るため、`choco install cmake` は不要です(入れても問題ありません)。

make のセットアップ完了後、下記内容を実行します。

```bash
cd src

# Release 版
make compile

# Debug 版
make compile-debug
```

clangd を利用する場合は、ビルド後に `make compdb` を別途実行して `compile_commands.json` を生成してください。

### 5. ビルド成果物

ビルドが成功すると、以下の場所に`.aux2`ファイルが生成されます。

- Release版: `src/build/build/Release/MotionTrackingMKIIPlusforAviUtl2.aux2`
- Debug版: `src/build-debug/build/Debug/MotionTrackingMKIIPlusforAviUtl2.aux2`

生成された`.aux2`ファイルと、`MotionTracking_model`ディレクトリを、AviUtl ExEdit2 が汎用プラグインを読み込むディレクトリに配置してください(詳細は上記「インストール」の項を参照)。

### 6. デバッグの方法

デバッグは以下の手順で行います。

1. ビルドで生成された Debug版の `MotionTrackingMKIIPlusforAviUtl2.aux2`と`MotionTrackingMKIIPlusforAviUtl2.pdb`をプラグインを読み込むディレクトリにコピー
2. `src/build-debug/build/MotionTrackingMKIIPlusforAviUtl2.sln` をVisual Studioで開く
3. ソリューションエクスプローラーで、`MotionTrackingMKIIPlusforAviUtl2`を右クリック
4. 右クリックメニューより、`スタートアップ プロジェクトに設定` をクリック
5. `MotionTrackingMKIIPlusforAviUtl2`が太字になっていることを確認する
6. 再度、`MotionTrackingMKIIPlusforAviUtl2`を右クリック -> プロパティ -> `MotionTrackingMKIIPlusforAviUtl2 プロパティ ページ` を開く
7. 画面左のツリーを、構成プロパティ -> デバッグの順で開く
8. コマンドに `aviutl2.exe` が存在するフルパスを入力(AviUtl2 のデフォルト設定なら `C:\Program Files\AviUtl2\aviutl2.exe`)
9. 作業ディレクトリに `aviutl2.exe` が存在するフォルダパスを入力(AviUtl2 のデフォルト設定なら、 `C:\Program Files\AviUtl2`)
10. `プロパティ ページ` 変更内容を適用し、閉じる
11. F5 でデバッグを開始
