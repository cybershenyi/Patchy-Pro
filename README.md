# Patchy Pro

Patchy Pro is an open-source PSD editor built on [Patchy](https://github.com/SethRobinson/Patchy) for macOS and Windows. It supports Chinese and English and is designed to make everyday Photoshop workflows less repetitive, with practical ideas from other creative tools and features built for PSD work.

Patchy Pro 是基于开源 Patchy 的中英双语 PSD 编辑器，适用于 macOS 和 Windows。它把常见的 PS 繁琐操作做得更顺手，吸收其他创作工具的好用设计，也为 PSD 工作流做了自己的改进。

[Download for macOS and Windows / 下载](https://github.com/ikun2027/Patchy-Pro/releases) · [中文功能清单](docs/studio-feature-inventory.md) · [本版更新日志](docs/releases/studio-v1.46.50-zh-CN.md)

## At a glance / 功能总览

| What slows you down / 常见痛点 | What feels better / 顺手之处 | Feature / 功能 |
| --- | --- | --- |
| Compare AI edits one model at a time / 多模型改图要来回切换 | Send one prompt and compare outputs side by side / 一次发给多个模型，并排挑结果 | **Model Dealer / 发牌手** |
| Retype text from screenshots / 截图文字要手动重输 | Click recognized words, drag across phrases, or edit recognized text on canvas / 点词、框选复制，也能在画布上改字 | **Big Bang OCR / 大爆炸与究极大爆炸** |
| Switch PSDs just to move a layer / 跨工程复制图层反复切标签 | See open projects as cards and transfer layers directly / 看缩略图找工程，直接把图层拖过去 | **OneStep 项目栏** |
| Export and then hunt for the output / 导出后还要翻目录找成品 | Drag out the exported image, rename related files, or reopen the recent PSD / 成品可直接拖出，关联文件可改名，也能快速回到 PSD | **Quick export and archive / 快速导出与归档** |
| Rebuild the same workspace on another computer / 换电脑后重新配置布局 | Move shortcuts, actions, and workspace layouts together / 快捷键、动作与布局可集中迁移 | **Workspace backup / 工作区备份** |

![Model Dealer model cards / 发牌手多模型卡片](docs/releases/images/147-dealer-deck.png)

| Compact picker in light and dark themes / 浅色与暗色取色器 | OneStep portrait preview / OneStep 竖图预览 |
| --- | --- |
| ![Light and dark picker / 取色器主题切换](docs/releases/images/150-picker-themes.gif) | ![Taller portrait preview / 竖图原比例预览](docs/releases/images/150-onestep-portrait.png) |

**Install / 安装** — On Apple silicon, open the DMG and drag Patchy Pro to Applications. The beta uses local signing and has no Apple notarization. On Windows x64, extract the complete ZIP before running `patchy.exe`.

Apple 芯片的 Mac 打开 DMG 后将 App 拖入「应用程序」。本测试版使用本地签名，尚未经过 Apple 公证。Windows x64 请完整解压 ZIP 后运行 `patchy.exe`。

<details>
<summary>More screenshots / 更多界面演示</summary>

![Switch built-in watermark templates to English / 切换英文水印预设](docs/releases/images/150-watermark-language.gif)

![Selection tools on canvas / 画布选区工具](docs/releases/images/selection-mist-light.png)

</details>

## 本版更新

- AI 生图创作台、统一 API 账户与发牌手布局。
- 紧凑取色器、圆角锚点和一键切换英文水印预设。
- OneStep 长图缩略图和双击项目名称重命名。

[查看中文详细更新日志](docs/releases/studio-v1.46.50-zh-CN.md) · [往期版本](https://github.com/ikun2027/Patchy-Pro/releases)

## 欢迎页与声音

欢迎页的三个图标可以打开项目仓库、作者的小红书和 B 站主页。单击本版配图可打开大图。底栏可分别打开白噪音与在线音乐，白噪音支持最多三路独立音量混音。

## 选区与文字浮窗

圈出选区后，浮窗提供 AI 生成式填充、AI 移除和内容识别填充。切换到文字工具并选中文字图层，可以就地调整字体、字号、颜色和对齐。两种浮窗都支持拖动和固定位置。 画布右上角的 AI 助手从标尺下方展开。

![浅色主题的选区浮窗](docs/releases/images/selection-mist-light.png)

![暗色主题的文字浮窗](docs/releases/images/text-mist-dark.png)

## 工作区与备份

首次启动采用「作者推荐」双栏。在「首选项 → 工作区」或「窗口 → 工作区」可切换基本功能、动感、绘画、摄影、图形和 Web。各工作区单独记住调整。 图层、通道和路径的标签可横向拖动，也可从右键菜单左移或右移。

![欢迎页功能预览布局参考](docs/releases/images/update-panel-feature-preview.png)

「首选项 → 备份与迁移」可按类别导出快捷键、工作区、录制动作和应用及工具设置，也可一键导出。换机后导入备份，重启生效。

![发牌手工具栏图标](src/ui/icons/poker-dealer.png)

- **发牌手**在 OneStep 左侧，AI 图像工具面板也有同一枚扑克牌图标。打开任一入口即可选择参评模型。
- **动作面板**支持右键重命名。选中多个动作后点底部文件夹即可建组，也可把动作拖入已有分组。
- **文档计时**显示本次打开或创建时刻与前台编辑时长。每完成一步点「打点」，点计时数字可查看各段用时。
- **导出前预览**可检查全部元数据，修改相机、镜头、经纬度、编辑时间和 DPI。可以用机型预设填写相机信息，也可选择保留文档配置或导出为 sRGB、Display P3、Adobe RGB。

## 画布右上角的 AI 助手

打开一张照片，点击画布右上角的 **AI 助手**，或「锐评照片」，选择整幅图或当前选区，再在评价面板点击「开始评分」。选择支持图片输入的模型并配置自己的密钥后，助手会把当前画布预览发给该模型。点评返回时，动画揭晓 1 至 10 分的摄影评分，并列出第一观感、优点、短板和下一次拍摄时可以尝试的调整。

![照片评分功能示意](docs/releases/images/photo-score.png)

## AI 图像工具与发牌手

使用自己的 API 密钥连接服务，生成费用由所选服务商收取。

- **圈一处，改一处。** 在画布旁的浮条或右侧面板发起填充、移除和编辑。提交后可以继续圈下一处，每组保留选区、提示词和返图，点缩略图就能回到原处改词重试。
- **分别控制修改与参考范围。** 选区扩展给蒙版融合留出余量，周围参考范围决定模型能看到多少背景。缩略图实时显示两者的边界。未选中位图图层时，也能从可见合成图取样。
- **一份提示词，多个模型。** 发牌手支持 OpenAI、火山方舟·豆包 Seedream 和兼容服务。共用提示词与参考图，各模型独立设置出图数量、参考范围，可单独取消或全部取消。发送倒计时默认 3 秒，可设为 2 至 5 秒或关闭。
- **在画布上挑结果。** 点击候选图即可原位比较，也可多选并插入独立图层。局部返图支持自动对齐、蒙版融合，以及可编辑的智能对象、高斯模糊和 USM 锐化。
- **任务记录。** 查看提交时间、耗时、返回尺寸、用量及参考费用，OpenAI 费用附人民币估算。可以删除整组任务及其输出图层，Mac 可通过钥匙串记住服务密钥。

![发牌手中文界面，左侧显示选区，中间并排展示模型卡片，下方共用参考图与提示词](docs/images/studio-overview/dealer.png)

## 大爆炸、审稿水印与欢迎页

- **大爆炸（Big Bang）**　在顶部工具栏识别图中文字，点击复制一个词，或拖过多个词一起复制。想挑单个字时，可把词块再拆开。
- **审稿水印**　在工具栏用印章按钮切换导出水印，点「水印设置」调整模板、墨色和角落标记。导出前可以对照原图检查水印效果。
- **欢迎页**　可查看暂存盘占用和可用空间。固定常用文件夹，直接浏览子目录和当天归档的 PSD／PSB。切回画布处理图片，再回欢迎页时，各浏览区会记住自己的视图、缩略图尺寸和高度。

![工具栏上的大爆炸、水印开关和水印设置](docs/images/studio-overview/toolbar.png)

| 大爆炸 · 识别后逐词复制 | 审稿水印 · 在照片上预览模板 |
| --- | --- |
| ![海报文案拆分成可复制的词块](docs/images/studio-overview/big-bang.png) | ![在水印设置中检查样稿和调整模板](docs/images/studio-overview/watermark.png) |

![欢迎页展示最近文件、当天归档与固定的设计素材文件夹](docs/images/studio-overview/welcome.png)

## 导出后直接拖走

**F12** 按源图格式快速导出，重名自动编号。照片从画布抬起，飞到右上角缓慢飘动；鼠标移入时停住并放大。按住照片可把实际文件拖到微信、访达或其他窗口，也可点「查看预览」「进入文件夹」或关闭。

**F10** 按日期归档 PSD、导出图片，成功后关闭文档，同样提供可拖动浮窗。两种快捷键共用「导出前预览」设置的图片目录，PSD 归档目录可单独指定。支持完成提示音和默认元数据策略。

![快速导出实录：山景从画布抬起，在右上角停靠，悬停后显示文件操作](docs/images/studio-overview/quick-export.gif)

## 组件、自动布局与快捷键

在图层面板多选文字、形状或图层组，右键选「创建组件」。选中母版后点「创建实例」。双击母版缩略图编辑内容，按 ⌘S 更新实例。双击实例可单独替换文案或颜色，再从「组件」菜单选择「推送内容到母版」「恢复母版内容」或「解除实例关联」。横向自动布局可让按钮随文字伸缩。欢迎页可以预览「超好用的推荐快捷键」与默认键的逐项差异，再决定是否切换。[1.46.42 图文更新日志](docs/releases/studio-v1.46.42-zh-CN.md)

![欢迎页快捷键方案中的逐项改键对照](docs/images/studio-overview/recommended.png)

![组件与实例操作](docs/images/studio-overview/component.png)

## Figma 式形状与文字编辑

| 功能 | 可以做什么 |
| --- | --- |
| 填充与描边 | 叠加多层纯色、渐变和图片，逐层调透明度、显示或移除。新形状默认跟随前景色；打开 HSB 拾色器即可在画布吸色。 |
| 画布渐变 | 实时调色，拖端点旋转或伸缩，拖线段平移，拖色标改变过渡位置。 |
| 图片填充 | 支持填满、适应、裁剪、平铺，可微调曝光、对比度、饱和度等七项参数。 |
| 形状与路径 | 可分别调整四角半径、描边位置、粗细与虚线；工具栏和属性面板都能执行四种布尔运算。路径选择支持当前图层或所有图层。 |
| 文本尺寸与字体 | 自动宽度、自动高度、固定尺寸随时切换。浮窗、字符与属性面板统一搜索字体，点入全选，候选最多 20 项。浮窗可改字号、颜色和对齐。 |
| 中文排版 | 调整缩进、段距、七种对齐方式、中西文间距、行首行尾禁则、标点挤压与溢出。文字可从画布取色，也可复制 HEX；文档与文字单位可分别设置。 |
| 批量改字 | 多选文本图层可粘贴同一份文案。图层名跟随文字更新，手动命名后保留自定义名称。 |

## 其他定制功能

- **图层与变形**　跨工程拖放图层，或勾选多个工程原位复制；可复制 SVG。移动工具提供左右旋转、变形预设和可调网格。
- **动作与备份**　录制、续录、组合回放编辑动作，可记录图层选择、工具切换与样式操作。键盘直接录入快捷键；布局、快捷键和动作可一起备份、恢复。
- **裁切与缩放**　裁切默认保留框外像素，可选删除或填充。移动工具可显示变换控件，按住 Shift 临时切换比例锁定。
- **选区与局部处理**　按 L 使用选区画笔涂抹增减，可保存笔刷预设；内容识别填充可编辑取样区并预览。按 Shift + F11 可创建带可编辑蒙版的 JPEG 压缩副本。
- **调色大师**　在一个可剪贴的调整图层里控制白平衡、自然饱和度、色相／饱和度、亮度／对比度，保存 PSD 后可继续编辑。
- **印前与审稿**　一键设为 300 像素／英寸并保留像素尺寸。
- **文件命名**　Mac 可根据图片中的标题与关键词建议文件名。
- **工作区**　可选 Photoshop 式或 Figma 式属性面板，左右侧栏独立调宽或折叠。支持界面缩放、单双列工具栏、滚轮微调、文档标签改名；Mac 标题栏可直接切换主题和缩放。
- **存储与性能**　暂存文件和恢复副本可指定磁盘；状态栏显示文件大小、暂存占用、可用空间及进程 CPU、内存用量。

[分支功能清单](docs/studio-feature-inventory.md) · [1.46.42 详细更新日志](docs/releases/studio-v1.46.42-zh-CN.md)

## 项目来源

感谢原作者 **Seth A. Robinson** 和所有贡献者。Patchy 提供了 PSD 编辑、绘图和扩展能力，本分支在此基础上定制中文工作区与日常修图流程。[原版 Patchy](https://github.com/SethRobinson/Patchy) · [MIT 许可证](LICENSE) · [第三方组件声明](NOTICE-THIRD-PARTY.md)
