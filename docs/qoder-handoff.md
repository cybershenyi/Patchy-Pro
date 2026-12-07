# Patchy Pro 交接给 Qoder

本轮正式版本为 1.48.64。后续开发、验收和发布由 Qoder 接手。维护分支为 `ikun2027/Patchy-Pro:studio`，上游为 `SethRobinson/Patchy` 的 v1.48。正式包和校验值见 [GitHub Release](https://github.com/ikun2027/Patchy-Pro/releases/tag/studio-v1.48.64)。

## 从哪里接手

- [双语发布说明](releases/studio-v1.48.64-zh-CN.md)和[功能清单](studio-feature-inventory.md)记录发版内容与计数口径。README 的两种语言和 GitHub About 都按功能清单更新。
- HiAPI 已由用户确认可用。客户端优先自动上传本地参考图，上传时使用裸 Base64。已有直链也可选填。本地测试使用模拟服务，请保留请求、轮询和下载三段用例。
- [发牌手美术库](https://www.figma.com/design/OaRZvu5ugqO5tp7ER9rMaN/?node-id=117-1378)保留四套中转站卡面、正面花边和默认合影。内置服务沿用各自头像，自选角色或本地卡面为席位显示设置。
- macOS 的测试入口在 `tests/studio/action_roundtrip.cpp`。优先复测字符面板七种对齐、文字编辑边界、OneStep 右键连切、宽窄欢迎页和导出色域。Windows 包为 x64 便携版，兼容层测试不能覆盖 Windows 原生输入法和多屏显示。
- 智能对象裁切的透明边缘已有样例和变换回归。用户截图中沿右边缘贯穿的竖线仍需用原 PSD 对照。先确认原图边缘透明度、变换矩阵和父文档缩放，再判断是否同一问题。
- 重新接回 Codex 时，以远端 studio、最新正式标签和本清单为准，核对 Qoder 后续提交及待测事项。

## 本机项目记录

移动盘「Codex开发/开发文档/Patchy Pro」保存了 85 项历史审查、逐版验收、最近两天清单和周复盘。发布脚本及验证日志在源码同级的 work/release64、work/win11。测试密钥使用系统钥匙串。
