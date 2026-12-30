# TwincleStarKnightsPlayer — Daily Stage MVP

## 交付范围

本补丁以会话中粘贴的 `main.cpp`、`clst.cpp`、`sfml_main_window.cpp/.h`、
`mf_media_player.h`、`adv.h`、`win_text.h/.cpp` 和 CharaScenario1004003 的 grid 0
指令摘录为依据。它不是完整仓库或已编译的 EXE。

新增四个 header-only 模块；原 CG 播放分支只在启动时增加模式选择。
不修改 CG 的 `ReadScenarioFile`、`CSfmlMainWindow`、Spine 库和 MF 后端。
不增加 SFML Audio 或其他第三方库。

**验证边界：** C++17 纯指令分类/游标核心已用 g++ 编译并通过测试，
与独立 Python 参考轨迹逐行一致。真实 Windows 工程、SFML/Spine wrapper
实现、MF 实现、完整剧情及游戏资源未提供，因此未在 MSVC 上编译完整程序，
也未验证真实立绘、音频并发或演出效果。`tests/run_windows_tests.ps1` 是
供本地执行的真实 JSON/文件路径测试，不是已执行的测试报告。

## 1. 安装补丁

1. 解压本 ZIP 到任意目录；先备份或提交你的原仓库。
2. 在解压目录打开 PowerShell，运行（修改为实际仓库根目录）：

   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .\apply_mvp.ps1 -ProjectRoot "D:\TwincleStarKnightsPlayer"
   ```

   脚本检查 `src/main.cpp` 的两个锚点和现有同名头文件，
   复制四个头文件并插入入口；修改前备份 `src/main.cpp.mvp.bak`。
   重复执行不会重复插入。若已有不同的同名头文件，默认拒绝覆盖。
   `-Force` 只在你确认已备份同名头文件后使用。
   脚本未在本环境的 PowerShell 中运行；已检查其锚点逻辑。

3. 或手动复制 `src/daily_*.h` 到原仓库 `src/`，在原 `main.cpp` 添加：

   ```cpp
   #include "daily_stage.h" // after sfml_main_window.h
   ```

   在 `if (selectedFolderPath.empty())return 0;` 之后添加：

   ```cpp
   if (daily::chooseAndRun(selectedFolderPath)) return 0;
   ```

   `patches/main.cpp.patch` 是针对粘贴版 main.cpp 的 unified diff；
   实际文件缩进不同可用上述手动方法或脚本。
   `replacement/main.cpp` 是粘贴版的完整替换文件，仅在确认没有其他本地修改时使用。

4. 用原有 Visual Studio 工程编译，建议 `Release | x64`，保持原 SFML 3.x、
   spine-cpp 及 nlohmann/json 依赖。新增代码要求 C++17 或以上。
   四个头文件通过 main.cpp 编译，无需将其加入 `.vcxproj` 的 ClCompile。
   如希望在 Solution Explorer 中显示，可手动 Add Existing Item。

   ```powershell
   msbuild "你的原有解决方案.sln" /p:Configuration=Release /p:Platform=x64
   ```

   保留原 MF 链接设置、DLL、setting.txt、字体设置和运行目录。
   不需要新增 `sfml-audio.lib`。

## 2. 使用

- 按原程序方式选择 `AssetBundles/Stills/st_<ID>` 文件夹。
- 启动对话框：Yes = 日常；No = 原 CG（默认）；Cancel = 退出。
- 日常章节菜单按数字键 1–4 或点击章节。分别对应 grid 0–3。
- 日常窗口：左键、Space、Right 翻页；A 切换自动播放（默认关闭）；
  Esc 或关闭窗口返回章节菜单。关闭章节菜单退出。
- 自动播放在一页显示至少 2 秒且语音结束后继续；无语音也可自动播放。
  120 秒语音保护超时用于防止异常解码导致自动模式卡死。
- Wait/Fade 的阻塞时间内不接受翻页；Spine 和音频继续更新。
- EndScenario 或行列表结束时停止音频，保留最终画面并显示 Finished。
- 原 CG 模式保持原有快捷键、动画同步和 `.back()` 解析行为。

## 3. 资源布局

```text
GameRoot/
  Adventure/ImportChara/CharaScenario1004003.book.json
  AssetBundles/
    Stills/st_1004003/...
    Characters/HighQuality/...
    Adventure/BackGrounds/...
    Sound/Bgm/...
    Sound/Se/...
    Sound/Voice/ImportChara/1004003/...
  daily_assets.json                # 可选，手工配置
```

脚本和语音目录由选择的 `st_<ID>` 推导；若语音目录名不完全等于 ID，
尝试原项目类似的唯一包含 ID 的子目录。`setting.txt` 中的 atlas/skel/voice/
sceneText 扩展名沿用。日常模式不要求存在语音目录，缺失语音不会阻止文本播放。

背景、BGM、SE 先按资源文件名或 stem 精确匹配（ASCII 大小写不敏感），
音频在专用目录找不到时再扫描 Sound。不会使用模糊相似度自动选择。
多个候选时记录并要求配置，避免错播。Spine 自动匹配 HighQuality 中
同名文件或目录，并要求唯一 atlas/skel 对；一对多或多对多需显式配置。
atlas 中引用的所有纹理页必须保持原有相对路径。

若背景/音频仍是 Unity bundle、加密或未解包格式，需要先使用你已有的
资源导出流程得到播放器可读的文件。MVP 不包含 Unity 解包器。
音频格式最终以原 CMfMediaPlayer/Windows Media Foundation 能解码为准。

## 4. 角色映射（重点）

你给出的摘录包含 `Sprite/STILL_001`、`Sprite/Title`，
但没有普通 Spine 角色的 Sprite 行。Tween 里的 `アポロ-制服3` 只能证明
这个字符串是 Tween 目标，不能证明它就是 Sprite Arg1 或实际资源文件名。

MVP 暂以 `Sprite.Arg1` 为实例键和资源查找键；
如不能直接匹配，请将 `daily_assets.example.json` 复制为
`GameRoot/daily_assets.json`，替换所有示例路径和键为实际值。
也支持在播放器当前工作目录放置该文件（GameRoot 优先）。
**示例路径是占位符，不要原样启用。**

```json
{
  "sprites": {
    "实际Sprite的Arg1": {
      "kind": "spine",
      "atlas": "Characters/HighQuality/实际目录/actor.atlas",
      "skel": "Characters/HighQuality/实际目录/actor.skel",
      "binary": true,
      "x": 320,
      "y": 0,
      "scale": 0.85,
      "layer": 20,
      "animation": "实际存在的待机动画"
    },
    "STILL_001": {
      "kind": "image",
      "path": "Adventure/实际目录/STILL_001.png",
      "layer": 10
    }
  },
  "backgrounds": {},
  "bgm": {},
  "se": {},
  "voices": {}
}
```

- 所有相对路径以 `AssetBundles` 为基准，也允许明确的绝对路径。
- `folder` 可以替代 `atlas` + `skel`，但该目录内须只有唯一一对同目录文件。
- `binary` 可覆盖从扩展名推断的骨骼类型。
- `x` 是逻辑舞台横坐标（0–1280）；不填则按角色插入顺序均匀分布。
- `y` 是在原 Spine wrapper 默认基准位置上的垂直偏移，不是脚底绝对坐标。
- `scale` 是 Spine skeletonScale；不同角色可能需单独校准。
- `layer` 越大越后绘制。默认图片 10，Spine 20；Title 单独覆盖在角色上。
- `animation` 是首次创建时的可选默认动画；脚本 SpineAnim 优先。
- 同一个 Arg1 重复 Sprite 时复用实例，不重新加载资源；更新 SpineAnim/AnimSpd。
- 每个不同 Arg1 独立创建 CSfmlSpinePlayer，支持多角色同时播放。
- 立绘版本必须与原 spine-cpp runtime 兼容。多套 atlas/skel 的组合立绘暂不支持。
- 原 wrapper 的坐标矩阵、是否允许多个实例共享 RenderTexture，
  需在实际源码/运行中验证。MVP 在原 calculateTransformMatrix 前叠加舞台平移，
  没有更改 wrapper 实现。

## 5. 指令语义

| 指令 | MVP |
|---|---|
| Bg | Arg1 背景资源，保持宽高比铺满舞台；缺失保留旧背景 |
| Sprite | Arg1 实例键；SpineAnim 第 8 列（0-based），AnimSpd 第 11 列；Title 使用 Text |
| SpriteOff | 指定 Arg1 移除实例；空 Arg1 清除全部 Sprite（MVP 假设） |
| CharacterOff | 指定 Arg1 移除 Spine 实例；空 Arg1 清除全部 Spine，保留背景及图片 |
| Bgm | Arg1 音乐资源，独立 MF 播放器循环 |
| StopBgm | Arg6 秒线性音量渐降（非阻塞）；若音量接口不可用则立即停止 |
| Se | Arg1 音效资源；独立播放器，最多 16 个同时存在 |
| FadeOut / FadeIn | Arg6 秒黑色遮罩渐变，默认 .35 秒；默认阻塞，NoWait 非阻塞 |
| Wait | Arg6 秒阻塞；默认 0 |
| HideMessageWindow / ShowMessageWindow | 隐藏/恢复对话框，不改变剧情游标 |
| 空 Command + Text/Voice | Arg1 说话人、Text 第 13 列、Voice 第 15 列；一行一页 |
| * 开头 | 标签，记录后线性继续 |
| EndScenario | 结束章节 |
| Tween / Selection / 其他 | 记录原始行并跳过 |

所有列索引均为从 0 开始。`rowIndex` 用于日志，执行顺序按 `rows` 数组，
不按 rowIndex 重排。短行安全访问；跳过首行表头、isEmpty、isCommentOut。
章节必须是 5-grid 格式，日常入口不读取 grid 4。

Title 作为临时标题覆盖层，在下一条普通对话或 SpriteOff Title 时清除。
Skin、SpineSubAnim、AnimCompType、复杂站位、PageCtrl、WindowType 未还原，
遇到非空字段时记录。Selection 仅跳过，不执行跳转或分支变量；
有真正分支的章节可能线性串线，属于已知限制。
Fade 遮罩覆盖背景、立绘、标题和对话框；状态提示仍可见。
音频渐变假定 MF 音量接口为 [0,1]；超出范围则立即停止。
Wait/Fade 时长限制 0–60 秒，非法参数使用默认值并记录。
不实现回退、Tween、选项、复杂转场、原版 UI 或资源缓存跨章节共享。

## 6. 测试

在解压目录运行：

```powershell
python .\tests\run_tests.py
```

需要 g++ 或 Visual Studio Developer Shell 中的 cl.exe。
测试使用真实摘录（31 条非表头行）及明确标记的合成样例，
C++17 核心游标与独立 Python 参考实现比较。合成样例中 EndScenario 后的
行不执行；评论行/空行在构造测试输入时过滤。它不测试实际 JSON loader、
SFML、Spine 或 MF。

应用补丁后，在 VS x64 Developer PowerShell 运行：

```powershell
.\tests\run_windows_tests.ps1 -ProjectRoot "D:\TwincleStarKnightsPlayer"
```

此测试使用原项目的 `deps/nlohmann/json.hpp`、`win_text.cpp` 和 Windows SDK，
测试真实 JSON loader、章节边界、过滤标记、资源路径及别名。
它创建临时空白资源文件，仅测试定位，不测试资源解码。
此 Windows 测试在交付环境未执行。

`tests/sample_excerpt.book.json` 只含你粘贴的 grid 0 摘录；
其他四个 grid 为表头占位。不能当作真实完整剧情使用。
`tests/synthetic.book.json` 为测试构造，不是原游戏数据。

## 7. 本地验收与故障排查

运行日志：播放器当前工作目录 `daily_stage.log`（UTF-8，追加）。
每条未知指令、缺失资源、未解码参数、标签都包含 grid/rowIndex 和原始行。
也会写入 Windows Debug Output。

建议先验证：
1. No 进入旧 CG，确认原功能不变。
2. Yes 选择 grid 0，确认背景、标题、Wait、Fade、文本和 BGM/SE。
3. 使用一套真实日常 Spine 资源，确认单角色可见，再测试双角色。
4. 验证语音与 BGM/SE 并发、章节退出时释放，以及自动翻页。
5. 测试 grid 1–3 的真实完整剧情。

如果编译或立绘定位失败，优先提供：
- `src/sfml-spine-cpp/sfml_spine_player.h/.cpp` 及其渲染依赖；
- `src/mf_media_player.cpp`（确认多实例 COM/MF 生命周期和音量语义）；
- `.vcxproj` 或实际 MSVC 第一条报错；
- 真正的普通角色 Sprite 行（含 17 列）及对应 HighQuality 文件名；
- `daily_stage.log` 中对应行。

本补丁没有修改你的本地文件；只有你执行安装脚本或手动复制后才会应用。
