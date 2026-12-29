# 青岚 · 弓把光束

在 Field Forge 根目录执行 `node blueprints/azure-shot/build.mjs`，依赖已编译的本机 ff 和 Node.js。直接打开 `previews/azure-shot/index.html` 可离线播放，无需安装依赖。shot.gif 为浏览器画布的单独录制，重新构建只更新图集、清单和 HTML。

参考 https://www.bilibili.com/video/BV1E8mXzJEjm/ 约 02:51 的层次、03:30 的形状遮罩和 04:30 的余尘设计。原始画面与项目文件均未嵌入。设计规则见 https://github.com/yorusd1/yoruskills/tree/main/skills/stylized-niagara-vfx 。

## 播放

288 × 112，12 列 8 行，逐行读，30 fps。shot.json 从 0 计帧，播放器从 1 显示。先画场景和原角色，light 使用 lighter，其余依次用 source-over，保持像素采样。原角色使用待机图集的普通帧和眨眼帧，脚底在场景 (41,77)，弓把在 (54,59)。

- 0–23 帧待机、收束蓄力。
- 24–30 帧前沿移动，亮度随距光束的距离变化。
- 31 帧开始撞击，第 33 帧起扬尘。
- 65 帧起光芯破碎，光丝和撞击依次散去。尘土约再保留半秒。

切掉光照看主形，切掉场景检查透明边界。时间、颜色和曲线在 build.mjs 中定义，ff sprite 负责索引像素到 PNG 的编译。适用于固定侧视镜头。没有深度缓冲、自由视角、实时碰撞或 Niagara 依赖。

## 精细版

运行 `node blueprints/azure-shot/build.mjs --fine`，单独输出到 `previews/azure-shot-fine/`。特效帧 576 × 224，6 列 16 行。场景、角色按原尺寸放大两倍，脚底 (82,154)，发射点 (108,118)。fine.mjs 生成各层像素，FF 编译透明图集。浏览器在光照开启时另加一层 5px 模糊的泛光，纯图集播放需自行合成这层。未修改角色动作。

翻卷层的时序在 folds.mjs 的 events 中。每项按起始帧、沿光束位置、持续帧数、半径、倾斜、初始相位、旋转圈数排列。螺旋光带按深度做透视投影，逐像素判断前后遮挡。光芯挡住背面，受光边沿着弧面移动。弓口短弧另在 fine.mjs 中错时发射。compare.gif 上旧下新，取持续段慢放。
