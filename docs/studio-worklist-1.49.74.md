# Patchy Pro 1.49.74 集成验收

返回[共享需求与交接清单](studio-worklist.md)。

| 编号 | 状态 | 需求与验收 | 分支 |
| --- | --- | --- | --- |
| STUDIO-LOCAL-EDIT-HISTORY | 已实现，待构建验证 | 底栏只显示本次前台编辑用时，点击查看本机累计和逐次记录，保留打点。PSD/PSB 不新增计时元数据，旧字段及本机累计原样保留。验证同名文件隔离、另存和重命名策略、重复保存不重计及正常退出记录。回归：`--check-local-edit-history`、`--check-focus-tools`。 | `integration/studio-1.49.74` |
| STUDIO-TEXT-SPACING-UNITS | 集成验收 | 字符、段落、属性共用行距和字距输入。输入像素或相对字号百分比；验证百分比随字号更新、旧 PSD 打开排版不因新默认值改变、保存采用原生 Photoshop 单位。 | `integration/studio-1.49.74` |
| STUDIO-CANVAS-AI-LABEL | 集成验收 | 画布入口显示「✦ AI」，标题与无障碍名称不带「助手」，原交互保持。 | `integration/studio-1.49.74` |
| STUDIO-PSD-LOCAL-EDIT-HISTORY | 集成验收 | PSD/PSB 状态栏默认显示本次前台编辑时长，点击看累计和每次打开的记录。正常关闭和重新打开能延续本机记录，PSD 不写入新的计时元数据。 | `integration/studio-1.49.74` |
| STUDIO-DEALER-CARD-THEMES | 已实现，待构建验证 | 席位旁可导入本地文件夹、ZIP 或主动下载 HTTPS 素材包；预览后才保存来源，不自动换牌。右键按模型显示候选，预览后仅应用当前卡牌，保留手动导入和恢复默认。豆包 03 C 仍为默认，08 仅本机；小头像按模型区分，保留账户头像选择。回归：`ui_dealer_card_theme_menu_filters_and_previews_local_art`、`ui_dealer_small_avatars_use_model_ids_and_preserve_account_override`。 | `integration/studio-1.49.74` |
| STUDIO-ONESTEP-TILES | 已实现，待构建验证 | 双联、三联水平及垂直排列和网格下，将 OneStep 缩略图拖入高亮窗格。换入未平铺文档时旧文档回到标签栏；已平铺文档互换，同窗格无变化。检查其余窗格位置、未保存编辑、撤销记录、侧栏重排、图层复制，以及深浅主题拖入高亮。右键关闭文档及中键单击均沿用标签关闭确认，验证子 PSB 的取消和保存回写；底部 × 仍只收起侧栏。回归：`ui_one_step_document_drop_replaces_and_swaps_tile_slots`、`ui_one_step_thumbnail_close_uses_smart_object_save_confirmation`。 | `integration/studio-1.49.74` |
| STUDIO-LAYER-EFFECT-ORDER | 已实现，待构建验证 | 同一图层同时显示两组时，先显示图层样式标题和全部子项，再显示智能滤镜标题和全部子项。浅色、暗色及窄面板下检查排列与对齐；组内顺序、缩进、滚动、折叠、拖动、眼睛开关及画布合成行为保持不变。回归用例：`ui_layer_smart_filter_eyes_align_with_layer_style_eyes`。 | `integration/studio-1.49.74` |
