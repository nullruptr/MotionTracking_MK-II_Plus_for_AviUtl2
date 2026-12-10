# How to Build

<table>
	<thead>
		<tr>
			<th style="text-align:center">English</th>
			<th style="text-align:center"><a href="HOWTOBUILD.ja.md">日本語</a></th>
		</tr>
	</thead>
</table>

Below are the steps to build with MSVC on Windows (both Release and Debug).

### Prerequisites

- Windows 10/11
- [Visual Studio 2022](https://visualstudio.microsoft.com/) with the "Desktop development with C++" workload (MSVC v143 toolset, Windows 10/11 SDK)
- [Git](https://git-scm.com/) (to fetch submodules)
- [Python](https://www.python.org/) 3.13 or later
- [Poetry](https://python-poetry.org/) (used to install Conan into a managed virtual environment)
- [Chocolatey](https://chocolatey.org/) (used to install make / CMake)
- make
- [CMake](https://cmake.org/) 3.20 or later

You can install Python from the [python.org](https://www.python.org/) installer or via winget:

```powershell
winget install --id Python.Python.3.13 -e
```

The winget package sets up the `py` launcher and `PATH` automatically. After installing, **open a new shell** and confirm `py --version` reports 3.13 or later.

> Note: This is normally unnecessary. But if a Microsoft Store stub (`WindowsApps\python.exe`) from a previous Python setup takes precedence and the `python` command opens the Store instead, disable `python.exe` / `python3.exe` under Settings > Apps > App execution aliases.

### 1. Clone the repository

Make sure to fetch the `src/aviutl2_sdk` submodule as well.

```bash
git clone --recursive https://github.com/nullruptr/MotionTracking_MK-II_Plus_for_AviUtl2.git
cd MotionTracking_MK-II_Plus_for_AviUtl2
```

If you already cloned without submodules:

```bash
git submodule update --init --recursive
```

### 2. Install Poetry

Use the official installer. (See the [Poetry docs](https://python-poetry.org/docs/#installing-with-the-official-installer).)

```powershell
(Invoke-WebRequest -Uri https://install.python-poetry.org -UseBasicParsing).Content | py -
```

Confirm `poetry --version` works afterwards. If the command is not found, add Poetry's install location (`%APPDATA%\pypoetry\venv\Scripts`) to your user `PATH`:

```powershell
$p = "$env:APPDATA\pypoetry\venv\Scripts"
[Environment]::SetEnvironmentVariable("Path",[Environment]::GetEnvironmentVariable("Path","User")+";$p","User")
```

The `PATH` change takes effect in newly opened shells. Restart your shell and re-check `poetry --version`.

### 3. Set up Conan

From the repository root, install the Poetry-managed virtual environment, which includes Conan:

```bash
poetry install
```

This installs `conan` (Conan 2.x), declared in `pyproject.toml`, into the virtual environment. Run subsequent Conan commands as `poetry run conan ...`.

If this is your first time using Conan on this machine (i.e. `~/.conan2/profiles/default` doesn't exist yet), create the default build-context profile once:

```bash
poetry run conan profile detect --force
```

The host-context profiles actually used for the build are already provided in the repository, so you don't need to create them yourself:

- Release: [`profiles/msvc-release`](../profiles/msvc-release)
- Debug: [`profiles/msvc-debug`](../profiles/msvc-debug)

### 4. Build with MSVC

The first build also builds the dependency (OpenCV) from source, so it can take 30+ minutes. It's recommended to run the build from an "x64 Native Tools Command Prompt for VS 2022" or "Developer PowerShell for VS 2022".

#### Setting up make / CMake

Install `make` and CMake with [Chocolatey](https://chocolatey.org/) (same setup as CI).

If Chocolatey is not installed yet, install it first by following the [official instructions](https://chocolatey.org/install) in an **elevated PowerShell**.

Then, in an **elevated PowerShell** (right-click "PowerShell" in the Start menu and choose "Run as administrator"), run:

```powershell
choco install make -y
choco install cmake -y
```

After installation, **open a new shell** and confirm `make --version` and `cmake --version` (3.20 or later) work (Chocolatey sets up `PATH` automatically).

> Note: The "Desktop development with C++" workload of Visual Studio 2022 ships CMake, and running from a "Developer PowerShell for VS 2022" puts it on `PATH`, so `choco install cmake` is not required in that case (installing it anyway is harmless).

Once make is set up, run the following:

```bash
cd src

# Release build
make compile

# Debug build
make compile-debug
```

If you use clangd, run `make compdb` separately after building to generate `compile_commands.json`.

### 5. Build output

On success, the `.aux2` file is generated at:

- Release: `src/build/build/Release/MotionTrackingMKIIPlusforAviUtl2.aux2`
- Debug: `src/build-debug/build/Debug/MotionTrackingMKIIPlusforAviUtl2.aux2`

Place the generated `.aux2` file, along with the `MotionTracking_model` folder, into the directory where AviUtl ExEdit2 loads general plugins (see the "Installation" section above).

### 6. Debugging

Debug as follows:

1. Copy the Debug build's `MotionTrackingMKIIPlusforAviUtl2.aux2` and `MotionTrackingMKIIPlusforAviUtl2.pdb` into the plugin loading directory
2. Open `src/build-debug/build/MotionTrackingMKIIPlusforAviUtl2.sln` in Visual Studio
3. In Solution Explorer, right-click `MotionTrackingMKIIPlusforAviUtl2`
4. From the context menu, click `Set as Startup Project`
5. Confirm that `MotionTrackingMKIIPlusforAviUtl2` is now shown in bold
6. Right-click `MotionTrackingMKIIPlusforAviUtl2` again -> Properties, to open the `MotionTrackingMKIIPlusforAviUtl2 Property Pages` dialog
7. In the tree on the left, open Configuration Properties -> Debugging
8. Set Command to the full path of `aviutl2.exe` (with the default AviUtl2 install location, `C:\Program Files\AviUtl2\aviutl2.exe`)
9. Set Working Directory to the folder containing `aviutl2.exe` (with the default AviUtl2 install location, `C:\Program Files\AviUtl2`)
10. Apply the changes on the Property Pages dialog and close it
11. Press F5 to start debugging
