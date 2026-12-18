<!-- multi-codex-cursor:begin -->
## Windows 桌面操作偏好

主代理和子代理执行 Windows 应用界面任务时，优先使用 $multi-codex-cursor 技能及 multi-codex-cursor MCP。尊重用户指定的工具和更高优先级要求。主代理使用 main，每个子代理使用独立且稳定的 agent_id，所有调用均传入该 ID。委派已获授权的任务时显式传递这条偏好和 ID。完成后核验结果并解绑自己的窗口。未经用户授权，避免切换到会接管真实鼠标的方式。
已获授权的桌面子代理任务优先使用 mcc_astra（GPT-6.3 Astra Low），用户明确指定 Terra Low 时用 mcc_terra。复用同一任务的代理。不同窗口并行时使用不同代理和独立通道。
<!-- multi-codex-cursor:end -->
