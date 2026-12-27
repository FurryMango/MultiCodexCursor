# MultiCodexCursor 2.0.0-mirror.2

[简体中文](README.md) · **English** · [Download the v1.4.0 setup ZIP](https://github.com/FurryMango/MultiCodexCursor/releases/download/v1.4.0/MultiCodexCursor-1.4.0-Setup.zip)

**This source tree contains the 2.0 development build.** The release link above still points to the published 1.4.0 ZIP. Use the installer and executables from this checkout for the following features.

- **Ctrl + Shift + Alt + C** opens the authenticated loopback dashboard. **Ctrl + Shift + Alt + X** pauses all agents. The dashboard starts with the installer or MCP server and tracks supported Codex Desktop appearance settings, falling back to the system theme.
- Manage independent agents, inspect receipts and P95 latency, pause, resume or release windows. Set per-app permissions, masking rectangles and per-agent limits. Recent operation metadata stays in LocalAppData. Confirmed deliveries and uncertain outcomes remain distinct.
- Use smart_action with unique selectors and expected values, watch_window with next_event / get_changes / stop_watch, or visual_state for a small local nearest-neighbor icon model and horizontal progress estimates. Use start_recording only with consent. Click recordings never collect keystrokes. Preview parameterized workflows before running. Only guarded, paused checkpoints are resumable.
- create_desktop starts a private Windows desktop on a fresh agent. desktop_launch supports fixture, chrome, edge and explicitly enrolled executables. Check related dialogs if a window is disabled. This desktop shares the current account, files and clipboard. Closing the job or disconnecting the server can discard unsaved work.
- On a private desktop bind with `mirror="window"` and `slot=0` (left) or `slot=1` (right). The viewer starts at one physical pixel per source client pixel when room permits. Click its percentage to cycle through 100%, 75% and 50%. Use `set_mirror` for hidden, preview, window or pip mode, optional topmost and click-through. `mirror_status` reports capture rate, renderer, takeover and input counters. The dashboard shows a read-only, masked live preview. Private Chrome and Edge use fresh temporary profiles with `--guest --disable-sync`. Set `keep_profile=true` only for an explicitly requested diagnostic.
- Capture, pointer redraws, private input and privacy checks run independently. The renderer consumes D3D11 keyed shared textures from cropped WGC frames or a GDI-compatible DXGI surface. A reused CPU bitmap handles incompatible drivers and click-through windows. Capture rate, changing frames and presentations have separate counters. The paired loopback benchmark is in `tests/mirror_bench.py`.
- Click **接管** in the native viewer and wait for **你在操作**. Only the selected agent stops. Click a control to forward pointer events, basic text and navigation keys. Use **交还 AI** or Esc in the focused mirror to hand back. Losing focus pauses the agent. Reobserve the target before continuing. No system input injection or desktop switching. Apps can ignore posted messages, and secure controls, raw input, IME composition and global shortcuts are outside this mode.
- Load the extension folder manually. Register the resulting ID with install-browser.ps1 -Browser Edge -ExtensionId ID (or Chrome). Pair one ordinary page at a time, switch it to the background, then use browser_tabs and browser_action. Navigation revokes access.
- The update.ps1 commands Check, Stage, Apply, Rollback and Profiles support stable/preview releases, required trusted SHA-256 values and optional pinned detached CMS signatures. Stop clients and exit the dashboard before replacing the runtime. See the [full control center guide in Chinese](docs/control-center.md).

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

## Fast controls in 1.3

Installation adds two roles in ~/.codex/agents. For authorized delegation prefer mcc_astra (GPT-6.3 Astra Low). Select mcc_terra (GPT-6.1 Terra Low) on explicit request. Reuse its agent_id until completion. MCP leaves the parent model unchanged. Restart Codex to refresh existing processes and tool definitions.

Call execute_plan on an existing binding. Choose steps or a. Both forms use full preflight, the same 64-step and three-level limits, intervention guards, cancellation, deadlines and request deduplication. Coordinates must be inside the client area.

```json
{"agent_id":"game","request_id":"move-01","response":"minimal","a":[["k","left",250,300],["w",{"condition":"image_stable","adaptive":true}],["f"]]}
```

- c/d/r/m take x,y for click, double click, right click or move. g takes x,y,to_x,to_y. k/t/s take a single key, text or scroll count followed by x,y. w takes a condition, delay takes milliseconds, if takes a condition and two branch arrays, and f is a final screenshot.
- get_ui_tree(compact=true) returns enabled control rows. Pass the same state_id with ["ref",id] for Invoke-capable elements. Identity changes abort execution. minimal retains evidence, compact adds actions, debug returns full logs. Inspect stopped_at and operation_may_be_partial on errors. Never replay blindly.
- inspect_frame with include_image=true and auto_delta=true tracks delivered images. Apply origin and client_per_pixel, replacing the image on reset. Omit since. Refresh occurs every 30 observations or at 75% bounding area. Use backend=wgc and watch=true to prepare a fixed region on idle lane ticks. watch=false stops preparation and unbinding clears caches. OCR retains up to eight results keyed by masked pixels, geometry and language. adaptive=true estimates stability from observed intervals. Verify important outcomes explicitly.
- performance reports per-lane traffic, samples, hits and timing. Measure end-to-end latency on the client. Idle perception adds load. Prefer wait_for for static tasks.

## Strict background mode (1.4.0)

[Eight-app Windows compatibility results and test conditions (Chinese)](docs/background-compatibility.md)

This development build exposes 57 tools. Bind each agent separately with `background_policy="strict"`, then call `probe_capabilities`. Older clients default to `compatible`. Strict mode rejects pseudo-focus, launching apps and unverified keyboard or pointer routes on custom windows. Applications can still activate themselves. A monitored takeover pauses the binding without reclaiming focus.

- Native Edit and push buttons use WM_SETTEXT and parent commands. Pass both expected_value and value to set_value. Unrelated changes can be tolerated only when control identity, parent, attributes and geometry still match. Expired snapshots remain invalid.
- Chromium, Electron and CloudMusic use matching renderer MSAA and UIA controls. Repeat read-only discovery if the tree is still loading. Missing renderer support never triggers a fallback click in strict mode.
- Qt and Weixin require a verified editable field. Optional `visual_search=true` looks for the Weixin search hint. A visual hint does not prove focus or permission to type. QQ retains its dedicated provider.
- Inspect transaction.dispatched, effect_verified and foreground_changed. Batch verification applies to the latest dispatch. Consult step records for individual results. Invoking a send button does not confirm delivery. Inspect uncertain effects before any further operation.

## Background chat (1.3.2-dev and later)

Bind first. Each chat_control request performs one action with the same agent_id and a fresh request_id.

1. search takes query. A different existing search blocks the operation.
2. switch takes query, the exact unique result_name and the visible conversation title in title.
3. draft takes title and single-line text. Require an empty editor unless explicitly authorized to replace an exact QQ expected_draft. Verify before sending.
4. send requires explicit authorization, title, matching text and confirm=true. A single invocation and a cleared editor do not prove delivery. Check the newest outgoing message. Never retry an uncertain send.

For other apps map search_selector, result_selector, header_selector, editor_selector and send_selector using exact UIA name or automation_id. The title needs a readable Name, fields need ValuePattern and buttons need Invoke. Some applications activate themselves. Foreground changes interrupt subsequent actions. Separate lanes operate on distinct bound windows.

## Background QQ drafts (1.3.1-dev and later)

Use type_text with qq_chat set to the exact visible title and x/y inside the already focused empty QQ editor. Verify the conversation independently, especially for duplicate display names. This path matches UIA and MSAA targets, writes one line, and checks the draft without touching the clipboard. Success returns verified=true and sent=false. Inspect the draft after any error before retrying. The v1.3.0 ZIP predates this feature.

## Background input compatibility

Set input_mode on bind. The default background retains window messages. accessibility requires UIA for input. A single left click with element_id and state_id or a plan click with a selector prefers Invoke in auto and accessibility. Auto uses background for other input unless an explicit mode was stored with remember_mode=true for the executable path and window class. Store background to revert. Up to 64 preferences live in server memory.

pseudo_focus posts WM_SETFOCUS to a control and attempts a matching WM_KILLFOCUS unless real focus intervenes. Concurrent pulses for one process are rejected. QQ, WeChat, Chrome, Edge and Chrome_WidgetWin hosts use notifications for keyboard and text only. Use atomic clicks or drag. No input queue attachment or global mouse injection. Applications may ignore notifications or activate themselves. Non-default routes monitor target foreground changes and pause on takeover. Same-process owned file dialogs also trigger the monitor. It stops subsequent input and cannot undo an activation. Inspect status.input for the profile, effective method, scoped GUI handles, pulses, failure and foreground_alert. Test a harmless control and verify the result. Do not replay uncertain actions.

## Local visual decisions

The v1.4.0 setup ZIP includes 31 tools. After installation, verify that a new session lists `run_policy`. Calibrate client coordinates and colors with inspect_frame. This read-only example waits for blue.

```json
{
  "agent_id": "main", "request_id": "watch-01", "max_actions": 0,
  "region": {"x": 10, "y": 10, "width": 50, "height": 20},
  "points": [{"x": 20, "y": 15}], "actions": [],
  "examples": [{"rgb": [42, 121, 228], "action": 0}],
  "tolerance": 5, "timeout_ms": 3000
}
```

- One binding per request. WGC receives frames continuously during the loop. Each round rejects UIA password points. Two shared FIFO workers classify flattened RGB vectors from 1–64 points against up to 1024 labeled examples. The local nearest-neighbor classifier uses maximum channel distance. Outliers and ties between different actions abstain. Tolerance defaults to 0 and caps at 32. A second reading must agree and may use a cached static frame. Visual agreement alone cannot prove an operation succeeded.
- Action 0 finishes. Actions 1–16 index key, click or scroll entries with x and y. Optional after matches the posted count. The same consecutive example cannot fire again. Optional initial runs before classification. Verify the starting state first. max_actions includes initial and caps at 64. For observation use 0 with an empty action list.
- Sampling backs off from min_interval_ms (12) to max_interval_ms (160) on unchanged samples. WGC controls the source rate. Optional settle_ms skips a known animation lead-in after each input. timeout_ms defaults to 10000 and caps at 60000. Intervention, cancellation, pause, popups, title changes or timeouts abort the loop. Inspect posted, events (zero-based example), frames, backoffs and operation_may_be_partial. Reobserve before any further action. Never replay a failed request.

## Local execution and frame analysis

The three tools below run locally without another model or API key. One agent owns one window at a time. Requests run sequentially for that agent and concurrently across agents. A server supports up to 16 active agents and 64 queued requests per agent.

| Tool | Purpose |
| --- | --- |
| `execute_plan` | Run a bounded sequence in the current window, with conditions, branches, retries for observations and post-action verification. Stop on error. |
| `inspect_frame` | Compare regions, sample RGB values, match templates or run Windows OCR locally. Returns JSON and an optional PNG of the changed area. |
| `performance` | Read per-agent timings for queued work, requests, dispatch, capture, masking, encoding, UIA, waits, comparisons and OCR. Includes session, cache and plan counters. Timings can overlap. Only used stages appear. Network, model and external client times are outside this measurement. |

### Run an action plan

Bind and inspect the intended target first. This example shows arguments for `execute_plan`. Replace the sample IDs with the actual control IDs. Confirm the actions are authorized and supply a new request_id.

```json
{
  "agent_id": "main",
  "request_id": "check-001",
  "speed": "fast",
  "timeout_ms": 8000,
  "steps": [
    {
      "action": "if",
      "condition": {"condition": "element_exists", "automation_id": "expandDetails"},
      "then": [
        {
          "action": "activate",
          "selector": {"automation_id": "expandDetails"},
          "verify": {"condition": "element_exists", "automation_id": "details", "timeout_ms": 2000}
        }
      ],
      "else": [{"action": "stop"}]
    },
    {
      "action": "wait_for",
      "condition": {"condition": "image_stable", "stable_ms": 200, "timeout_ms": 1200},
      "retries": 1
    },
    {"action": "screenshot", "max_width": 800}
  ]
}
```

- Each plan allows 64 steps including all branches, up to three nested `if` levels and a 30 second default deadline (60 seconds maximum). Synchronous system calls can delay interruption. Pass a fresh `state_id` to check the initial layout. For canvases, use `image_equals` in a step's `require` with a matching region, a frame ID in baseline and a short timeout.
- Choose x/y or a unique selector for `click`, `double_click`, `move`, `hover`, `scroll`, `drag`, `key` and `type_text`. Plans accept individual non-modifier keys. Use a selector for `invoke_element`, `set_value` and `activate`. The last action operates a control. It prefers UIA Invoke if supported, otherwise clicks the revalidated control center. A failed invocation never triggers a second attempt. Incomplete or ambiguous selector results stop the plan. Adjust max_nodes if necessary.
- `if` and `wait_for` take a nested condition object. An `if` checks once by default. Set timeout_ms to wait longer. Use the same condition format in `require` before an action and `verify` after it. Up to three additional retries can repeat a precondition, branch check or wait. Input and postconditions are never replayed. Change verification takes its baseline before input. Verify expected title transitions with title_changed or title_contains.
- Other steps include `delay` (duration_ms from 1 to 5000), `stop`, `inspect_frame` and a final top-level `screenshot`. Plans cannot launch apps, bind another target, execute arbitrary code or record audio.
- User intervention, invalid bindings, unexpected title changes and related popups stop subsequent input. Owned windows and recognizable menus are checked. In-app dialogs can still require explicit conditions. Check isError, error, stopped_at and the step results. Inspect partial effects before continuing. Cancellation notifications target the corresponding MCP request.
- Set speed on `bind` or override it on pointer, scroll, drag and execute_plan. The default is `smooth`. Choose `fast` for shorter animation or `instant` for immediate movement. The indicator renders independently and clicks no longer wait a fixed 225 ms. Speed also controls drag and multi-click spacing. Fast visual updates may coalesce and applications can drop rapid inputs.

### Capture, recognition and waits

- Each binding opens its own WGC stream on demand. The D3D11 device, frame pool and staging texture are reused. The latest frame is retained. Static windows may produce no new frames. Check sequence, cached and frame_age_ms. Unbinding releases the stream, templates and visual baseline. Idle checks also close streams for paused, hidden or minimized windows. Only requested results are returned to the caller.
- Give `inspect_frame` a region in original client pixels. Pass the last frame_id as since on the next call with the same region. Set include_image=true to get the bounding rectangle of changed 16-pixel tiles as a PNG. No PNG is returned for an unchanged frame. An expired baseline or a different region produces reset=true and a full region. Send up to 256 x/y points for rgb triples in input order.
- save_template=true stores the selected region at native scale, up to 512×512. The last four templates belong to this binding. Specify template_id and a per-channel RGB tolerance from 0 to 64 to search. Narrow the region if the comparison limit is exceeded. Set ocr=true and optionally provide an installed Windows OCR language such as en-US or zh-Hans-CN. Text and line boxes use client coordinates. Recognition, color and DPI changes can all affect accuracy.
- New conditions include `title_contains`, `text_contains`, `popup_appears`, `image_equals`, `template_present`, `ocr_contains`, `motion`, `image_stable` and `animation_finished`. The motion test counts min_changes visual changes (default 2). animation_finished requires motion followed by stability. This visual signal alone cannot confirm application success. Avoid clocks, ads and blinking carets in the selected region.
- WinEvent hooks, UIA subscriptions and frame notifications wake waits, with polling as a fallback. Check event_wakes, checks and uia_subscribed. Visual waits and recognition mask UIA password fields. Custom interfaces can still expose sensitive information.

## What's new in 0.9.0

The original ten tool names remain available. Use `tools/list` for schemas and pass a stable agent ID on every call. All input coordinates use original client pixels.

| New tools | Usage |
| --- | --- |
| `list_apps`, `launch_app` | Search AppsFolder by query. Pass the returned app_id or absolute EXE path as app. Counts and timestamps cover requests from this server only. Null running status means no matching visible window. Apps may activate themselves. |
| `window_action` | inspect, restore, minimize, maximize, move, resize or close. Maximize fits the work area without requesting focus. Close requires confirm=true. Rebind if size changes invalidate the target. |
| `get_related_windows` | Discover same-process owned dialogs and menus. Bind explicitly and keep the original handle and PID to return. |
| `get_window_state` | Get focus, selected content, document text, UIA tree, status and PNG together. Use include_text, include_ui_tree, include_screenshot and include_related to control output. Observations are sequential. |
| `find_element`, `get_text` | Filter by name, contains, automation_id, control_type or control_type_id. Page with offset and limit within max_nodes (150 by default, up to 500). Use selection_only to read selected text. |
| `invoke_element`, `perform_secondary_action` | Request invoke, toggle, expand, collapse, select, add_to_selection, remove_from_selection or scroll_into_view where supported. |
| `set_value` | Replace writable values via UIA ValuePattern. Element operations require the latest state_id and element_id. |
| `wait_for` | Wait for element_exists, element_disappears, window_appears, window_closed, title_changed, text_changed, image_changed or ui_stable. Default 5 seconds, maximum 60 seconds. Individual OS calls may take longer. |
| `pause`, `resume` | Persistently pause or resume a binding. all=true controls running instances of this version in the desktop session. Tray menus also support pause, resume and release. Posted input cannot be recalled. |
| `list_agents` | List local bindings, working set, cumulative CPU time and visible bindings from other servers using the same executable. |
| `capture_audio` | Only with user consent, pass confirm=true and duration_ms from 100 to 10000. Returns a WAV of playback for the bound process tree, which may include other tabs. No microphone or desktop-wide fallback. |

**Validation.** Use the most recent state_id to check the layout. Element IDs expire with that observation. An optional request_id rejects duplicate mutations within the last 128 keys in the live agent lane. Add `"verify":{"condition":"element_exists","name":"Done"}` and check verification.matched. Inspect the UI after ambiguous outcomes. Canvas-only changes may escape layout checks.

**Capture.** Choose auto, wgc or print as backend. Auto tries Windows Graphics Capture and falls back to PrintWindow on failure or a uniform image. Set region using x, y, width and height, and use max_width for proportional scaling. With metadata=true convert image coordinates to input pixels by multiplying by client_per_pixel and adding origin. Default masking covers password fields identified by UIA. Screenshots may still contain sensitive information.

**Virtual desktops.** When DWM cloaks a window, `status`, `get_ui_tree` and capture metadata report `cloaked=true` and `frame_may_be_stale=true`. Plain screenshots keep the PNG first and append a warning. Pixel waits refuse to verify cloaked frames and `run_policy` blocks actions while cloaked. Visible windows can also stall.

Read `get_ui_tree(include_text=true)`. When `document_available=true`, pass `document_id` as the `baseline` for `wait_for` with `document_changed`, or search for `contains` with `document_contains`. Both conditions also support `verify`. Read `document_text` again to confirm the latest sender, message and draft. Old messages can match too. This checks the first readable non-password UIA Document up to 32768 UTF-16 code units. Providers can pause or omit content. Stop input on ambiguous results. No desktop switch or activation is needed.

If the UIA document also appears frozen and scrolling is appropriate, call `invoke_element` on the Document using the latest `state_id`. Set `action=scroll_text_into_view` and pass `contains` for the last case-sensitive match, or use `action=scroll_document_end` for the final character, which might be in a sidebar. Both request scrolling without invoking a button or moving the caret. Read the tree again. Accepted scroll requests do not establish freshness.

**Background input.** Bind accepts task, six-digit RGB color and tray. Pointer actions include preview, move, hover, click, double_click, down and up with left, right or middle buttons and click_count 1–5. An idle down automatically releases after five seconds. Drag accepts a path of waypoints and scroll supports axis=horizontal. Keys include letters, digits, F1–F12 and named keys. Native Edit controls support Ctrl+A/Z/C/X/V with an agent-private buffer. Other chords require a matching enabled native menu accelerator. Unsupported chords fail without global input injection. Target applications can still take focus or ignore input.

## Original tools and compatible arguments

Find the target with `windows`, bind it, check `status.valid` and inspect a screenshot or UI tree. Coordinates are pixels from the top-left of the client area. Rebind after resizing. Verify outcomes before retrying because `posted` only confirms that Windows accepted a message for delivery.

| Tool | Arguments and behavior |
| --- | --- |
| windows | Lists visible window titles, handles, process IDs and client sizes. |
| bind | Accepts `hwnd` and `pid`. Set both to zero to unbind. |
| status | Reports version, process, binding, validity, size, foreground state, agent ID, pause state and cursor and indicator visibility. |
| screenshot | Captures the client area via WGC or PrintWindow as a PNG, up to 24 million pixels and 16 MiB encoded. |
| get_ui_tree | Reads Windows UI Automation controls, 150 nodes by default, up to 500 nodes and depth 10, with the root at depth 0. Each rect contains x, y, width and height. |
| pointer | Moves to x, y. Set `click=true` for a left click. After 2.6 seconds of inactivity the cursor fades over 350 ms. |
| scroll | Sends 1–100 wheel steps at x, y. Positive steps scroll up and negative steps scroll down. |
| drag | Drags from x, y to to_x, to_y on the starting control. Optional steps range from 1 to 100, default 16, about 10 ms each in smooth mode. |
| type_text | Posts Unicode text at x, y via WM_CHAR, up to 1,024 UTF-16 units. It does not focus or clear the control. |
| key | Posts one named key at x, y. Supports enter, tab, escape, backspace, space, delete, home, end, left, right, up, down, pageup and pagedown. |

Use only in trusted sessions. Window titles, screenshots and UI trees can contain private data. Covered windows can still receive input. Restore minimized windows before sending input. Games, elevated apps and custom or GPU-rendered controls may ignore messages or return incomplete trees or blank images. Capture never falls back to the desktop. An unresponsive app can delay synchronous capture or inspection.

## Binding indicator and input protection

A click-through blue border fades inward. A badge shows the agent ID for named agents. Very small windows show just the border. The overlay follows the window and hides when it is minimized. It marks a binding, even during idle periods, and is excluded from client screenshots. Bindings end on release, window destruction or server exit.

Keyboard input belongs to the foreground window. Mouse input follows capture first, then the window beneath the pointer. Child controls count toward their top-level window. Hovering alone does not pause automation. A key, mouse button or wheel event in the bound window pauses input while held and for about 350 ms afterward. Esc in another window does not pause this one. A blocked action returns an error without automatic replay. Status, inspection and preview requests remain available. Check for partial completion before retrying.

Raw Input notifications identify the device type and relevant window. The service retains the last relevant input time and an intervention counter in memory and uses GetAsyncKeyState for held keys. It does not log typed content. Rapid window changes and unusual capture modes may affect detection.

## Cursor image

Use a transparent PNG at `bin/cursor.png`, 1–256 pixels per dimension. The hotspot defaults to the top-left corner. The supplied `cursor.ini` sets both offsets to 65 pixels. Adjust the offset for a replacement image. The runtime has a built-in blue arrow fallback. Keep both original assets available for deployment checks and the multi-window test.

## Project layout

| Path | Responsibility |
| --- | --- |
| `src/main.cpp` | MCP tools, request dispatch, worker queues and pointer rendering |
| `src/accessibility.hpp`, `src/state.hpp` | UIA patterns, snapshots and duplicate detection |
| `src/plan.hpp`, `src/wait.hpp`, `src/events.hpp` | Execution plans, conditions and subscriptions |
| `src/vision.hpp`, `src/ocr.hpp`, `src/runtime.hpp` | Image analysis, OCR, per-agent state and timing |
| `src/windows.hpp`, `src/tools.hpp` | Application and window management, MCP schemas |
| `src/wgc.hpp`, `src/audio.hpp`, `src/pointer.hpp` | Capture, process audio, pointer actions and chords |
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
$env:MCC_TEST_OCR = "1"   # Optional. Requires the en-US Windows OCR pack.
ctest --test-dir build/check --output-on-failure
```

The suite tests `build/check/bin/Release/MultiCodexCursor.exe` without replacing the installed server. It covers rendering, input routing, worker lifetimes, advanced tools and concurrent operation in three temporary windows. See `build/check/preview.png` for the frame preview. Test individual third-party applications separately.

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
