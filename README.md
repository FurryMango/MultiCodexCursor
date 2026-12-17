# MultiCodexCursor 0.4.0

**简体中文** · [English](README.en.md) · [下载 Windows x64 一键部署包](https://github.com/FurryMango/MultiCodexCursor/releases/download/v0.4.0/MultiCodexCursor-0.4.0-Setup.zip)

Windows x64 的后台窗口操作服务，使用 C++17、Win32、GDI+ 和 MCP stdio。让 Codex 在指定窗口中点击、拖动、输入、读取控件并验证结果，同时尽量让你继续使用真实鼠标。不同代理可以并行操作不同窗口。

![透明光标与蓝色光晕](bin/cursor.png)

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

## 10 个 MCP 工具

先调用 windows 找到用户指定的窗口，用 hwnd 和 pid 绑定。用 status 确认 valid，再查看 screenshot 或 get_ui_tree。所有坐标均为客户区左上角起算的像素。操作后重新截图或读树验证。posted 仅表示已投递消息，无法保证应用处理。窗口尺寸变化需重新绑定。

| 工具 | 参数与行为 |
| --- | --- |
| windows | 返回可见窗口的标题、句柄、进程和尺寸 |
| bind | hwnd、pid 同时为 0 时解绑 |
| status | 返回服务版本、进程、绑定和有效状态、客户区尺寸、是否前台、agent_id、paused、cursor_visible 和 indicator_visible |
| screenshot | PrintWindow 捕获绑定窗口客户区，直接返回 MCP PNG 图像，最多 2400 万像素，编码后最多 16 MiB |
| get_ui_tree | Windows UI Automation 控件视图，rect 为 x,y,宽,高，最多 150 个节点，根深度 0，最深 10 层 |
| pointer | x,y 平滑移动副光标，静止 2.6 秒后用 350 ms 淡出，click=true 时另投递左键点击 |
| scroll | x,y,steps 滚轮，正数向上、负数向下，1 到 100 格 |
| drag | x,y,to_x,to_y，向起点控件投递左键拖动，steps 可选 1 到 100，默认 16，每步约 10 ms |
| type_text | x,y,text 向该点 Unicode 控件投递 WM_CHAR，最多 1024 个 UTF-16 单元，不主动聚焦或清空 |
| key | x,y,key 单键按下与释放，支持 enter/tab/escape/backspace/space/delete/home/end/left/right/up/down/pageup/pagedown |

仅在可信会话使用。工具可以重新绑定，窗口标题、截图和控件树可能包含隐私信息。遮挡无法阻止操作下层窗口。应用可自行激活、捕获鼠标或忽略输入。操作可能部分完成，不要盲目重试。GPU、自绘、游戏、管理员窗口可能返回空白图像、不完整的控件树或忽略消息。截图不会退回桌面截图。目标卡死时同步截图或 UI Automation 可能等待。最小化窗口不受支持。

## 绑定提示和输入保护

绑定后，独立的透明窗口沿目标边缘显示向内淡出的蓝色细边框，顶部蓝色胶囊提示操作状态，具名代理会显示 ID。边框不激活、不接收鼠标点击，随目标移动、缩放、隐藏和最小化。极小窗口只显示边框。绑定持续到解绑、目标销毁或服务退出。绑定提示表示绑定仍在，不表示正在点击。截图仍仅返回目标客户区，不含提示层。

键盘按前台窗口判断，鼠标按捕获窗口优先、其次按指针下的窗口判断。子控件归属于所属顶层窗口。同一程序的其他顶层窗口独立判断。其他窗口按 Esc、Shift、鼠标按键或切换前台不会单独触发暂停。悬停不暂停。绑定窗口的按键、鼠标按键和滚轮触发保护，按住期间和最后一次相关输入后约 350 毫秒暂停。操作命中保护时立即返回错误，不自动重放。截图、读树、状态查询和仅预览仍可用。已投递操作可能部分完成，重试前应检查界面。

绑定时通过 Windows Raw Input 接收输入通知，键盘只检查设备类型和前台窗口，不读取键值负载。仅在内存记录最近的相关输入时间，不保存输入内容。按住状态另用 GetAsyncKeyState 检查。解绑时注销。判断依赖系统当时报告的窗口和捕获状态，特殊输入模式或快速切换时可能有偏差。

## 光标贴图

可将透明 PNG 保存为 bin/cursor.png，宽高各 1–256 像素，默认左上角为热点，随附的 cursor.ini 将横纵热点均设为 65 像素，换图时请调整或移除该文件。光标重绘时读取，默认蓝色箭头为自绘。删除贴图即可恢复默认样式。

## 项目结构

| 路径 | 维护内容 |
| --- | --- |
| `src/main.cpp` | MCP 工具定义、请求分发、代理队列和鼠标贴图 |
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
ctest --test-dir build/check --output-on-failure
```

这套命令会测试 `build/check/bin/Release/MultiCodexCursor.exe`，保留已安装的服务。四项测试分别覆盖边框渲染、输入保护、10 个 MCP 工具和三窗口并行操作。预览图写入 `build/check/preview.png`。集成测试仅创建临时窗口，第三方应用的实际响应需另行验证。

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
