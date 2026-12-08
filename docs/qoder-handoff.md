# Patchy Pro 交接给 Qoder

本轮正式版本为 1.48.68。下一阶段由 Qoder 接手开发、验收和发版。维护分支为 `ikun2027/Patchy-Pro:studio`，上游为 `SethRobinson/Patchy` 的 v1.48。正式包和校验值见 [GitHub Release](https://github.com/ikun2027/Patchy-Pro/releases/tag/studio-v1.48.68)。

## 从哪里接手

- 发布说明有[中文](releases/studio-v1.48.68-zh-CN.md)与[英文](releases/studio-v1.48.68-en.md)。从远端 `studio` 或 `studio-v1.48.68` 开始，先核对两端构建和 GitHub Release。
- 发牌手界面在 `src/ui/openai_images_dialog.cpp`。保持主图、状态和操作行对齐，覆盖单张、2 至 4 张、浅色和深色主题。关闭并重开同一文档、同一操作的发牌手时保留上一轮结果和当前选图。单人发牌无名次。
- HiAPI 路由在 `src/ui/openai_images.cpp`。Grok Image 2.0 使用单个 `image`，多图席位使用 `grok-imagine/image-to-image` 的 `image_urls`，画布先上传，之后按顺序上传附件。默认实测入口是 `patchy_studio_action_test --check-hiapi`，它使用模拟网络验证上传、请求、轮询及下载。
- [发牌手深色稿](https://www.figma.com/design/OaRZvu5ugqO5tp7ER9rMaN?node-id=75-147)、[浅色稿](https://www.figma.com/design/OaRZvu5ugqO5tp7ER9rMaN?node-id=77-10)和[角色素材库](https://www.figma.com/design/OaRZvu5ugqO5tp7ER9rMaN?node-id=75-10)均在同一文件。加载动图风格记录在移动盘项目开发文档。
- 小米 MiMo 正面花边使用 `resources/model-portraits/front-mimo.webp`，与现有头像、卡背共用一套橙金配色。发牌手复用现有的透明装饰层加载方式。
- 文字替换的回归入口是 `patchy_studio_action_test --check-faux-bold-replacement`，覆盖 IME、键盘和剪贴板。在 `src/ui/main_window.cpp` 的 `InlineTextEdit` 中读取被替换选区的起始字形格式。
- macOS 的测试入口在 `tests/studio/action_roundtrip.cpp`。优先复测字符面板七种对齐、文字编辑边界、OneStep 右键连切、宽窄欢迎页和导出色域。Windows 包为 x64 便携版，兼容层测试不能覆盖 Windows 原生输入法和多屏显示。
- 智能对象裁切的透明边缘已有样例和变换回归。用户截图中沿右边缘贯穿的竖线仍需用原 PSD 对照。先确认原图边缘透明度、变换矩阵和父文档缩放，再判断是否同一问题。
- 重新接回 Codex 时，以远端 studio、最新正式标签和本清单为准，核对 Qoder 后续提交及待测事项。

## 本机项目记录

移动盘「Codex开发/开发文档/Patchy Pro」保存了 85 项历史审查、逐版验收、最近两天清单和周复盘。本版发版脚本和验证日志在移动盘工作区的 `codex-brush-qa-build/qa/ship-68`，Windows 构建目录在 `work/win11`。测试密钥使用系统钥匙串。
