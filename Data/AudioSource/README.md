# 合成音效源文件

这 14 个 WAV 由本项目 `Scripts/generate_combat_audio.py` 使用正弦波、啁啾、滤波噪声与音量包络原创合成，不包含第三方录音。固定随机种子可复现。

格式为单声道、22050 Hz、16-bit PCM，峰值约 0.58。运行脚本会重新生成本目录的源 WAV。导入 UE4 后的资源位于 `/Game/AshenRift/Audio`。通用音效使用 `Scripts/create_combat_feedback_assets.py` 导入，守望者三种预警音效也可随材质用 `Scripts/create_warden_telegraph_assets.py` 单独导入。两者保留已有音效资产。

本机可使用 UE4 自带 Python：`D:/Epic Games/UE_4.27/Engine/Binaries/ThirdParty/Python3/Win64/python.exe`，不需要安装额外 Python 包。真实播放输出及混音测量见 `Docs/12_Combat_Feedback.md`。

`S_ARAtmosphere_Town.wav` 和 `S_ARAtmosphere_Ruins.wav` 分别是 20 秒和 24 秒的原创环境循环。两者采用立体声 22050 Hz、16-bit PCM，并由 `Scripts/generate_soundscapes.py` 生成。首尾通过两秒的重叠混合衔接，`Scripts/import_soundscapes.py` 将它们导入同一音频目录并开启循环。

`S_ARAtmosphere_Warden.wav` 是 24 秒、80 BPM 的原创守望者配乐，格式与环境声相同。生成脚本使用 `--warden-only` 可单独重制该曲，UE4 导入脚本使用 `Warden` 可单独更新对应的循环资源。

横扫预警可通过 `Scripts/generate_combat_audio.py --only WardenSweep` 单独生成，再用 `Scripts/import_soundscapes.py WardenSweep` 在 UE4 的 Python 命令行导入。
