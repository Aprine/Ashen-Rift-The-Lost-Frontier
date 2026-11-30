# 0.38 单人标题界面

**单人游戏 [Enter]** 打开三槽存档选择。左上方的 **管理存档 [S]** 也能打开同一页。选档后在营地准备页选择战士或法师。

![以遗迹要塞为背景的单人标题界面](Images/title-menu-038.png)

**设置 [O]** 提供已有音量滑块和总声音开关。**出征指南 [G]** 汇总营地补给、地牢操作和撤离规则。按 **Esc** 返回标题界面。

![出征指南显示营地、地牢和撤离的实际操作](Images/title-guide-038.png)

## 在 UE4 中进入游戏

在「播放」下拉菜单中选 **选定视口**。如果已在 **模拟** 模式，点击工具栏的 **接管** 或按 **F8**。从 0.39 起，游戏等到角色可操作后才显示标题菜单。选择有效存档后会自动进入营地，即使从编辑器当前镜头位置开始也可以正常选档。

## 背景素材

全屏要塞背景使用内置 ImageGen 生成。字标、按钮和中文内容由 UE4 UMG 渲染。背景源图可用 `Scripts/import_title_art.py` 经 UE4 的 Python 命令行导入。 [背景源图](../Data/UI/TitleEnvironment.png) · [UE4 贴图资源](../Content/AshenRift/UI/T_AR_TitleEnvironment.uasset)

生成提示词

```text
Use case: stylized-concept. Asset: wide 16:9 full-bleed title-menu environment for the original dark medieval dungeon-extraction game Ashen Rift: The Lost Frontier. Cinematic 3D environment concept art with tactile near-real stone, subtle painterly atmosphere, and realistic depth. Compose a broad, low ruined border fortress recessed into the right-side basalt cliffs, a collapsed archway midway up and a thin amber fissure glowing through the rock below. The path and scattered ancient stonework lead toward the ruin in the lower right. A few warm distant firelights and drifting ash catch the eye on the far right. Use cool blue-black stone, slate fog, muted teal shadows and restrained ember accents. The entire left 42 percent is dark, quiet, low-detail mist and shadow for white type and a vertical navigation list. Strong silhouette, atmospheric depth, restrained grading. Keep the right-side architecture and ember-lit fissure clearly readable at gameplay size. No people, giant tower, city skyline, water, lettering, logos, UI, borders or watermark. Generate landscape 16:9.
```

## 复跑

```powershell
.\Tools\TestPrototype.ps1 -Only Integration.UserInterface,Integration.SaveSlots,Integration.AmbienceAudio
```
