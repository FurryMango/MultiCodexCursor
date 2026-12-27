# MultiCodexCursor 2.0.0-mirror.2

**简体中文** · [English](README.en.md) · [下载 v1.4.0 一键部署包](https://github.com/FurryMango/MultiCodexCursor/releases/download/v1.4.0/MultiCodexCursor-1.4.0-Setup.zip)

Windows x64 的后台窗口操作服务，使用 C++17、Win32、GDI+ 和 MCP stdio。让 Codex 在指定窗口中点击、拖动、输入、读取控件并验证结果，同时尽量让你继续使用真实鼠标。不同代理可以并行操作不同窗口。

![透明光标与蓝色光晕](bin/cursor.png)

## 本地控制面板与独立桌面

本目录为 2.0 开发版，顶部链接仍指向已发布的 v1.4.0。要使用新功能，请使用当前源码目录内的部署脚本和程序。

- **Ctrl + Shift + Alt + C** 打开本机浏览器面板。默认跟随 Codex 外观。可查看实时代理、窗口和最近操作，按代理暂停、恢复、解绑，调整速度、颜色、权限和截图遮挡。
- **Ctrl + Shift + Alt + X** 紧急暂停所有代理。面板跟随安装或 MCP 启动，仅监听本机。关闭页面后快捷键仍有效。
- 新增按应用版本学习输入方式、事件订阅、操作回执、工作流录制与恢复、浏览器标签授权、局部视觉状态识别和独立 Windows Desktop。独立桌面仍共享账户和文件权限。浏览器扩展需单独加载和授权。
- **实时镜像**。给独立 Desktop 上的绑定指定 `mirror="window"`，用 `slot=0` 和 `slot=1` 左右排列。显示区默认按源窗口客户区 1∶1 映射。点顶部百分比切换 100%、75% 和 50%，空间不足时等比缩小。面板也支持只预览、画中画、置顶、鼠标穿透和隐藏。画面来自绑定窗口的客户区。浏览器默认请求访客模式并禁用同步，使用独立临时配置。
- **镜像性能**。独立采集、隐私检查、键鼠处理和光标绘制。支持 WGC 客户区 GPU 裁剪、PrintWindow 到 DXGI 表面、D3D11 共享纹理和 CPU 回退。面板中的 FPS 指窗口采集速率。复测方法见 [性能与测量](docs/control-center.md#性能与测量)。
- **用户接管**。在原生镜像点“接管”，等显示“你在操作”再点目标控件。仅当前代理暂停。在镜像中点“交还 AI”或按 Esc 交回。切到其他窗口会停止转发并暂停，恢复后代理需重新观察。详见 [操作、键盘支持范围和复测步骤](docs/control-center.md#实时镜像与接管)。
- 参阅 [控制面板、完整新增工具和更新回滚说明](docs/control-center.md)。诊断命令为 <code>bin\MCCPanel.exe --status</code>。

## 快速部署

1. 把项目解压到准备长期保留的目录，确保已安装 Codex CLI，终端可运行 `codex mcp --help`。使用附带的 EXE 无需 Python 或编译器。
2. 检查 [部署脚本](install.ps1) 后双击 **register.cmd**。看到 `Verified`、`Skill`、`Instructions` 三行，表示磁盘文件和配置已通过校验。
3. 完全退出并重新打开 Codex，再新建对话。旧会话可能仍在使用旧进程或旧工具定义。项目改名或移动后，在新目录重跑第二、三步。

### 复制给 AI 的一键部署提示词

把下方文字发给已经打开项目根目录、能运行 Windows 命令的 AI。也可以在开头给出项目绝对路径。

```text
请直接在当前 Windows 用户下部署 MultiCodexCursor。以包含 install.ps1、register.cmd 和 src/main.cpp 的项目目录为准，读取 README 和部署脚本，检查 Codex CLI 与 bin 下的可执行文件、cursor.png 和 cursor.ini。若仅缺少 EXE，先用 build.cmd 编译并检查退出码。不要下载来源不明的程序。
在项目根目录运行 .\register.cmd --quiet，安装 multi-codex-cursor MCP、全局 Skill 和主代理及子代理的桌面操作优先规则。保留无关配置，避免重复注册。不要停止正在运行的 Codex。
运行 powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\install.ps1 -CheckOnly，并用 codex mcp get multi-codex-cursor --json 核对启用状态和实际路径。报告版本、工具数、agent_id 检测结果、配置位置和备份目录。
若当前会话能看到支持 agent_id 的工具，用 main 调用 status 核对已连接版本。若仍是旧会话，明确说明需要重启。不要为验证安装而操作我的实际应用或发消息。
```

### 手动安装与只读复查

在项目根目录打开 PowerShell。

```powershell
.\register.cmd --quiet
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\install.ps1 -CheckOnly
codex mcp get multi-codex-cursor --json
```

`-CheckOnly` 单独运行时不注册或改写配置。它直接启动项目 EXE，执行 MCP 初始化、列出工具并查询未绑定的测试 ID，再核对 CLI 注册和安装文件。它无法代替新对话的实际调用。

| 部署项 | 默认位置和作用 |
| --- | --- |
| MCP | 通过 Codex CLI 把本项目的 `bin\MultiCodexCursor.exe` 注册到当前用户，更新同名服务 |
| [Skill](skills/multi-codex-cursor/SKILL.md) | 复制到 `%USERPROFILE%\.codex\skills\multi-codex-cursor`，包括 `agents/openai.yaml` |
| [优先规则](priority.md) | 在全局 `AGENTS.md` 中维护带标记的段落。已有非空 `AGENTS.override.md` 时写入该文件 |
| 备份 | 修改前保存现有配置、指令和同名 Skill 到 `%USERPROFILE%\.codex\backups\multi-codex-cursor\时间戳`，请勿公开备份 |

若设置了 `CODEX_HOME`，上述配置目录使用该值。重复部署会更新同名服务、技能文件和标记段。其他服务不受影响。双击 EXE 不会出现设置窗口。

## 给新对话的测试提示词

> 请先检查 multi-codex-cursor 的 status，使用 agent_id 为 main。告诉我版本、当前绑定和光标状态，不操作任何窗口。

> 使用 $multi-codex-cursor 观察我指定的两个测试窗口。请分配两个子代理，分别使用 worker_a 和 worker_b。各自在窗口中央预览鼠标，不点击、不输入。验证后分别解绑并汇报。

全局指令让桌面任务优先使用本服务。用户指定的工具、更高优先级指令及工具可用性仍会影响选择。服务提供多个操作通道，实际子代理的创建由宿主负责。

## 多窗口操作

每次调用携带同一个 `agent_id`。主代理用 `main`，子代理各自使用唯一 ID。允许 1 到 32 位 ASCII 字母、数字、下划线和连字符。省略时使用 `default`。每个服务最多同时保留 16 个代理，同一代理的请求依次处理，不同代理可并行。ID 只用于路由，不提供用户权限隔离。

同一顶层窗口只允许一个代理绑定。重新绑定会先释放本代理的旧绑定，目标被占用时新绑定会失败。任务结束后由每个代理自行解绑。下表中的句柄和 PID 仅作示例，请根据当前窗口列表替换。

| 调用 | 参数示例 |
| --- | --- |
| windows | `{"agent_id":"worker_a"}` |
| bind | `{"agent_id":"worker_a","hwnd":12345,"pid":6789}` |
| status / screenshot | `{"agent_id":"worker_a"}` |
| pointer | `{"agent_id":"worker_a","x":100,"y":80,"click":false}` |
| bind 解绑 | `{"agent_id":"worker_a","hwnd":0,"pid":0}` |

## 1.3 高速操作

安装时在 ~/.codex/agents 部署两个桌面代理。获准委派时优先用 mcc_astra（GPT-6.3 Astra Low），指定时可用 mcc_terra（GPT-6.1 Terra Low），每个窗口固定一个 agent_id，复用至任务结束。MCP 不改变主模型。已启动的进程和工具定义可能需要重启 Codex 才会刷新。

对已绑定窗口调用 execute_plan。steps 和 a 二选一。短指令会先展开并校验整个计划，最多 64 步、3 层分支，保留原有暂停、取消、超时及去重保护。以下示例要求目标坐标在客户区内。

```json
{"agent_id":"game","request_id":"move-01","response":"minimal","a":[["k","left",250,300],["w",{"condition":"image_stable","adaptive":true}],["f"]]}
```

- c/d/r/m 接 x,y，分别为单击、双击、右击、移动。g 接 x,y,to_x,to_y。k/t/s 接单键、文字或滚动步数，再接 x,y。w 接条件对象，delay 接毫秒，if 接条件、真分支和假分支数组，f 仅可用于末尾截图。
- get_ui_tree(compact=true) 返回可用控件行。传入同一 state_id，使用 ["ref",编号] 调用支持 Invoke 的控件。身份变化时中止。minimal 保留验证证据，compact 增加动作名，debug 返回完整日志。失败时检查 stopped_at 和 operation_may_be_partial，勿自动重放。
- inspect_frame 使用 include_image=true 和 auto_delta=true 自动跟踪已返回的图像。按 origin 与 client_per_pixel 拼接，reset 时替换整图。不要同时传 since。每 30 次或变化范围覆盖至少 75% 时刷新。固定区域可加 backend=wgc、watch=true 在通道空闲时预处理。watch=false 停止预处理，解绑清除缓存。OCR 按遮罩后的区域像素、位置和语言复用最近 8 条结果。adaptive=true 用观测间隔估计稳定期，重要操作另加明确后置条件。
- performance 记录每个通道的字节、采样、命中和时间。端到端耗时应在客户端另计。后台视觉处理仍有开销，静态场景优先用 wait_for。

## 严格后台模式（1.4.0）

[查看八款 Windows 应用的实测结果与复测条件](docs/background-compatibility.md)

本开发版有 57 个工具。绑定时指定 `background_policy="strict"`，再调用 `probe_capabilities`。各代理各自绑定，旧客户端省略时沿用 `compatible`。严格模式拒绝主动伪焦点、启动程序、未验证的自绘窗口按键与坐标点击。应用仍可能自行激活，监控发现目标进入前台就暂停，不抢回焦点。

- Win32 编辑框使用 WM_SETTEXT，标准按钮用父窗口命令。严格模式下 set_value 同时传入 expected_value 和 value。其他区域变化后，必须能重新确认原控件、原父级、可见属性和位置，过期的 state_id 仍会拒绝。
- Chromium、Electron 和网易云音乐使用渲染器 MSAA 和 UIA 双重核对。首次探测控件树可能尚未加载，可稍后再做只读探测。若没有可见渲染器，不自动退回高风险输入。
- Qt 和微信仅对可确认的可编辑节点写入。微信可用 `visual_search=true` 识别左上角搜索提示。search_hint 只是定位线索，不能证明焦点或允许打字。QQ 保留专用通道。
- 检查 transaction 的 dispatched、effect_verified 和 foreground_changed。批处理反映最近一次投递的验证状态，逐步结果以步骤日志为准。发送控件调用不证明送达。遇到异常先重新观察，不自动重试。

## 后台聊天（1.3.2-dev 起）

chat_control 每次执行一个动作。先绑定窗口，每次使用相同 agent_id 和新的 request_id。QQ 按以下次序操作。

1. search 提供 query，读取匹配项。搜索框已有其他查询时停止。
2. switch 提供 query、唯一的完整 result_name 和 title。title 是当前会话实际显示的标题，可能与搜索词不同。
3. draft 提供 title 和单行 text。默认只写空白草稿。只有明确授权替换时才传入完整的 expected_draft。确认 verified 后再独立核对。
4. send 需要明确授权、title、完整 text 和 confirm=true。只调用一次发送控件。invoked 代表调用，draft_cleared 代表编辑器已清空，均不能证明对方收到。检查最新的己方消息，结果不明确时不要重试。

其他应用通过 search_selector、result_selector、header_selector、editor_selector、send_selector 映射相应控件，每个选择器使用精确 name 或 automation_id。标题必须可由 UIA 名称读取，编辑框需支持 ValuePattern，按钮需支持 Invoke。应用可能自行激活，前台变化会中止后续操作。独立操作通道只隔离不同的绑定窗口。

## QQ 后台草稿（1.3.1-dev 起）

使用包含 qq_chat 参数的新版 type_text。先核实绑定窗口、当前聊天标题和空草稿。把实际显示的完整标题传给 qq_chat，x、y 取编辑区内部坐标。仅支持已经在 QQ 内部获得焦点、可通过 UIA 和 MSAA 双重确认的空白编辑器。写入单行文字后回读，成功返回 verified=true 和 sent=false。不操作系统剪贴板。标题相同的联系人仍需人工区分，失败后先核对草稿，不自动重试。v1.3.0 部署包不含此功能。

## 后台输入兼容

在 bind 中设置 input_mode。解绑或重新绑定会清除该代理的临时状态。默认 background 保留原行为。首次使用先在无副作用的控件测试，观察 status.input，再用截图或控件信息核验。

| 模式 | 行为 |
| --- | --- |
| background | 定点投递窗口消息，显式的 UIA 工具仍可使用。 |
| accessibility | 仅允许 UIA 输入。带 element_id 和 state_id 的普通左键点击或计划内带 selector 的点击优先使用 Invoke，拒绝坐标回退。 |
| pseudo_focus | 向目标控件队列发送 WM_SETFOCUS 通知，在真实焦点未落到该控件时尝试发送配对的 WM_KILLFOCUS。同进程并发伪焦点操作互斥。QQ、微信、Chrome、Edge 和其他 Chrome_WidgetWin 窗口只为键盘和文字操作发送通知，鼠标保持后台投递。请使用完整点击或 drag，不能跨请求按住按键。 |
| auto | 有明确元素目标时优先 UIA Invoke。其余读取当前服务内按可执行文件路径和窗口类保存的偏好，缺省为 background。显式模式绑定时设 remember_mode=true 可记录偏好，重新记住 background 可撤销伪焦点选择。最多 64 条，重启清空。 |

status.input 报告实际路径 last_method、目标线程 focus、active、caret 句柄、通知次数 pulses 以及前台告警 foreground_alert。0 表示未检测到绑定范围内的句柄。failure 仅给出最近失败类别。非默认模式操作后若目标进入前台，会暂停该代理，检查界面后由用户决定是否恢复。应用可能忽略通知或自行激活，无法保证绝对隔离。文件选择框等同进程所属弹窗也会触发前台保护。保护只能中止后续输入，不能阻止系统切换或撤销已投递的操作。不要重放不确定的操作。

## 本地视觉决策

v1.4.0 部署包提供 31 个工具。安装后在新会话中确认工具列表含 `run_policy`。以下只读示例等待指定像素接近蓝色。先用 `inspect_frame` 标定目标客户区及 RGB，按次更换 request_id。

```json
{
  "agent_id": "main", "request_id": "watch-01", "max_actions": 0,
  "region": {"x": 10, "y": 10, "width": 50, "height": 20},
  "points": [{"x": 20, "y": 15}], "actions": [],
  "examples": [{"rgb": [42, 121, 228], "action": 0}],
  "tolerance": 5, "timeout_ms": 3000
}
```

- 每次请求限一个已绑定窗口。WGC 在请求期间持续接收画面。每轮检查 UIA 密码区域，拒绝采样其中的点。1–64 个点按顺序展开为 RGB 数组，最多 1024 个样本。共享的两条 FIFO 工作线程只处理向量，代理各自保存模型、捕获和输入状态。1-NN 使用最大通道差，tolerance 默认为 0，上限 32。超限或不同动作等距时等待。确认读数须命中同一样本，静止窗口可使用缓存帧。视觉匹配不能证明业务操作成功。
- action 为 0 表示完成，1–16 指向 actions 中从 1 开始计数的 key、click 或 scroll，均需 x、y。可用 after 限制样本仅在已投递指定次数时有效。索引相同的连续匹配不会重发。initial 会在第一次识别前无条件尝试输入，只能在已核验起始状态时使用。max_actions 包含 initial，上限 64。只读时传 0 和空动作列表。只在已授权且可安全重复观察的界面上使用。
- 初始轮询间隔 min_interval_ms 默认 12，静止时逐步增至 max_interval_ms 默认 160，样本变化后恢复。settle_ms 可跳过已知的动画开头，默认 0。调整的是采样频率，系统帧率由 WGC 决定。timeout_ms 默认 10000，上限 60000。暂停、用户介入、取消、弹窗、标题变化或超时中止。查看 posted、events、frames、backoffs、operation_may_be_partial 并重新观察。events.example 从 0 开始。禁止重放失败请求。

## 后台执行和画面分析

以下三个工具都在本机运行，无需额外的模型或 API 密钥。每条代理通道仍然独占一个窗口，同一条通道按顺序执行不同请求。不同通道并行运行。服务最多保留 16 条活动通道，每条最多排队 64 个请求。

| 工具 | 用途 |
| --- | --- |
| `execute_plan` | 一次提交同一窗口内的多步操作，支持前置条件、分支、观察重试和操作后验证。失败时立即停止。 |
| `inspect_frame` | 只对绑定窗口做局部变化检测、RGB 取样、模板匹配和 Windows OCR。默认返回 JSON，可附加变化区域 PNG。 |
| `performance` | 查看本通道的排队、请求、投递、捕获、遮挡检查、编码、UIA、等待、比对和 OCR 耗时，以及会话创建、缓存命中和计划中止次数。只列出实际使用的阶段。计时可重叠，不包含模型、网络和外部客户端耗时。 |

### 批量执行

先绑定并观察窗口。以下是 `execute_plan` 的参数示例。示例中的控件 ID 需要按实际界面替换。真实操作前确认已获授权，使用新的 request_id。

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

- 每个计划最多 64 步，包含未命中的分支，最多嵌套 3 层 `if`。默认超时 30 秒，最长 60 秒。同步系统调用可能延迟中止。可传最新 `state_id` 检查初始布局。纯画布可在步骤的 `require` 中使用 `image_equals`，传同一区域的 `baseline` 和短超时。
- 输入动作支持 `click`、`double_click`、`move`、`hover`、`scroll`、`drag`、`key`、`type_text`。指定 x/y 或唯一 selector。计划内 key 只支持单个非修饰键。控件动作 `invoke_element`、`set_value` 和 `activate` 需要 selector。后者用于操作控件，先判断是否支持 UIA Invoke，否则按重新校验过的控件中心点击。调用失败不会自动再点一次。查找范围受 max_nodes 限制，匹配不唯一或树不完整时会停止。
- `if` 和 `wait_for` 使用嵌套的 condition 对象。`if` 默认检查一次，显式 timeout_ms 可等待。输入前的 `require`、输入后的 `verify` 也使用相同条件格式。retries 只用于前置条件、分支或等待，最多额外检查 3 次。投递操作和 verify 都不会重新执行。变化条件会在操作前建立基线。预期的标题切换应使用 title_changed 或 title_contains 验证。
- 支持 `delay`（duration_ms 1–5000）、`stop`、`inspect_frame` 和顶层最后一步的 `screenshot`。无法在计划内启动程序、更换绑定、执行任意代码或采集音频。
- 检测到用户介入、绑定失效、意外标题变化或相关弹窗时停止后续输入。弹窗检查覆盖所属窗口和可识别的菜单，应用内部浮层仍需用条件判断。出错查看 isError、error、stopped_at 和步骤结果。已发出的输入无法回滚，重新观察后再决定下一步。取消通知仅针对对应的 MCP 请求。
- `bind` 可设置 speed，pointer、scroll、drag、execute_plan 可临时覆盖。`smooth` 为默认动画，`fast` 更短，`instant` 直接到达。动画由独立线程绘制，不再让点击固定等待 225 毫秒。速度还控制拖动与连续点击间隔。高频绘制会合并，目标程序可能丢弃过快的输入。

### 视频帧、识别与等待

- 首次需要 WGC 时为每个绑定建立独立会话。复用 D3D11 设备、帧池和暂存纹理，保留最新帧。静态窗口可能不产生新帧。检查 sequence、cached、frame_age_ms。解绑释放会话、模板和变化基线。空闲检查发现暂停、隐藏或最小化时会停止流。图像只在本地处理，工具响应按请求返回。
- `inspect_frame` 的 region 使用原始客户区像素。保存 frame_id 后，在下一次对同一区域调用时传 since 和 include_image=true，返回所有变化的 16 像素方块的外接矩形。未变化时省略 PNG。基线失效或区域改变时 reset=true，返回整个所选区域。points 最多 256 个 x/y 对象，rgb 与输入顺序相同。
- save_template=true 将选区保存为本代理的原比例模板，最大 512×512，保留最近四个。用 template_id 在指定区域内匹配，tolerance 是每个 RGB 通道容差，范围 0–64。搜索超出比较上限时缩小范围。ocr=true 可传 language，如 en-US 或 zh-Hans-CN。需安装相应 Windows OCR 语言包。结果包含文本和客户区行框。识别错误、颜色和 DPI 变化都可能导致误判。
- 新增 `title_contains`、`text_contains`、`popup_appears`、`image_equals`、`template_present`、`ocr_contains`、`motion`、`image_stable` 和 `animation_finished`。motion 在指定区域累计看到 min_changes 次变化时匹配，默认 2 次。animation_finished 要求先变化再保持稳定。动画检测只判断画面变化，无法证明业务加载成功。优先选取小区域，避开时钟、广告和闪烁光标。
- 等待采用 WinEvent、UIA 订阅和新帧通知，配合超时与轮询兜底。可查看 event_wakes、checks 和 uia_subscribed。视觉等待和识别均启用 UIA 密码框遮挡，自绘界面仍可能含敏感信息。

## 0.9.0 新增能力

保留 0.4.0 的十个工具名。运行时用 `tools/list` 获取参数定义。每个请求使用独立代理 ID，坐标始终按原始客户区像素计算。

| 新工具 | 用法 |
| --- | --- |
| `list_apps`、`launch_app` | 按 query 检索 AppsFolder。使用返回的 app_id 或完整 EXE 路径作为 app 参数。启动次数与最近时间只统计本服务发出的启动请求。running 为 null 表示无法匹配可见窗口。启动时请求不激活，第三方程序可能改变焦点。 |
| `window_action` | inspect、restore、minimize、maximize、move、resize、close。maximize 使用无激活的工作区铺满。close 要求 confirm=true。恢复或调整大小后检查 valid 并按需重绑。 |
| `get_related_windows` | 查找同进程所属对话框和菜单。使用返回的句柄和 PID 显式绑定；保留父窗口信息用于返回。 |
| `get_window_state` | 同一请求返回状态、UIA 树、焦点、选区、文档文本及截图，可用 include_text、include_ui_tree、include_screenshot 控制。include_related 可追加同进程关联窗口图像。各项按序采样，画面仍可能变化。 |
| `find_element`、`get_text` | 按 name、contains、automation_id、control_type 或 control_type_id 搜索。offset 和 limit 在扫描结果中分页，max_nodes 默认 150、上限 500。selection_only 读取选中文本。 |
| `invoke_element`、`perform_secondary_action` | 使用控件支持的 invoke、toggle、expand、collapse、select、add_to_selection、remove_from_selection 或 scroll_into_view。 |
| `set_value` | 用 UIA ValuePattern 替换可写值。控件操作携带最新的 state_id 和 element_id。 |
| `wait_for` | 支持 element_exists、element_disappears、window_appears、window_closed、title_changed、text_changed、image_changed 和 ui_stable。默认 5 秒，最长 60 秒；单次系统调用可能更久。 |
| `pause`、`resume` | 持续暂停或恢复本绑定。all=true 控制同一桌面会话的新版服务进程。托盘菜单也可暂停、恢复、释放绑定。暂停无法撤回已经投递的操作。 |
| `list_agents` | 当前服务的绑定、进程工作集、累计 CPU 时间和同路径其他进程的可见绑定信息。 |
| `capture_audio` | 仅在用户明确同意时传 confirm=true，duration_ms 取 100–10000。采集所绑定进程及其子进程的播放音频，返回 WAV。范围可能包含同进程其他标签页。无麦克风和全系统录音回退。 |

**状态与重试**　使用最新观察返回的 state_id 校验窗口与控件布局。元素索引仅对该次观察有效。变更操作可传 request_id，本通道存活期间缓存最近 128 个请求标识，重复请求会被拒绝。可附加 `"verify":{"condition":"element_exists","name":"完成"}`，检查 verification.matched。超时、错误或页面变化后先重新观察，不自动重发。状态检查无法保证识别纯画布变化。

**截图**　backend 支持 auto、wgc、print。auto 优先使用 WGC，失败或画面纯色时尝试 PrintWindow。region 指定 x、y、width、height，max_width 等比例缩小。metadata=true 时先返回元数据，使用 origin 加上截图坐标乘 client_per_pixel 还原输入坐标。默认尝试遮盖 UIA 标注的密码控件，不能识别所有敏感信息。只在可信界面上截图。

**跨虚拟桌面读取**　当 DWM 隐藏窗口时，`status`、`get_ui_tree` 和截图元数据会报告 `cloaked=true`、`frame_may_be_stale=true`。普通截图仍把 PNG 放在首项，随后追加警告。隐藏期间，像素等待会拒绝核验，`run_policy` 会阻止按颜色发送动作。窗口未隐藏也不能保证应用及时重绘。

读取 `get_ui_tree(include_text=true)`。若 `document_available=true`，把 `document_id` 传给 `wait_for` 作为 `document_changed` 的 `baseline`，或用 `document_contains` 加 `contains` 查找指定文字。这两个条件也可用于 `verify`。命中后重新读取 `document_text`，检查最新消息、发送者和草稿。旧消息也可能包含目标文字。仅检查首个可读的非密码 UIA 文档，最多 32768 个 UTF-16 代码单元。提供程序可能暂停更新或省略内容。无法确认时停止输入，无需切桌面或激活窗口。

若 UIA 正文也疑似停滞，允许滚动时，可对最新 `state_id` 下的 Document 调用 `invoke_element`。选择 `action=scroll_text_into_view` 并传 `contains`，会滚动到区分大小写的最后一个匹配位置。选择 `action=scroll_document_end` 会滚动到文档最后一个字符，该位置可能属于侧栏。两者都只请求滚动，无需点击按钮或移动输入光标。随后再次读树。提供程序接受滚动请求无法证明正文已刷新。

**输入隔离**　绑定可加 task、六位 RGB color 和 tray。pointer 支持 preview、move、hover、click、double_click、down、up；button 取 left、right、middle，click_count 取 1–5。按下后空闲 5 秒会尝试释放。拖动可传 path 数组。scroll 的 axis 支持 horizontal。key 支持字母、数字、F1–F12 和原有命名键。原生 Edit 的 Ctrl+A/Z/C/X/V 走编辑命令，复制粘贴仅使用当前代理的私有缓冲区。其他组合键需匹配应用已启用的原生菜单快捷键。没有安全映射时会拒绝，不使用全局键鼠注入。后台窗口、控件提供程序和第三方应用仍可能改变焦点或忽略请求。

## 基础工具与兼容参数

先调用 windows 找到用户指定的窗口，用 hwnd 和 pid 绑定。用 status 确认 valid，再查看 screenshot 或 get_ui_tree。所有坐标均为客户区左上角起算的像素。操作后重新截图或读树验证。posted 仅表示已投递消息，无法保证应用处理。窗口尺寸变化需重新绑定。

| 工具 | 参数与行为 |
| --- | --- |
| windows | 返回可见窗口的标题、句柄、进程和尺寸 |
| bind | hwnd、pid 同时为 0 时解绑 |
| status | 返回服务版本、进程、绑定和有效状态、客户区尺寸、是否前台、agent_id、paused、cursor_visible 和 indicator_visible |
| screenshot | WGC 或 PrintWindow 捕获绑定窗口客户区，直接返回 MCP PNG 图像，最多 2400 万像素，编码后最多 16 MiB |
| get_ui_tree | Windows UI Automation 控件视图，rect 为 x,y,宽,高，默认 150 个节点，最多 500 个，根深度 0，最深 10 层 |
| pointer | x,y 平滑移动副光标，静止 2.6 秒后用 350 ms 淡出，click=true 时另投递左键点击 |
| scroll | x,y,steps 滚轮，正数向上、负数向下，1 到 100 格 |
| drag | x,y,to_x,to_y，向起点控件投递左键拖动，steps 可选 1 到 100，默认 16，smooth 每步约 10 ms |
| type_text | x,y,text 向该点 Unicode 控件投递 WM_CHAR，最多 1024 个 UTF-16 单元，不主动聚焦或清空 |
| key | x,y,key 单键按下与释放，支持 enter/tab/escape/backspace/space/delete/home/end/left/right/up/down/pageup/pagedown |

仅在可信会话使用。工具可以重新绑定，窗口标题、截图和控件树可能包含隐私信息。遮挡无法阻止操作下层窗口。应用可自行激活、捕获鼠标或忽略输入。操作可能部分完成，不要盲目重试。GPU、自绘、游戏、管理员窗口可能返回空白图像、不完整的控件树或忽略消息。截图不会退回桌面截图。目标卡死时同步截图或 UI Automation 可能等待。最小化的窗口需先恢复。

## 绑定提示和输入保护

绑定后，独立的透明窗口沿目标边缘显示向内淡出的蓝色细边框，顶部蓝色胶囊提示操作状态，具名代理会显示 ID。边框不激活、不接收鼠标点击，随目标移动、缩放、隐藏和最小化。极小窗口只显示边框。绑定持续到解绑、目标销毁或服务退出。绑定提示表示绑定仍在，不表示正在点击。截图仍仅返回目标客户区，不含提示层。

键盘按前台窗口判断，鼠标按捕获窗口优先、其次按指针下的窗口判断。子控件归属于所属顶层窗口。同一程序的其他顶层窗口独立判断。其他窗口按 Esc、Shift、鼠标按键或切换前台不会单独触发暂停。悬停不暂停。绑定窗口的按键、鼠标按键和滚轮触发保护，按住期间和最后一次相关输入后约 350 毫秒暂停。操作命中保护时立即返回错误，不自动重放。截图、读树、状态查询和仅预览仍可用。已投递操作可能部分完成，重试前应检查界面。

绑定时通过 Windows Raw Input 接收输入通知，键盘只检查设备类型和前台窗口，不读取键值负载。仅在内存记录最近的相关输入时间和介入次数，不保存输入内容。按住状态另用 GetAsyncKeyState 检查。解绑时注销。判断依赖系统当时报告的窗口和捕获状态，特殊输入模式或快速切换时可能有偏差。

## 光标贴图

可将透明 PNG 保存为 bin/cursor.png，宽高各 1–256 像素，默认左上角为热点，随附的 cursor.ini 将横纵热点均设为 65 像素，换图时请调整或移除该文件。光标重绘时读取，默认蓝色箭头为自绘。删除贴图即可恢复默认样式。

## 项目结构

| 路径 | 维护内容 |
| --- | --- |
| `src/main.cpp` | MCP 工具定义、请求分发、代理队列和鼠标贴图 |
| `src/accessibility.hpp`、`src/state.hpp` | UIA 操作、状态校验与请求去重 |
| `src/plan.hpp`、`src/wait.hpp`、`src/events.hpp` | 执行计划、条件与事件订阅 |
| `src/vision.hpp`、`src/ocr.hpp`、`src/runtime.hpp` | 画面分析、OCR、通道状态与计时 |
| `src/windows.hpp`、`src/tools.hpp` | 应用与窗口管理、工具参数定义 |
| `src/wgc.hpp`、`src/audio.hpp`、`src/pointer.hpp` | 图像捕获、进程音频和扩展键鼠操作 |
| `src/session.hpp` | 窗口绑定、输入保护、边框和光标动画 |
| `src/input.hpp`、`src/inspect.hpp` | 窗口消息、状态、截图和 UI Automation |
| `bin/` | 正式程序、透明贴图、热点配置。注册路径和部署脚本依赖此目录 |
| `skills/`、`priority.md` | Skill 与全局指令模板。编辑后重跑部署并复查 |
| `tests/` | 原生测试、MCP 集成测试和 Python 测试依赖 |
| `third_party/` | nlohmann/json 头文件与许可 |
| `build/` | 本地编译与测试输出，按需生成，可在测试结束后清理 |

## 构建与测试

只运行发行版时无需配置开发环境。源码构建使用支持 UI Automation 和 WRL 的现代 MinGW-w64。以下命令均在项目根目录执行。

**快速编译**　运行 `.\build.cmd test` 生成 `build/candidate.exe` 及光标资源。此命令只编译。通过验证后，如需发布到本机，先退出占用正式程序的服务，再运行 `.\build.cmd` 更新 `bin/MultiCodexCursor.exe`。脚本会优先查找 D 盘 Program Files 下 CLion 自带的 MinGW，否则使用 PATH 中的 g++。

**完整回归**　准备 Python 3.13、CMake 3.20 或以上、Ninja 和 MinGW-w64，将构建工具加入 PATH。在可见的 Windows 桌面会话中运行以下命令。默认关闭测试，设置 BUILD_TESTING=ON 后才需要 Python。

```powershell
python -m venv .venv
$py = (Resolve-Path .\.venv\Scripts\python.exe).Path
& $py -m pip install -r tests/requirements.txt
cmake -S . -B build/check -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON "-DPython3_EXECUTABLE=$py"
cmake --build build/check --parallel 3
$env:MCC_TEST_OCR = "1"   # 可选，需 Windows 英语（美国）OCR 语言包。
ctest --test-dir build/check --output-on-failure
```

这套命令会测试 `build/check/bin/Release/MultiCodexCursor.exe`，保留已安装的服务。七组测试覆盖渲染、输入保护、代理生命周期、临时应用、基础 MCP、多窗口和高级工具。预览图写入 `build/check/preview.png`。集成测试仅创建临时窗口，第三方应用的实际响应需另行验证。

也可以独立测试正式程序。省略 EXE 参数时两个脚本均默认使用项目的 bin 目录。

```powershell
& $py -B tests/test_mcp.py
& $py -B tests/test_multi.py
```

项目参考了 [AragornDaoZhen/Multi-Mouse](https://github.com/AragornDaoZhen/Multi-Mouse)以实现多鼠标控制，见 [LICENSE](LICENSE)。第三方 JSON 库为 nlohmann/json 3.11.3。

## 排查与卸载

- 工具缺少 `agent_id` 时，检查 `codex mcp get multi-codex-cursor --json` 指向的路径。安装检查通过但对话仍报告旧版本时，退出旧客户端再打开。
- 如果安装失败，请看报错和备份路径。修复后重试，或从首次修改前的备份选择性还原同名配置、技能和指令。脚本不会自动回滚。
- 卸载时运行 `codex mcp remove multi-codex-cursor`，删除安装目录中的同名 Skill，并从安装时打印的指令文件中仅移除 `<!-- multi-codex-cursor:begin -->` 到 `<!-- multi-codex-cursor:end -->` 的段落。若原来已有同名配置，请从备份恢复。重启 Codex。
