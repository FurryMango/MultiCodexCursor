# MultiCodexCursor 本地控制面板

适用于 2.0.0-mirror.2。先运行项目根目录的 `install.ps1`，重启 Codex 后检查 `status` 和工具目录。已有会话可能继续使用旧进程。新版应显示 57 个工具。

| 用途 | 操作 |
| --- | --- |
| 打开本地面板 | Ctrl + Shift + Alt + C，或运行 `bin\MCCPanel.exe --open` |
| 全部暂停 | Ctrl + Shift + Alt + X，在面板恢复。之前单独暂停的代理仍需单独恢复 |
| 查看注册状态 | `bin\MCCPanel.exe --status` 中 open、shortcut、panicKey 均应为 ready |
| 退出面板 | `bin\MCCPanel.exe --exit`，下次 MCP 启动会再次启动面板 |
| 诊断 | `install.ps1 -CheckOnly` 检查程序、Skill、MCP 路径及工具定义 |

面板跟随安装和 MCP 启动，不写入开机自启项。关闭浏览器标签后，服务和快捷键仍然可用。仅监听 127.0.0.1 的随机端口。快捷键打开的地址带一次进程会话令牌，网页加载后会清除地址栏里的片段。不要把完整启动链接发给别人。令牌防止普通网页直接请求控制接口，同一账户运行的其他程序仍可读取或修改本地数据。

## 监控、权限和外观

- 概览列出本机服务实例、当前代理、窗口、任务、输入方式、状态和窗口坐标。P95 为该代理最近最多 256 次请求的耗时分位数。排队值是当前或上次提交时的队列长度。CPU 与内存为面板和有活动代理的服务进程合计，不含目标程序。历史页展示最近 100 条记录。
- “代理设置”可以设速度、颜色、最大计划步数、空闲解绑时间及代理权限。同名代理共享配置。应用权限按小写进程文件名设置。浏览器扩展使用 browser。单独停止只解绑目标，不关闭你的程序。已经投递的操作无法撤销。
- 权限从严合并。允许、仅观察、操作前确认、禁止访问分别控制绑定和 MCP 操作。单次批准作用于该绑定的下一次受限请求，限时批准 60 秒。一个计划计为一次请求。发送前确认专门约束 chat_control 的 send，无法识别任意按键或网页按钮的业务含义。权限是本地协作规则，不提供恶意程序防护。
- 截图遮挡使用客户区物理像素矩形，例如 `[[10,20,200,40]]`。它会作用于截图、OCR、模板和视觉分析。UIA 文本、应用自身权限和其他截图软件不在该遮挡范围内。
- 外观默认只读同步 Codex 的模式、强调色、对比度、字号、缩放、指针及减少动画偏好。面板约每 4 秒读取本机 Codex 外观快照，Codex 写入变更后才能同步。未公开的字段、自定义字体文件、壁纸和主题色覆盖不能全量还原。关闭同步将跟随系统主题。不会写入 Codex 数据库。
- 默认数据目录为 `%LOCALAPPDATA%\MultiCodexCursor`。应用配置以程序路径、文件版本及窗口类区分，控制选择器按摘要分组。配置页可以导入、导出和重置。未提供版本资源的程序以 unknown 分类。操作日志不保存输入正文或截图。任务标签、显式保存的模板、图标特征和配对站点来源可能涉及隐私，避免放入敏感信息。

## 工具用法

每次调用传入稳定的 `agent_id`。主代理使用 main，不同窗口或独立桌面使用不同 ID。原有工具见 README。

1. 指定 hwnd、pid，使用 `bind` 的 `background_policy=strict`。窗口忙时，可用 `queue_ms` 等待 0–60000 毫秒，`priority` 为 0–9。先释放当前窗口，再等候另一窗口。高优先级排前，同级按到达时间排序，交接需要原代理主动解绑、超时释放或退出。依靠 Windows 内核互斥体防止双重绑定。
2. `smart_action` 用 `intent=click|fill`、唯一 `selector`、`request_id`，写入还要传 `expected_value` 和 `value`。支持 preview、require、verify。自动选择结合应用配置和历史反馈。失败时先检查结果，避免尝试另一通道重复输入。用 `get_profiles` 读取统计。
3. `watch_window` 订阅标题、弹窗和辅助功能事件，按需启用 elements、frames、region。指定 rgb 和 region 时，按水平填充色比例报告进度变化。`next_event` 等一条，`get_changes` 排空最多 128 条缓冲和丢弃计数，完成后 `stop_watch`。事件会合并，短时变化可能被跳过。
4. `visual_state` 以 8×8 量化 RGB 特征做最近邻分类。用 learn 加 label、region 和 confirm 注册样本，用 classify 返回相似度，forget 删除。progress 使用填充色估计水平进度。分类只作提示，不能单独作为授权或发送凭据。
5. `list_operations` 和 `get_operation_status` 查询本机最近 512 条操作中的当前代理记录，`cancel_task` 请求中断正在运行的任务。崩溃时未确认的操作标为 uncertain。dispatched 表示已投递，需检查实际效果。只有匹配的 paused 工作流检查点支持 resume_task。不能自动重放未知结果。
6. 经用户明确同意后，`start_recording` 加 confirm 记录绑定客户区内最多 64 次左键按下。仅记录坐标，不记录键盘内容。用 `recording_preview` 查看，`stop_recording` 停止。检查坐标，优先改为明确选择器，给每个动作加前置条件和结果校验。
7. `save_workflow` 保存 name、steps 和 confirm，文本参数使用 `${参数名}` 形式，例如下例。只支持平铺步骤，模板绑定应用版本及客户区尺寸。用 `list_workflows` 查看，`delete_workflow` 删除。面板可以编辑步骤。运行时传 `run_workflow`、name、新 request_id、parameters，先 preview 再 confirm。恢复还需原 operation_id、同一窗口和相同参数，下一步必须有 require。

```json
{
  "agent_id":"main", "name":"fill_test", "confirm":true,
  "steps":[{"action":"set_value","selector":{"automation_id":"101"},
    "expected_value":"","value":"${input}",
    "require":{"condition":"element_exists","automation_id":"101","timeout_ms":500}}]
}
```

## 独立 Desktop

在空闲的新代理上调用 create_desktop，再使用 desktop_launch 指定 app 为 fixture、chrome 或 edge，并传 confirm。浏览器默认打开空白页，也可以传入授权的 HTTP(S) 地址 url 或用 demo=true 打开无外部资源的本地计数器，两者互斥。用 windows 发现窗口，按 hwnd、pid 绑定。若主窗口被弹窗禁用，先用 get_related_windows 确认弹窗。优先尝试 screenshot 的 print 后端。结束后先解绑，再根据用户授权决定是否使用 close_desktop 并传 confirm。

可由本机用户手工在数据目录写入 desktop-apps.json，例如 `{"editor":"D:\\Apps\\Editor.exe"}`。只接受登记过的绝对 EXE 路径，未提供命令行透传。只使用可信应用。某些单实例软件会转交给现有实例，请核实实际窗口和 PID。

独立 Desktop 隔开窗口和输入，不切换物理桌面。它仍然共享当前账户、文件、网络及窗口站的剪贴板，不等价于 Windows Sandbox。每个独立桌面最多启动一个内置浏览器。Chrome 与 Edge 使用 --guest、--disable-sync 和随机的独立用户数据目录。启动回执表示已请求这些参数，浏览器策略仍可能覆盖它们。正常关闭时清理本次生成的 isolated/guest 子目录。可核查 profile_cleanup_ok，强制结束服务或文件被占用时可能有残留。仅在用户需要保留诊断目录时传 keep_profile=true。关闭独立桌面或 MCP 进程结束会终止其 Job 中的进程，未保存的工作可能丢失。

## 实时镜像与接管

1. 在独立 Desktop 上绑定时传 `mirror="window"`、`slot=0` 或 `slot=1`、`background_policy="strict"`。默认 hidden 不采集镜像。slot 取 0–15，偶数左侧、奇数右侧，其余依次错开。每个代理有自己的采集线程、输入队列和原生窗口。镜像显示一个绑定窗口的客户区，独立弹窗需要单独处理。
2. 在控制面板或通过 `set_mirror` 选择 mode。preview 只在面板订阅时采集，window 显示普通窗口，pip 为置顶小窗，hidden 停止显示。可选 topmost、click_through 和 slot。穿透时请在面板关闭穿透再接管。直接关闭镜像只隐藏画面。默认显示时不激活窗口。普通镜像优先按源窗口客户区 1∶1 显示，系统边框和控制栏另计。点击顶部百分比可切换 100%、75%、50%。当半屏槽位空间不足时按比例缩小，显示的百分比为实际缩放率。画中画独立计算。
3. 点击原生窗口右上角“接管”。等待代理完成当前不可中断的调用，显示“你在操作”后再点击画面。按钮、拖动、滚轮通过窗口消息或可访问性控件操作。点击编辑区后，只有镜像获得焦点才转发普通字符、方向键、Home、End、删除、退格、回车和 Tab。应用可能忽略后台消息，无法保证输入法组合、系统组合键、物理输入或自绘控件有效。无需全局键鼠注入、系统剪贴板或切换 Desktop。
4. 点“交还 AI”或在镜像内按 Esc。代理先调用 status、get_window_state、get_ui_tree 或 screenshot，核对实际状态后再继续。已投递的不确定动作禁止重放。失焦、最小化、画面失效或接管中关闭镜像会停止转发并暂停，需检查原因后恢复。其他代理仍可继续。接管时禁止代理代替用户交还或强制解绑。紧急情况按 Ctrl + Shift + Alt + X 暂停全部。
5. `mirror_status` 显示 frame_available、frames、fps、draws、backend、renderer、takeover、manual_ready、forwarded、rejected 和 capture_errors。fps 是最近的采样速率，draws 含重绘。默认尝试 WGC，失败或缓存过期后转 PrintWindow。可在 bind 指定 `mirror_backend="print"`。部分应用会返回黑帧或冻结画面，操作前请确认页面有效。
6. 镜像应用配置的遮挡矩形和 UIA 能识别的密码框遮挡。无法读取遮挡信息时清空画面。网页通过本机带令牌的 WebSocket 只接收降采样 JPEG 和代理光标，不能转发接管键鼠。同账户程序仍有访问本地数据的能力。敏感界面请保持隐藏。

### 性能与测量

- 默认先尝试 WGC 客户区裁剪。独立桌面可能不提供有效的 WGC 画面，服务会用 PrintWindow 绘入兼容 GDI 的 DXGI 表面。两条路径都可由 D3D11 键控互斥体同步共享纹理。小尺寸缩略采样只用于判断变化和调整频率。面板订阅会额外回读已遮挡的画面生成 JPEG。驱动不兼容或穿透模式下可退回内存位图。
- 普通活动、画中画、接管分别以 33、50、17 毫秒为目标间隔。静止后退到 93 或 250 毫秒，单独的面板预览以 125 毫秒为目标。实际速度取决于窗口绘制、驱动和 UIA 响应。按键和鼠标有自己的消息队列，光标在独立的绘制线程跟随客户区坐标更新。
- 仅在绑定窗口尺寸、事件版本稳定，并有 UIA 属性与结构订阅或独立桌面 WinEvent 监听时短暂复用“没有密码框”的检查结果。复用上限为扫描完成后 165 毫秒。事件和输入会触发重新检测。已识别密码框或没有监听时做采集前后两次检查。用户配置矩形逐帧核对。没有上报密码属性或延迟上报事件的程序仍可能漏遮，敏感窗口建议额外设置固定区域或隐藏。
- 用 `mirror_status` 读取指标。frames 是成功采集数，distinct_frames 是检测到图像变化的次数，GPU 使用低分辨率指纹估计。video_draws 是原生窗口实际提交的新画面数，cursor_draws 是含位置更新的绘制次数，draws 还包含界面重绘。一个绘制可以同时包含光标和新画面。transport 表示传输路径，gpu_presents 记录共享纹理展示数，full_readbacks 记录 GPU 路径的完整回读次数，mask_scans 和 mask_reuses 记录完整检查与复用次数。
- 使用本机 Python 3，在两个终端各运行一条命令，使用相同的全新输出目录。测试建立临时本地页面，只向本次新建的镜像投递消息。前 8 秒记录动态页面采集速率，然后进行 7 次接管、点击、交还，最后保持接管 4 秒测量采集速率。不要在测量时移动、最小化或操作被测窗口。

```powershell
python tests/mirror_bench.py --app chrome --agent-id chrome_demo --out build/paired-run --hold 4
python tests/mirror_bench.py --app edge --agent-id edge_demo --out build/paired-run --hold 4
```

输出的 ready_ms 从点击接管计到首次读到 manual_ready。page_ms 从点击测试按钮计到本地服务收到浏览器事件。visible_ms 从同一次点击计到在镜像客户区读出目标颜色。back_ms 计到接管标志解除。时间包含采样、消息投递或本机网络开销，不代表显示器的物理延迟。可用 --solo --rounds 2 --privacy-test 单独验证动态密码框遮挡。

### 本机复测

从项目目录用 Python 3 在两个终端分别运行下列命令。每条命令启动独立的 MCP stdio 服务和一次性浏览器，自动验证本地页面计数、解绑并关闭自己的演示进程。运行期间可以交互接管，脚本会等待交还。不要用演示实例编辑未保存的文件。

```powershell
python tests/live_mirror.py --app chrome --agent-id chrome_demo --duration 90
python tests/live_mirror.py --app edge --agent-id edge_demo --duration 90
```

运行 `python tests/test_mirror.py bin/MultiCodexCursor.exe chrome` 或将末尾改成 `edge` 可检查只读保护、接管按钮、交还、画中画、隐藏和清理。测试消息只投递给本次创建的镜像。

## Chrome 和 Edge 扩展

1. 在浏览器扩展管理页启用开发者模式，选择加载已解压的扩展，指定项目的 extension 文件夹。复制扩展 ID。
2. 在项目目录运行 `./install-browser.ps1 -Browser Edge -ExtensionId 按上一步替换`。Chrome 使用 `-Browser Chrome`，移除注册追加 `-Remove`。注册只写入当前用户的对应浏览器 NativeMessagingHosts 项。
3. 在普通网页点扩展，输入代理 ID 并授权，再把网页切到后台。用 browser_tabs 查找配对的 tab，browser_action 传 tab、selector、action 和 request_id。支持 read、table、wait、click、fill。fill 只接受普通文本框和匹配的 expected_value。
4. 导航、关闭标签或主动撤销会结束配对。不使用全站授权。不在密码、支付、认证或其他敏感页面上使用。网页可以自行导航或弹窗，扩展无法保证所有网站的行为。

## 更新和回滚

- `./update.ps1 -Action Check -Channel stable` 查询 GitHub Release，可选 preview。Stage 加可信 -Sha256 下载校验。Apply 还需 -File 指定部署包。仅接受包含面板与扩展的完整新格式 ZIP，旧版 1.4.0 部署包不适合覆盖新格式。
- 校验必须提供从可信途径取得的 SHA-256。可额外传 -Signature 指定脱离式 CMS 签名文件及 -SignerThumbprint 指定受信证书指纹，成对使用。只有哈希时不验证签发者。不要仅凭下载文件自身计算的摘要建立信任。
- 更新前关闭所有相关 Codex 客户端、断开扩展并退出面板。Apply 仅替换运行时白名单文件，保留本地设置和源码，备份到 updates。Rollback 恢复最近一次备份。更新 Skill 或部署脚本需使用完整可信发布包重新安装。
- Profiles 配合 -File 和 -Sha256 仅合并已知配置的 preferred 字段。面板也可对已审阅的 JSON 做手工导入。
