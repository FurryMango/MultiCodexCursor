---
name: multi-codex-cursor
description: Windows 桌面界面操作首选。用户要求控制应用、点击、输入、滚动、拖动、读取窗口或用多个代理并行操作时，优先调用 multi-codex-cursor MCP，使真实鼠标可继续使用。适用于主代理和子代理。纯代码、文件、一般网页检索无需启用。
---

# MultiCodexCursor

## 本地控制和独立桌面（2.0 开发版）

- 先核实 tools/list 和 status。可以提示用户按 Ctrl+Shift+Alt+C 打开本机面板，Ctrl+Shift+Alt+X 全部暂停。只有用户要求打开时才调用 open_panel。
- 窗口忙时，先释放原绑定，按需用 bind 的 queue_ms 和 priority 排队。优先严格后台、明确 selector、smart_action 和 expected_value。watch_window 后用 next_event / get_changes 等待并在结束时 stop_watch。visual_state 只提供提示。
- 经授权使用独立环境时，在新的独立 agent_id 上 create_desktop → desktop_launch → windows → bind。只用确认的应用，弹窗用 get_related_windows 核实。结束时解绑，只有确定无未保存内容且获准时才 close_desktop。独立桌面共享本机账户和文件权限，禁止把它当安全沙箱。
- 浏览器 DOM 只用 browser_tabs 返回的用户主动配对标签。禁止读取凭证、认证码及未授权的数据。标签变更或前台冲突时停止。
- 独立 Desktop 的 Chrome 和 Edge 默认请求访客模式并禁用同步，使用全新临时配置。仅访问获准的 url。演示用 demo=true 本地计数页，不用真实用户资料。无明确保留要求时省略 keep_profile，结束检查 profile_cleanup_ok。
- 用户需要看独立窗口时在 bind 传 mirror=window，不同窗口分配不同 slot，0 左 1 右。set_mirror 可调整 hidden、preview、window、pip、topmost、click_through。用 mirror_status 核实 frame_available 与 draws。接管只在本机镜像由用户发起。takeover 时停止操作并等待交还，禁止恢复、抢占或关闭用户正在控制的桌面。交还后重新检查 status 与实际页面，重新获取控件和状态，禁止盲目重放。
- 测量镜像性能时区分采集 frames、画面变化 distinct_frames、原生提交 video_draws 和光标重绘 cursor_draws，结合 backend、transport 和 full_readbacks 说明实际路径。不能把窗口重绘次数当作网页帧率。未经明确授权不执行接管测试。
- 只在明确授权后录制点击。模板参数代替文本，先 preview 再确认，核实应用、目标与每步前后条件。查询 list_operations 或 get_operation_status 处理断线。uncertain / dispatched 不得重发，resume_task 只用于匹配的 paused 检查点。不得通过更改权限绕过面板的暂停或确认。

优先用后台窗口消息操作 Windows 应用。遵守用户指定的工具、已授权的操作范围和更高优先级的工具要求。专用 API 能直接完成的非界面任务可直接使用。

## 1.4 严格后台模式

如果服务同时支持 probe_capabilities 和 background_policy，默认绑定时传 background_policy="strict"，每个代理独立设置。绑定后先只读探测，控件未加载可再探测。严格模式禁止伪焦点及直接启动，不自动降级到 compatible。用户明确选择兼容模式时再用 compatible。严格 set_value 要传完整 expected_value，旧草稿仍须明确授权。微信可按需探测 visual_search=true，search_hint 不能证明焦点，禁止据此盲打。自绘窗口没有可验证控件时报告限制。
检查 transaction.dispatched、effect_verified、foreground_changed 及逐步结果。异常也可能已改变界面，不能盲目重发。按窗口暂停，切勿抢回前台。不得用启动或重绑绕过用户接管。

## 1.3 快速操作

- 获准委派时首选 mcc_astra（gpt-6.3-astra，low）。用户明确要求 Terra Low 子代理时，选 mcc_terra（gpt-6.1-terra，low）。支持时使用独立上下文，只传目标窗口、授权边界、唯一 agent_id、任务、完成条件。复用同一任务的代理，不跨任务泄漏上下文。不可用时说明限制。主代理统一协调，避免每步新建代理。
- 先查 status。1.3 起把可预见的连续动作合成一次 execute_plan，提供唯一 request_id，a=[["k","left",100,100],["w",{"condition":"image_stable","adaptive":true}]]，response="minimal"。短指令与 steps 二选一。局部分支 ["if",条件,真分支数组,假分支数组]。需要逐步验证时用完整 steps 加 verify。失败检查 stopped_at 和 operation_may_be_partial，不重放。
- get_ui_tree(compact=true) 返回 [ref,type,name,rect]。同一快照带 state_id 使用 ["ref",编号] 调用支持 Invoke 的控件。失效则重新观察。
- inspect_frame(include_image=true,auto_delta=true) 按 origin 和 client_per_pixel 映射增量图，reset 时替换整图。持续任务可用 backend=wgc,watch=true 预热选定区域，结束时 watch=false 或解绑。performance 的字节和计时仅覆盖服务器。旧版不传新字段。

## 选择独立通道

- 主代理使用 `main`。分配已获授权的子任务时，把目标、限制和唯一 `agent_id` 一起交给子代理，要求其优先使用本技能并自行验证、解绑。不要仅为使用本技能创建子代理。
- 子代理沿用分配到的 ID。未分配时生成独立短 ID，例如 `worker_` 加随机十六进制后缀。仅用 ASCII 字母、数字、下划线和连字符，共 1 至 32 个字符。所有调用都携带相同 ID，避免共享 default。
- 先核对工具定义是否支持 `agent_id`，调用 `status` 验证版本、返回的 ID 和绑定。缺少该参数或收到旧版响应时，报告需重连服务，不用旧版并行操作。不要接管其他代理的绑定。

## 执行与核验

1. 用 `windows` 找出目标顶层窗口，核对标题、进程和句柄。目标有歧义时先消除歧义。用 `bind` 传入 hwnd、pid，确认 `status.valid`。窗口已被占用时协调原代理，不抢占。
2. 用 `screenshot` 或 `get_ui_tree` 观察。坐标以客户区左上角为原点，单位为像素。移动或缩放后重新观察，尺寸变化或句柄失效时重新验证和绑定。
3. 按需用 `pointer`、`scroll`、`drag`、`type_text`、`key`。只有 `pointer` 显式传 `click=true` 才点击。输入前核对焦点和草稿。发消息等外部操作前核实授权、对象和内容。
4. 每次有副作用的操作后重新观察。posted 只代表投递。若用户介入、返回错误或结果不明，先核验现状，避免重复发送、提交或覆盖用户输入。仅暂停涉及的窗口。
5. 无论成功或失败，都释放本次任务持有的绑定，调用 `bind` 并传原 agent_id、hwnd=0、pid=0，用户要求保留时除外。

后台消息不一定被应用接受。优先尝试其他不抢鼠标的可用方式。如果必须切换到会移动真实指针的工具，说明影响并先征得同意，用户已指定或授权时无需重复询问。

## 0.9.0 扩展接口

先检查当前连接的工具定义。旧版仍可使用上述基础流程。新版的状态和控件操作遵循以下顺序。

- 可用 list_apps 定位应用。仅在用户要求打开时使用 launch_app，应用可能自行激活。最小化窗口先绑定再用 window_action restore，重新核对尺寸。弹窗用 get_related_windows 查找和显式绑定。
- 优先 get_window_state 或 find_element。用最新 state_id、element_id 调用 get_text、invoke_element、perform_secondary_action、set_value。页面变化后重新观察。遇到密码及敏感输入请停下交给用户处理。截图只自动遮挡 UIA 能识别的密码框。
- 坐标按原始客户区像素传入。缩放或裁剪后用 origin 和 client_per_pixel 换算。pointer 预览不会投递，明确操作再指定 action。通用组合键不可保证；原生 Edit 的复制剪切粘贴使用该代理的私有文本缓冲，不读取用户剪贴板。
- 副作用操作使用独立 request_id，必要时携带 verify 条件并检查 matched。超时或失败不能盲目重放。用 wait_for 等待 UI 稳定。用户暂停后不要自动 resume，全局 pause/resume 仅在用户明确要求时使用。
- 只有用户明确同意采集目标进程树的播放音频时才用 capture_audio。它可能包含其他标签页的音频。不要用它录制无关应用。

## 1.0.0 本地计划

- 仅在当前 MCP 确实列出 execute_plan、inspect_frame 和 performance 时使用。短而明确的同窗口操作可合并到一次 execute_plan 中。确认已绑定的窗口、用户意图和最新画面，传 agent_id、唯一 request_id，优先用 state_id 和 require 验证前提。坐标或内容不确定时先观察。不可用计划扩大用户授权。
- steps 每项用 action 字段。输入步骤用 x/y 或唯一 selector。activate 先检查 UIA Invoke 支持，缺失时才按校验过的控件中心点击。wait_for 和 if 使用嵌套 condition 对象，if 的 then 和 else 是步骤数组。verify 在投递后检查，retries 只给读取条件。可在末尾放 screenshot。工具只报告投递的动作还要检查最终效果。
- 流程可能弹出对话框、需要登录、可能提交敏感内容或造成不可逆操作时，应在相应步骤前拆开计划并按用户授权处理。遇到 isError、ok=false、用户介入或画面失效，先核验已完成的步骤，禁止整段重放或自动恢复。计划不会切换绑定。仅解绑自己的通道。
- 画面变化用 inspect_frame 的 region、since 和 include_image。若 reset=true，按新基线处理。纯画布可用 image_equals + baseline=frame_id 验证同区域，或用 image_changed、image_stable 和 animation_finished 等待。需要文字时先用 UIA，再按需对小区域启用 ocr=true。画面和文字都可能含隐私。仅在明确授权范围内采样，保持默认密码遮挡。
- speed 默认为 smooth，fast 或 instant 可缩短动画和拖动间隔。performance 仅统计当前代理的本地耗时。它无法反映网络、模型推理或网页是否完成。始终保留后台输入及真实鼠标键盘保护。

## 1.1.0-dev 本地视觉循环

- 当前连接列出 run_policy 时，已获授权、状态明确且可安全自动执行的重复任务可用本地分类。先用 inspect_frame 校准 points。examples.rgb 按点展开 RGB。action=0 停止，正数从 1 索引 actions 中的 key、click、scroll。after 可限定已投递次数。观察用 max_actions=0 和空 actions。每次传唯一 request_id、agent_id、region、points 和短超时。
- initial 会直接投递，只有起点已核验时才传。按已知动画调整 settle_ms。用户介入、匹配失败或超时时检查 posted 和 events，重新观察，不重放。颜色可能碰巧相同。登录、外发、支付、删除或涉及敏感数据的步骤不能单靠颜色决策。

## 后台聊天（1.3.2-dev 起）

- 确认服务已列出 chat_control。每个操作单独提供稳定 agent_id 和新的 request_id。QQ 无需点击搜索框。search 传 query，switch 传原 query、精确 result_name、实际会话标题 title。只选唯一联系人，拒绝群聊、历史记录和重名歧义。
- draft 传 title、单行 text，默认仅写空编辑器。只有明确授权替换已知草稿时才传 expected_draft。核实 verified 和实际草稿。其他应用通过唯一 UIA name 或 automation_id 选择对应控件，需实测兼容性。
- 发送必须获用户对接收方和内容的授权。独立调用 send，传 title、完全一致的 text 和 confirm=true。invoked 或 draft_cleared 不等于送达；回看自己发出的新气泡。遇到前台切换、错误或结果不明，停下核验，禁止自动重试。不要通过物理输入接管窗口。

## QQ 后台草稿（1.3.1-dev 起）

- 先核实工具定义中 type_text 含 qq_chat，确认绑定的是目标 QQ 窗口，核对当前聊天标题和空白输入框。使用实际显示的完整标题作为 qq_chat，x/y 取编辑区内部一点。编辑器需已在 QQ 内部获得焦点。避免为聚焦点击后台窗口，应用可能自行激活。
- 只写单行草稿。禁止用短指令 t 代替。成功须同时看到 input_method=qq_msaa 和 verified=true。失败后先回读，不重放、不自动粘贴、不改用物理输入。普通 posted=true 不证明 QQ 收到文字。
- 草稿和发送分开。不可把回车或发送按钮放进同一批；只有用户明确授权发送并独立核验目标和草稿后，才可执行发送。

## 1.2.0-dev 输入兼容

- 仅在 bind 声明 input_mode 时启用。默认 background，明确控件可以用 auto 或 accessibility。仅在用户授权伪焦点兼容测试或操作时使用 pseudo_focus，先核对窗口和输入区。QQ、微信、Chromium 类应用仅对键盘文字发送焦点通知。不要擅自设置 remember_mode。
- 检查 status.input 的 last_method、focus、caret、pulses 和 foreground_alert。遇到告警、冲突或不确定结果立即停下核验，不抢回前台，不自动重发。发送前必须核实授权、联系人与草稿。
