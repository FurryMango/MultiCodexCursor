# MultiCodexCursor 0.4.0

[简体中文](README.md) · **English** · [Download the Windows x64 setup ZIP](https://github.com/FurryMango/MultiCodexCursor/releases/download/v0.4.0/MultiCodexCursor-0.4.0-Setup.zip)

MultiCodexCursor lets Codex inspect and operate Windows apps while you keep using your mouse. Each agent gets a virtual pointer and can work in its own window. The C++17 server uses Win32 window messages, GDI+ overlays and MCP over stdio. Apps may still take focus or ignore background input.

![Virtual pointer with a blue halo](bin/cursor.png)

## Quick start

1. Install Codex CLI and check that `codex mcp --help` works. Extract the ZIP to a permanent folder. The included executable runs without Python or a compiler.
2. Review [install.ps1](install.ps1), then double-click **register.cmd**. Look for `Verified`, `Skill` and `Instructions` in the output.
3. Quit Codex completely, reopen it and start a new conversation. If you move the project, repeat steps 2 and 3 from its new location.

### One-step deployment prompt for an AI assistant

Open the project in an assistant that can run Windows commands and paste this prompt.

```text
Deploy MultiCodexCursor for my current Windows account. Locate the folder containing install.ps1, register.cmd and src/main.cpp. Read the README and installer. Check Codex CLI, bin/MultiCodexCursor.exe, cursor.png and cursor.ini. If only the EXE is missing, run build.cmd and verify its exit code. Do not download untrusted binaries.
Run .\register.cmd --quiet from the project root to register the MCP server, install the global skill and set the desktop preference for main agents and subagents. Preserve unrelated settings and leave running Codex sessions open.
Run powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\install.ps1 -CheckOnly and codex mcp get multi-codex-cursor --json. Report the enabled state, path, version, tool count, agent_id support, configuration paths and backup location.
If the connected tools accept agent_id, call status with main to check the live version. Explain if a restart is needed. Do not operate my apps or send messages to test the installation.
```

### Manual installation and verification

Run these commands in PowerShell from the project root. Skip the first command to check an existing installation without registering it again.

```powershell
.\register.cmd --quiet
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\install.ps1 -CheckOnly
codex mcp get multi-codex-cursor --json
```

`-CheckOnly` launches a temporary process, initializes MCP, lists tools and queries an unbound test ID. It checks the CLI configuration and installed files. A running client may still have an older process or tool schema.

| Component | What the installer changes |
| --- | --- |
| MCP | Registers the absolute path to `bin\MultiCodexCursor.exe` for the current user and updates an existing entry of the same name. |
| [Skill](skills/multi-codex-cursor/SKILL.md) | Copies the skill and `agents/openai.yaml` to `%USERPROFILE%\.codex\skills\multi-codex-cursor`. |
| [Desktop preference](priority.md) | Maintains one marked block in global `AGENTS.md`, or in a nonempty `AGENTS.override.md` if present. |
| Backups | Saves existing configuration, instructions and the same-named skill under `%USERPROFILE%\.codex\backups\multi-codex-cursor\<timestamp>`. Keep backups private. |

If set, `CODEX_HOME` replaces the default `%USERPROFILE%\.codex` location. The EXE runs as a stdio server and has no setup window. The bundled skill and desktop instructions are written in Chinese.

## Try it in a new conversation

> Call multi-codex-cursor status with agent_id main. Report the connected version, binding and cursor visibility without operating any windows.

> Use $multi-codex-cursor with two subagents, worker_a and worker_b. Assign one of my two test windows to each agent. Preview a pointer at the center of each window without clicking or typing. Verify both pointers and release both bindings.

The host creates subagents. The desktop preference applies when the tools are available, subject to explicit user choices and higher-priority instructions.

## Multiple windows

Pass a stable `agent_id` on **every** call. Use `main` for the main agent and a unique ID per worker. IDs allow 1–32 ASCII letters, digits, underscores or hyphens. Omitting the ID selects `default`. Each server supports up to 16 active agents. Calls run in order within an agent and can overlap across agents. IDs route requests and provide no access control.

Only one agent may bind a given top-level window. Rebinding releases the previous target first, even if the next binding fails. Each agent should release its own window when finished. Replace the example window handle and PID with current values from `windows`.

| Call | Example arguments |
| --- | --- |
| windows | `{"agent_id":"worker_a"}` |
| bind | `{"agent_id":"worker_a","hwnd":12345,"pid":6789}` |
| status / screenshot | `{"agent_id":"worker_a"}` |
| pointer | `{"agent_id":"worker_a","x":100,"y":80,"click":false}` |
| bind to release | `{"agent_id":"worker_a","hwnd":0,"pid":0}` |

## MCP tools

Find the target with `windows`, bind it, check `status.valid` and inspect a screenshot or UI tree. Coordinates are pixels from the top-left of the client area. Rebind after resizing. Verify outcomes before retrying because `posted` only confirms that Windows accepted a message for delivery.

| Tool | Arguments and behavior |
| --- | --- |
| windows | Lists visible window titles, handles, process IDs and client sizes. |
| bind | Accepts `hwnd` and `pid`. Set both to zero to unbind. |
| status | Reports version, process, binding, validity, size, foreground state, agent ID, pause state and cursor and indicator visibility. |
| screenshot | Captures the client area via PrintWindow as a PNG, up to 24 million pixels and 16 MiB encoded. |
| get_ui_tree | Reads Windows UI Automation controls, up to 150 nodes and depth 10, with the root at depth 0. Each rect contains x, y, width and height. |
| pointer | Moves to x, y. Set `click=true` for a left click. After 2.6 seconds of inactivity the cursor fades over 350 ms. |
| scroll | Sends 1–100 wheel steps at x, y. Positive steps scroll up and negative steps scroll down. |
| drag | Drags from x, y to to_x, to_y on the starting control. Optional steps range from 1 to 100, default 16, about 10 ms each. |
| type_text | Posts Unicode text at x, y via WM_CHAR, up to 1,024 UTF-16 units. It does not focus or clear the control. |
| key | Posts one named key at x, y. Supports enter, tab, escape, backspace, space, delete, home, end, left, right, up, down, pageup and pagedown. |

Use only in trusted sessions. Window titles, screenshots and UI trees can contain private data. Covered windows can still receive input. Minimized windows are unsupported. Games, elevated apps and custom or GPU-rendered controls may ignore messages or return incomplete trees or blank images. Capture never falls back to the desktop. An unresponsive app can delay synchronous capture or inspection.

## Binding indicator and input protection

A click-through blue border fades inward. A badge shows the agent ID for named agents. Very small windows show just the border. The overlay follows the window and hides when it is minimized. It marks a binding, even during idle periods, and is excluded from client screenshots. Bindings end on release, window destruction or server exit.

Keyboard input belongs to the foreground window. Mouse input follows capture first, then the window beneath the pointer. Child controls count toward their top-level window. Hovering alone does not pause automation. A key, mouse button or wheel event in the bound window pauses input while held and for about 350 ms afterward. Esc in another window does not pause this one. A blocked action returns an error without automatic replay. Status, inspection and preview requests remain available. Check for partial completion before retrying.

Raw Input notifications identify the device type and relevant window. The service retains the last relevant input time in memory and uses GetAsyncKeyState for held keys. It does not log typed content. Rapid window changes and unusual capture modes may affect detection.

## Cursor image

Use a transparent PNG at `bin/cursor.png`, 1–256 pixels per dimension. The hotspot defaults to the top-left corner. The supplied `cursor.ini` sets both offsets to 65 pixels. Adjust the offset for a replacement image. The runtime has a built-in blue arrow fallback. Keep both original assets available for deployment checks and the multi-window test.

## Project layout

| Path | Responsibility |
| --- | --- |
| `src/main.cpp` | MCP tools, request dispatch, worker queues and pointer rendering |
| `src/session.hpp` | Binding, input protection, frame and cursor animation |
| `src/input.hpp`, `src/inspect.hpp` | Window messages, status, screenshots and UI Automation |
| `bin/` | Registered executable, PNG and hotspot configuration |
| `skills/`, `priority.md` | Skill and global instruction templates. Reinstall after editing. |
| `tests/` | Native and MCP integration tests and Python requirements |
| `third_party/` | nlohmann/json headers and licenses |
| `build/` | Disposable local build and test output |

## Build and test

Use a modern MinGW-w64 toolchain with UI Automation and WRL headers. Run commands from the project root.

**Quick build.** Run `.\build.cmd test` to compile `build/candidate.exe` and copy cursor assets. This command only builds. After testing, stop any server using the installed executable and run `.\build.cmd` to update `bin/MultiCodexCursor.exe`. The script looks for CLion's MinGW under Program Files on drive D, then uses g++ on PATH.

**Full regression suite.** Use an interactive Windows desktop, Python 3.13, CMake 3.20 or newer, Ninja and MinGW-w64 on PATH. Python is needed only when testing.

```powershell
python -m venv .venv
$py = (Resolve-Path .\.venv\Scripts\python.exe).Path
& $py -m pip install -r tests/requirements.txt
cmake -S . -B build/check -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "-DPython3_EXECUTABLE=$py"
cmake --build build/check --parallel 3
ctest --test-dir build/check --output-on-failure
```

The suite tests `build/check/bin/Release/MultiCodexCursor.exe` without replacing the installed server. It covers rendering, input routing, all ten tools and concurrent operation in three temporary windows. See `build/check/preview.png` for the frame preview. Test individual third-party applications separately.

To test the installed binary directly, omit the optional executable path.

```powershell
& $py -B tests/test_mcp.py
& $py -B tests/test_multi.py
```

Inspired by [AragornDaoZhen/Multi-Mouse](https://github.com/AragornDaoZhen/Multi-Mouse). See [LICENSE](LICENSE) and the bundled nlohmann/json 3.11.3 licenses.

## Troubleshooting and removal

- If tools lack `agent_id`, check the executable path with `codex mcp get multi-codex-cursor --json`. Restart Codex if the installed and connected versions differ.
- If installation fails, inspect the error and backup path. Retry after fixing the issue or restore the affected entries from the first backup. The installer does not roll back automatically.
- To uninstall, run `codex mcp remove multi-codex-cursor`, remove the installed skill folder and delete only the block between `<!-- multi-codex-cursor:begin -->` and `<!-- multi-codex-cursor:end -->` in the reported instructions file. Restore any previous same-named configuration from backup and restart Codex.
