# benchmark_tool

<!-- TODO: one or two sentences on what the tool measures and why -->

## Requirements

- Windows 10/11, 64-bit
- Visual Studio 2022 or newer, with:
  - the **Desktop development with C++** workload
  - the **C++ CMake tools for Windows** component (provides CMake 3.25+ and Ninja)

## Building

### Command line

Open **x64 Native Tools Command Prompt for VS 2022** (or the one for your Visual Studio version) and run from the repository root:

```bat
cmake --workflow --preset msvc-release
```

The executable is written to `build\msvc-release\benchmark_tool.exe`.
For a debug build, use `msvc-debug` instead.

### VS Code

1. Open the folder and install the recommended extensions (CMake Tools, C/C++).
2. Select a configure preset: **MSVC Release** or **MSVC Debug** (status bar, or `Ctrl+Shift+P` → *CMake: Select Configure Preset*).
3. **F7** builds, **F5** builds and starts the debugger.

## Running

```bat
.\build\msvc-release\benchmark_tool.exe [seconds]
```

`seconds` is the duration of each of the four scenarios (2–300, default 10).
Results are appended to `jitter_results.csv` in the current directory.

**Run as administrator.** Without admin rights, Windows silently downgrades the REALTIME priority class to HIGH, so scenarios 3 and 4 do not measure what they claim to. From an elevated terminal, run the command above. In VS Code, use the **Run elevated** task (*Terminal → Run Task… → Run elevated*), which builds the selected preset and launches it with a UAC prompt.
