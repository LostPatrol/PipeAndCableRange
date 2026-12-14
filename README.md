# Pipe and Cable Range / 管线铺设范围

![Pipe and Cable Range](media/cover.png)

Shows pipe and cable placement limits in Deep Rock Galactic with client-side range rings.

在《深岩银河》中拿起管道或电缆时，显示当前接头的铺设距离范围。只有安装者自己能看到。

- **绿色外圈**表示这一段的最大长度。
- **红色内圈**表示炼油管道的最短长度。电缆只有外圈。
- 放下或取消时范围圈消失。继续铺设时，圆心移到新的接头。

两圈使用同一种原版炮台电磁爆炸范围材质，沿地面、墙壁和天花板显示。圈内仍可能因为坡度、转角或障碍物无法放置，以游戏预览为准。

支持炼油管道、回收行动燃料线、陨石破碎器电缆和深层采掘共振扫描仪电缆。按原版线段类型读取距离，无需为每个任务单独配置。

## 安装

在 Windows Steam 版使用 MINT 加载并启用 `PipeAndCableRange_P.pak`。进入任务后，按默认交互键 E 拿起管线即可。无需额外按键、脚本或自定义 DLL。

## License

[MIT](LICENSE)
