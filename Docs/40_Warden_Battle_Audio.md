# 0.35 灰烬守望者战斗配乐

战斗曲是一段 80 BPM、24 秒的原创立体声循环，以低音弦乐和闷响鼓点为主。守望者看见进入攻击范围的玩家后，配乐渐入，遗迹环境声退到背景。脱离接触约两秒、击败守望者或开始撤离后，配乐渐出。

砸地使用持续的低频轰鸣，横扫强调上扬的音色，近身重击使用两个短促脉冲。预警居中播放，独立于普通战斗音效的同时播放数量上限，仍受战斗与界面音效滑块控制。预警期间会快速压低配乐与地牢环境声，预警结束后再恢复。配乐本身受环境声滑块和总声音开关控制。

[原创配乐 WAV](../Data/AudioSource/S_ARAtmosphere_Warden.wav)

## 离线混音验证

在随机遗迹的守望者战中，将音效设为 25%、环境声设为 65%。测试让挥砍、施法和命中音效与每次预警重叠，使用 UE4 的离线混音器录制立体声。三种预警都按顺序匹配到各自的原始波形。横扫音色调整后，预警相对所在频带其余录音的能量比从约 +1 dB 提高到约 +6 dB。

自动化还检查了主城与遗迹入口保持探索混音、脱离接触后恢复环境声、重新接战、总静音，以及击败守望者后的配乐退出。

## 复跑

```powershell
.\Tools\TestPrototype.ps1 -Only Integration.WardenAudio
```

加上 `-RecordWardenMix` 可在后台将混音写入 `Saved/AudioCaptures/Warden035_CombatMix.wav`。录音分析脚本需要 NumPy。

```powershell
.\Tools\TestPrototype.ps1 -Only Integration.WardenAudio -RecordWardenMix
py -3 .\Scripts\measure_warden_mix.py .\Saved\AudioCaptures\Warden035_CombatMix.wav
```
