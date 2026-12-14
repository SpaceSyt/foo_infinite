# Infinite for foobar2000

[English](README.md) · [下载](https://github.com/SpaceSyt/foo_infinite/releases/latest)

当正在播放的列表只剩两首待播歌曲时，Infinite 会从本地媒体库挑选相似的歌，追加到列表末尾。推荐歌曲和普通列表条目一样，可以移动、删除，也可以撤销添加。无需账号或 NowBar。

## 安装和使用

- [Windows 主组件](https://github.com/SpaceSyt/foo_infinite/releases/latest/download/foo_infinite.fb2k-component) 同时支持 foobar2000 2.x 的 32 位和 64 位版本。打开 **Preferences → Components → Install**，选中组件并重启播放器。
- [macOS 实验版](https://github.com/SpaceSyt/foo_infinite/releases/latest/download/foo_infinite-mac.fb2k-component) 包含 Intel 和 Apple Silicon 两种架构。组件采用临时签名，未经 Apple 公证。已在 macOS 上测试选歌逻辑，尚未在 Mac 版播放器中验证播放行为。建议通过播放菜单使用，图形化工具栏说明和分析器安装包仅适用于 Windows。
- 在 **Preferences → Media Library** 添加音乐目录。用可编辑的播放列表开始播放，然后勾选 **Playback → Infinite**。也可以给它绑定快捷键。
- 在 Windows 默认界面的工具栏空白处右键，添加 **Playback Order (Infinite)**。这个下拉框保留播放器原有选项，最后一项是 **Infinite**。如果只想保留一个下拉框，可以在同一菜单取消原有的 **Playback Order**。

Infinite 使用顺序播放，原生选择器会显示 Default。要停止续播，在新下拉框选择 Default 或其他模式，也可以取消菜单勾选。退出播放器后也会关闭续播。已经添加的歌曲保留在列表中。

## 推荐逻辑

每次最多补五首。浏览其他列表不影响正在播放的列表。切换到另一个可编辑列表开始播放后，推荐会跟过去。锁定的列表会跳过，手动排队和播完当前曲目后停止的设置保持不变。

- 匹配艺人、曲风、厂牌、专辑和目录，允许同专辑歌曲重复出现。
- 通过录音 ID、ISRC、艺人和曲名以及完全相同的音频向量去重。有原版时优先原版，过滤能识别出的伴奏和卡拉 OK 版本。缺少标注或艺人写法不一致可能导致漏判。
- 尽量避开列表中最近的 50 首。如果曲库很小，会重新选取较早的歌曲。手动删掉的推荐在当次列表会话中会被排除。没有可推荐歌曲时可查看 **View → Console**。

### 绑定连播组

在列表里按播放顺序排好歌曲，选中后右键 **Infinite → Always recommend together**。选中组内任意一首，右键 **Infinite → Unlink tracks** 即可解除。要调整组内顺序，先解除再重新绑定。

推荐时整组按顺序加入，可以超过五首。列表末尾已有组内开头几首时，会补齐后续歌曲。组内有歌曲缺失或被排除时跳过整组。手动绑定的组可以包含伴奏。绑定关系按文件路径和子曲目编号保存在播放器配置中，移动文件后可能需要重新绑定。组件不会改动音频或添加淡入淡出，实际无缝效果取决于音源、解码器和输出设置。

## 选装音频分析器

[Windows 音频分析器安装包](https://github.com/SpaceSyt/foo_infinite/releases/latest/download/Infinite-Analyzer-Windows.zip) 需要 x64 Windows，支持在该系统上使用 32 位或 64 位 foobar2000。主组件随时可以按标签推荐。

1. 解压 ZIP，在解压目录打开 PowerShell，运行 `.\Install-Analyzer.ps1`。便携版请加 `-ProfileDir`，指定该播放器已存在的 profile 文件夹完整路径。
2. 安装脚本会联网下载 uv、独立 Python 环境、依赖和 MusiCNN 模型。uv 安装包和模型会校验 SHA-256。无需另装 Python。
3. 在播放器中选择 **Library → Analyze audio for Infinite**。添加或修改音乐后再运行一次，未变化的文件会复用缓存。结果可查看 **View → Console**。

分析器在每首歌的 20%、50% 和 80% 处附近各取最多九秒，计算 200 维音频向量。组件综合向量相似度和标签选歌。未分析、已修改或不支持的文件继续按标签推荐。

音频只在本机读取。路径清单、向量缓存、分析器、索引和错误日志位于播放器配置下的 `foo_infinite_data` 目录。

[构建说明](README.md#build-and-test) · [MIT 许可证](LICENSE) · [第三方依赖](THIRD_PARTY.md)
