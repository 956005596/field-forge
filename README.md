# Field Forge (FF)

Field Forge 是一套本地游戏美术资源工具。用 JSON 描述角色、建筑和特效，用 `ff` 渲染透明 PNG、动画图集和游戏所需的锚点数据。也可以用 JavaScript 编写像素角色和动作，再交给 `ff sprite` 编译。

Field Forge is a local game asset toolkit. Its native CLI renders JSON blueprints into images, animation sheets and game metadata. JavaScript examples cover pixel art, skeletal animation and effects.

## 示例 / Examples

| 白发剑客 · 三连击 | 骨架与剑柄绑定 |
| --- | --- |
| ![剑客](previews/ivory-blade/combo.gif) | ![骨架](previews/ivory-blade/combo-rig.gif) |

| 石像 | 星潮观测院 | 青岚光束 |
| --- | --- | --- |
| ![背钟石像](previews/golem-rounded/final.png) | ![观测院](previews/skyworks/observatory.png) | ![光束](previews/azure-shot-fine/shot.gif) |

## 快速开始 / Quick start

### Windows x64

[下载 Windows 版](https://github.com/956005596/field-forge/releases/latest/download/field-forge-windows-x64.zip) 后完整解压，在解压目录打开 PowerShell。FF 默认使用 CPU 渲染，最多两个工作线程。运行示例脚本需要 Node.js 24。

```powershell
.\ff.exe describe
New-Item -ItemType Directory -Force out
.\ff.exe render blueprints/abyss_golem.ff.json --size 512x512 --out out/石像.png
.\ff.exe build-fx slash --style pixel --out out/特效
node blueprints/ivory-blade/attack.mjs --combo
.\ff.exe serve previews/ivory-blade 8080
```

打开 [三连击预览](http://127.0.0.1:8080/combo.html)，按 Ctrl+C 停止服务。可用 `$env:FF_THREADS = "1"` 限制到单线程。

Windows 显卡加速使用 OpenCL 1.2。安装支持 OpenCL 的显卡驱动后，在 `render`、`inspect`、`build` 或 `build-mobs` 命令中加 `--gpu`，或设置 `$env:FF_GPU = "1"`。首次运行需要编译着色器，批量生成图集时可复用同一进程内的着色器和缓冲区。没有可用设备或执行失败时会提示并回退到 CPU。用 `--no-gpu` 强制使用 CPU。

```powershell
.\ff.exe render blueprints/abyss_golem.ff.json --size 512x512 --out out/石像.png --gpu
```

查看输出中的 `"gpu":true` 和 `gpu_device` 确认实际使用的设备。像素绘制、`creature` 和 `build-fx` 走 CPU。

在 MSYS2 UCRT64 终端中进入源码目录即可编译。每次推送到 main 时，[Windows 构建](https://github.com/956005596/field-forge/actions/workflows/windows.yml) 会验证独立运行、中文路径、导出和预览服务。

```sh
pacman -S --needed make python mingw-w64-ucrt-x86_64-gcc mingw-w64-ucrt-x86_64-zlib mingw-w64-ucrt-x86_64-opencl-headers
make -j2
```

### macOS

在 macOS 上使用 Apple Clang、Make 和 zlib。安装 Xcode Command Line Tools 或 Xcode，额外安装 Node.js 24 和 Python 3 可运行测试和示例脚本。使用 Metal 需要相应的编译工具。以下命令在仓库根目录执行。

```sh
make -j1
./ff describe
mkdir -p out
./ff render blueprints/abyss_golem.ff.json --size 512x512 --out out/golem.png --no-gpu
./ff creature blueprints/creatures/silver_moon.ff.json --pixel --size 256 --out out/wolf.png
./ff build-fx slash --style pixel --out out/fx
```

如果本机链接器提示 SDK 中的架构无法识别，可以指定已安装且兼容的 SDK。以下是本次验证使用的配置。

```sh
export SDKROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX26.sdk
make clean
make -j1
```

## 角色、动画与特效

- [人物与骨架](blueprints/ivory-blade/) 由 JavaScript 求解二维骨架和双骨 IK，FF 将逐帧结果编译成透明图集。运行 `node blueprints/ivory-blade/attack.mjs --combo` 后打开 `previews/ivory-blade/combo.html`，可以切换骨架和剑光。
- [场景蓝图](previews/skyworks/observatory.ff.json) 支持材质、部件和锚点。可用 `ff inspect` 检查尺寸和构图。
- [像素小队](blueprints/pixel_party/party.mjs) 包含四个角色和七种动作。运行 `node blueprints/pixel_party/party.mjs`，打开 `previews/pixel-party/index.html`。
- [青岚光束](blueprints/azure-shot/README.md) 分层生成光芯、翻卷、撞击和尘土。运行 `node blueprints/azure-shot/build.mjs --fine`。
- [完整命令与 AI 使用指南](SKILL.md) 包含接口、参数、导出规范和更多示例。

## 测试 / Tests

```sh
FF_THREADS=1 node --test --test-concurrency=1 tests/*.mjs
```

部分测试需要 Metal。部分预览脚本需要额外安装 FFmpeg 或 cwebp。

## 授权 / Licensing

仓库公开供查看，目前没有为 FF 自有代码和素材指定开源许可证。第三方 PixelFX 素材保留其 [MIT 许可证](blueprints/frostblade/spark/LICENSE-PixelFX.txt) 和 [署名说明](blueprints/frostblade/spark/NOTICE-PixelFX.txt)。
