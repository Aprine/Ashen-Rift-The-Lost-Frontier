# 0.21 灰烬守望者攻击预警

2026-11-29 · Unreal Engine 4.27.2 · Windows Development

在主城按 **B**，从准备面板进入「随机遗迹」。按 **M** 查看路线图，前往灰烬守望者所在的房间。守望者起手时会锁定地面预警。攻击落地前，亮线从区域内侧向边缘推进，Boss 血条下方同步显示应对提示。

| 招式 | 地面预警 | 蓄力 | 应对 |
|---|---|---:|---|
| 砸地 | 以起手时玩家脚下为中心，红圈半径 280 厘米 | 1.20 秒 | 低沉的蓄力声出现后离开圆圈 |
| 横扫 | 以守望者面朝方向为中心，金色扇形宽 150°，半径 250 厘米 | 0.65 秒 | 听到扬起的风声后侧移出扇形或退到边界以外 |
| 近身重击 | 紫色扇形宽 56°，半径 220 厘米 | 0.65 秒 | 看抬臂起手，听到两段短促提示后朝侧面闪避 |

砸地标记与实际爆发共用中心、半径和伤害结算时间。横扫和近身重击在起手时锁定朝向，命中时按同一个扇形检查目标位置，另检查高差和视线。砸地、挥斧和出拳各用自己的动画接触时机，结算后恢复正常播放速度。

预警网格在局内生成并贴近地面，图形只有渲染效果。地图暂停会冻结蓄力计时。守望者死亡或本局结算时预警会被清除。素材脚本可以重新生成警示材质和三段原创空间音效。

## 实机画面

下图从种子 9 的随机遗迹实机拍摄。取图时拉远镜头并隐藏 HUD，完整显示角色和地面标记。

![守望者砸地的红色预警圆圈](Images/warden-slam-021.png)

![守望者横扫的金色宽扇形](Images/warden-sweep-021.png)

![守望者近身重击的紫色窄扇形](Images/warden-punch-021.png)

## 复跑验证

```powershell
.\Tools\TestPrototype.ps1 -Only Integration.Dodge,Integration.EnemyVariants,Integration.CombatFeedback
```

双职业闪避测试从主城进入种子 9 的随机遗迹，依次检查三招真实起手、地面网格与命中边界、预警进度及命中后的清理。另验证了站在横扫范围内会受到伤害，以及守望者死亡时预警会立即消失。16 项回归全部通过。

```powershell
$editor = 'D:/Epic Games/UE_4.27/Engine/Binaries/Win64/UE4Editor-Cmd.exe'
& $editor "$PWD/AshenRift.uproject" /Game/AshenRift/Maps/Map_Hub -game -ARTestProfile -ARExpeditionSeed=9 -ARCaptureWarden -windowed -ForceRes -ResX=1920 -ResY=1080 -unattended '-ExecCmds=t.MaxFPS 60,Automation RunTests AshenRift.Integration.Dodge' '-TestExit=Automation Test Queue Empty'
```

真实渲染测试输出三张 PNG 和一段混音。录音依次匹配到砸地、横扫和近身重击的声源。用 `-ARWardenLowLight` 降低拍摄曝光时仍可辨认三种地面形状。Windows Development Editor、Game、蓝图编译和七图 WindowsNoEditor Cook 已通过，Cook 包含预警材质和三段音效。
