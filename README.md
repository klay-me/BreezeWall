# 微澜 BreezeWall 1.2.5-local

Windows 11 x64 单主屏视频壁纸。程序使用 Win32、GDI+、Windows Imaging Component、D3D11、libcurl 和 Schannel，无需安装或管理员权限。播放器只读取本地文件，FFmpeg 的网络协议在编译时已关闭。

## 快速开始

1. 从 [GitHub Releases](https://github.com/klay-me/BreezeWall/releases) 下载并解压 Windows x64 包，保留 EXE 旁的四个 DLL。升级时先从托盘退出旧版。
2. 双击 `BreezeWall.exe`。点击「下载中心」选片，或者点击「打开视频」选择本地 MOV、MP4。已有离线库时，把应用文件夹和 `Mac 4K 壁纸` 文件夹并排放在 SSD 上。软件会读取 `动态视频` 和同级 `静态图片` 里的同名 JPG。
3. 选择视频后程序收至托盘。按 Win + D 查看桌面，单击托盘图标打开壁纸库，右键可暂停或退出。建议先试 30 帧和自动暂停。
4. 在本地壁纸库点击「定时轮换」可设置 5、15、30 或 60 分钟，并切换随机顺序。默认关闭，仅轮换本地库和已下载的视频。暂停播放或正在选片、下载时暂缓切换。

## 开机自启动

默认关闭。将微澜和壁纸放在电脑的固定目录，播放一段视频，然后在本地壁纸库或托盘右键菜单点击「开机自启动」。同一位置可以关闭。开启后，当前用户登录 Windows 时会从头播放上次成功应用的壁纸，保留托盘图标，不打开主窗口，也不推送启动通知。找不到视频时仅保留托盘图标，单击图标可重新选片。

- 开启时在当前用户的 Windows 启动文件夹创建 `BreezeWall.lnk`，目标为本机的 `BreezeWall.exe`，参数为 `--startup`。关闭时移除由微澜创建的快捷方式。无需系统服务、计划任务或管理员权限。可按 Win + R 输入 `shell:startup` 查看。
- 升级时建议沿用原路径。移到新目录后请运行新位置的程序，点击「更新自启动路径」。删除程序前先关闭自启动。只删除 settings.ini 不会删除快捷方式。若已在 Windows 设置中禁用启动项，需在系统中重新启用。
- 通过快捷方式重复启动时不会唤出已运行的窗口。桌面未准备好时会在后台有限重试。手动双击 EXE 仍可打开已运行的微澜。

## 静态壁纸同步

手动选择、自动轮换或启动恢复成功后，程序会在后台通过 Windows 的 [IDesktopWallpaper::SetWallpaper](https://learn.microsoft.com/zh-cn/windows/win32/api/shobjidl_core/nf-shobjidl_core-idesktopwallpaper-setwallpaper) 更新主屏背景。退出后继续保留最后一次成功应用的静态图。翻页、暂停、修改帧率和重建播放器均不会重新设置背景。

1. 优先从视频目录旁的 `静态图片` 目录读取同名 JPG、JPEG 或 PNG，找不到时查找视频所在目录。
2. 没有配套图片时，在后台用视频首帧生成无损 PNG，最高 3840×2160。生成图在 `%LOCALAPPDATA%\BreezeWall\Static` 中轮换使用两个位置。不会改动源目录或把缩略图放大为壁纸。
3. 快速切换会替换尚未处理的请求，正常退出时会等最后一次同步结束。静态背景设置失败不会中断视频播放。

## 流畅播放与缩略图

面板和托盘菜单提供 30、60、90、120 帧 / 秒四档。首次启动或设置值无效时默认 60。选项是帧率上限，实际显示还受视频帧率、显卡负载和屏幕刷新率影响。低帧率片源不会插帧，高帧率档不会降低分辨率。软件解码和遮挡节能时上限为 30 帧。

对五层 239.76 fps HEVC，30 和 60 档分别读取约 29.97 和 59.94 帧 / 秒，90 和 120 档都读取约 119.88 帧 / 秒。90 档在每个目标时间点选择最接近的原始帧，避免逐级减半后只得到 60 帧。高帧率会增加显卡负载和功耗。

视频播放线程管理壁纸窗口、解码器、定时器和画面提交。打开选片窗口、拖动窗口和弹出菜单时，播放线程继续运行。自动暂停和遮挡节能会忽略微澜自己的选片窗口。主动换片、切换解码模式或更改帧率会重新打开播放器。

第一次打开图库时，缩略图会陆续出现。一个低优先级线程只处理当前页的任务，翻页会清空旧任务并丢弃迟到的结果。最近 12 张预览图最多约占 5.2 MiB。界面只重绘需要更新的区域。收起窗口后释放缩略图和绘图缓冲区。

本地和在线封面缩小后保存在 `%LOCALAPPDATA%\BreezeWall\PreviewCache-v1.bin`。至多保存 64 张 448×252 像素的缩略图，文件上限约 27.6 MiB。源文件路径、大小或修改时间变化时重新生成。退出程序后可删除此文件，下次打开图库时自动重建。

## 下载中心

内置 160 条 macOS 航拍和主题壁纸索引，支持分类、搜索、按大小排序、星标收藏和查看已有视频。目录来自 macOS 的 WallpaperAerialsExtension。仓库和安装包只含索引，不含 Apple 的视频和预览图。资源归原权利人所有，链接和可用性可能变化。

- 打开下载中心后，程序仅向 `https://sylvan.apple.com` 请求当前页缺少的预览图，每页最多六张。收起窗口后清空待加载任务并释放缩略图位图。已缓存的 PNG 留在 `%LOCALAPPDATA%\BreezeWall\Thumbnails`。
- 使用 [libcurl 的内存证书接口](https://curl.se/libcurl/c/CURLOPT_CAINFO_BLOB.html) 和 Windows Schannel 验证服务器证书链和域名。构建时校验 [Apple Inc. 根证书指纹](https://support.apple.com/en-gb/103252)，根证书只供下载中心访问 `https://sylvan.apple.com/itunes-assets/`。不向 Windows 证书库写入内容，不跟随重定向。若 Apple 更换根证书，需要重新核实并更新程序。
- 使用 WinHTTP 读取 Windows 代理配置。预览和视频分别在低优先级线程传输，同页预览共用连接，队列为空时释放连接。翻页取消上一页未完成的请求。
- 确认后直接保存目录中的原始 MOV，不转码或修改视频。一次至多传输两段，其余按确认顺序排队。下载卡片分别显示百分比或「等待下载」。点击任务卡片或在「查看任务」中选择任意一项，可单独取消。取消、下载失败或完成后，空位自动交给下一项。
- 只自动应用最后确认下载的壁纸。改选本地壁纸、取消最后一项或最后一项失败时，其余下载只保存文件。收起面板后下载继续，退出会清空队列，未完成的任务不跨重启保留。
- 两个下载线程按需启动。工作期间使用 Windows 后台模式，连续下载复用各自连接，空闲时关闭连接并等待任务。排队的视频只占用目录编号。每条传输请求 128 KiB 的接收缓冲区，验证文件头和字节数后才将临时文件改名。校验不包含完整文件哈希。文件名包含标题和编号，程序不会覆盖已有文件。
- 原片默认保存到 Windows「视频」下的 `BreezeWall` 文件夹，无法定位「视频」时使用 `%LOCALAPPDATA%\BreezeWall\Videos`。本地库可直接打开下载文件夹。识别已有片源使用标题或编号与文件大小，不需要重新下载或扫描整个视频内容。
- 播放本地视频无需联网。收藏、帧率、轮换和上次选择保存在 `%LOCALAPPDATA%\BreezeWall\settings.ini`。

## 在 Windows 上开发

[直接查看源码](src/) 或用 GitHub Desktop 登录后克隆此私有仓库。索引及筛选在 `src/catalog.h` 和 `src/catalog.inc`，下载逻辑在 `src/online.h`，队列在 `src/downloads.h`，HTTPS 和 Windows 代理处理在 `src/apple_http.h`，选片界面在 `src/gallery.h`，托盘和暂停逻辑在 `src/main.cpp`，桌面嵌入在 `src/desktop.h`，视频读取和渲染分别在 `src/reader.h` 和 `src/video.h`。

### 在 Windows x64 直接编译

在 PowerShell 中进入项目目录，将 `-RuntimeDir` 指向已解压的 1.2.0 或使用相同四个 DLL 的旧版运行目录。脚本校验四个原版 FFmpeg 8.1.4 DLL，首次使用时下载并校验 Windows 版 LLVM-MinGW、CMake、libcurl 和对应 FFmpeg 源码。使用 FFmpeg 头文件和旧版 DLL，另外静态编译仅支持 HTTP(S) 的 libcurl。工具链位于 `build/`，运行目录为 `dist/BreezeWall-1.2.5-local/`。无需全局安装或修改 PATH。

```powershell
./build.ps1 -RuntimeDir (Join-Path ([Environment]::GetFolderPath('MyVideos')) 'BreezeWall-1.2.4-local') -Check
```

`-Check` 运行目录索引、下载队列、登录逻辑和遮挡区域测试，并构建独立硬件基准程序。参数依次为片源、帧率档、采样秒数。最后追加 `--covered` 可模拟遮挡节能，测试不修改壁纸或配置。

```powershell
./build/bench_win.exe 'D:\Movies\sample.mov' 60 8
./build/bench_win.exe 'D:\Movies\sample.mov' 60 8 --covered
```

`-Check` 会编译联网测试，但不自动访问壁纸服务器。运行 `./build/test_network.exe` 可在临时目录验证拒绝无效证书、取消、文件检查和预览缓存，下载四张预览并分别读取两段视频开头的 64 KiB。给 `test_panel.exe` 追加 `--online` 可在播放期间加载下载中心前六张图，用独立空缓存可覆盖首次联网加载。改用 `--downloads` 可再加入四个各 1 MiB 的视频片段，验证双路并发、排队和翻页期间的帧间隔。测试不应用片段。

基准使用隐藏的 3840×2160 窗口。输出为播放器向交换链提交的速率、进程 CPU 占整机比例、私有提交量及该进程的 GPU 引擎计数器。无法测量实际桌面显示帧率及合成功耗。不同 GPU 引擎的百分比分别计算，集显共享内存与进程内存可能重叠。

`-Check` 也会编译 `test_panel.exe`。选择一个含至少 30 段本地视频、每段都有同名 JPG 封面的目录。以其中一段视频和独立缓存目录为参数，连续运行两次即可对比首次加载和命中缓存。测试使用屏幕外面板、隐藏的播放窗口和模拟分层子窗口，不连接资源管理器，不改当前壁纸。

```powershell
./build/test_panel.exe 'D:\Movies\sample.mov' ./build/panel-test
```

用一段带同名原图的 3840×2160 视频测试同步、输出分辨率和长时间暂停。以下命令只读取主屏背景，使用模拟对象验证写入，另在隔离目录生成一张测试用 PNG。暂停测试在隐藏的分层子窗口中检查画面提交间隔、视频时间戳和窗口是否仍然存在。

```powershell
./build/test_wallpaper.exe 'D:\Movies\sample.mov' ./build/still-test 52
```

### 在 WSL 或 macOS 从源码构建全部依赖

在 Windows 11 的 WSL 2 中使用 Ubuntu 22.04 或更高版本的 x86_64 环境。也可在已安装命令行开发工具的 Apple Silicon Mac 上构建。仓库不含编译器、视频、个人配置或构建产物。首次运行需要联网下载并校验 LLVM-MinGW、libcurl 和 FFmpeg 源码。

在 Ubuntu 终端中进入项目目录，建议使用不含空格的路径。可用下面的命令安装构建依赖。

```bash
sudo apt update
sudo apt install build-essential cmake curl ca-certificates xz-utils libdigest-sha-perl python3
bash bootstrap.sh
```

在 Mac 上安装 CMake 3.18 或更新版本后执行 `bash bootstrap.sh`。首次编译的依赖放在 `build/`，程序输出到 `dist/BreezeWall/`。在 WSL 中用 `explorer.exe dist` 打开输出目录，把完整的 BreezeWall 文件夹复制到 Windows 本地磁盘，再启动 EXE。Windows 下的构建步骤尚未在 WSL 实机验证。

### 后续修改

```bash
bash build.sh
python3 verify.py
python3 package.py
```

第三条命令可选，会生成包含运行目录和源码包的 `BreezeWall-Win11-x64.zip`。如果程序在运行，先从托盘退出再替换 Windows 上的文件。

### 构建依赖

- [LLVM-MinGW 20261215 UCRT](https://github.com/mstorsjo/llvm-mingw/releases/tag/20261215)
- [FFmpeg 8.1.4](https://ffmpeg.org/releases/ffmpeg-8.1.4.tar.xz)，构建时动态链接。依赖许可见 [docs/Licenses](docs/Licenses/)。
- [libcurl 8.24.0](https://curl.se/download/curl-8.24.0.tar.xz)，静态链接。编译选项见 `curl-options.cmake`。
- 版本与校验值见 `bootstrap.sh`。应用图标已提供，生成代码在 `src/icon.cpp`。

## 实现和验证

在有 C++20 编译器的开发机上可单独验证索引、去重、筛选、排序、快捷方式识别和启动重试逻辑，无需访问网络或准备视频。

```bash
c++ -std=c++20 src/test_catalog.cpp -o build/test_catalog
./build/test_catalog
c++ -std=c++20 src/test_login.cpp -o build/test_login
./build/test_login
```


- 通过 AVFormat 打开 MOV、MP4 中的 H.264 或 HEVC 轨道。只处理视频，不创建音频设备。AVCodec 结合 D3D11VA，使用同一设备的视频处理器输出到 DXGI blt 交换链。硬件解码失败会尝试标准缓冲池和兼容路径。
- 对分层高帧率 HEVC，在 avcodec_send_packet 前按 NAL 的 temporal_id 筛选完整采样，保留原始 PTS、随机访问点和参数集。常规视频只限制显示帧率。兼容模式采用软件解码，最高输出 3840×2160，帧率上限为 30 帧。4K 软件解码比 1080p 输出需要更多内存和 CPU。
- 自动暂停会合并主屏工作区内可见普通窗口的遮挡范围。多个窗口拼满也可暂停。跳过最小化窗口、其他虚拟桌面的隐藏窗口、工具窗、透明和分层窗口。普通全屏遮挡时停止解码和提交，保留壁纸窗口、最后一帧和解码缓冲，避免长时间遮挡后重新加载。窗口状态检查在完全遮挡时每 160 ms 一次，平时每 800 ms 一次。锁屏和关屏仍释放播放器，恢复时从附近关键帧播放。
- 可在托盘菜单单独打开“遮挡节能”。遮挡达到 75% 时硬件输出限至 30 帧，低于 65% 恢复。仅减少画面转换和提交，保留原档位的解码参考帧，避免重新打开视频。自动暂停优先。
- 缓存 D3D11 解码纹理的分片输入视图，并从下一次等待时间扣除读包和解码耗时。对匹配特征的五层 4K 240 fps HEVC 片源在 30 和 60 档使用 8 个解码表面，在 90 和 120 档使用 10 个，紧凑池失败后重试标准硬件缓冲池。
- 应用分别处理 Windows 11 新版抬升桌面和旧版 WorkerW。依赖 Explorer 未公开的窗口结构，桌面实现变动可能需要调整。参考 https://github.com/lively-community/lively/issues/2074
- check.sh 仅用于本机的 Apple Silicon 解码测试，需本地同组 11 段 MOV 和 Homebrew FFmpeg 8 开发文件。src/check.cpp 读取完整样本表，src/compare.cpp 对比 30 帧模式与完整解码的 YUV 像素，src/modes.cpp 测试尾部和回绕。Windows 硬解测试见上文。
- 自启动实机检查应覆盖启用、注销后重新登录、找不到原片、手动打开、关闭自启动及重启后确认不再运行。
- 在 Windows 上可检查托盘的硬件解码状态，观察任务管理器中 GPU 的 Video Decode 和共享 GPU 内存。测试主屏最大化、回到桌面、Win + L、显示器休眠及资源管理器重启。无程序签名。
