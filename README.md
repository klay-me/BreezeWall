# 微澜 BreezeWall 1.0

面向 Windows 11 x64 的单主屏本地视频壁纸程序。使用 Win32、GDI+ 与 D3D11 视频处理器。只读取本地文件，FFmpeg 在构建时已关闭网络协议。使用者自行选择文件，无需管理员权限。

## 使用

把 BreezeWall 和 Mac 4K 壁纸两个文件夹一起复制到电脑，例如 D:\壁纸 下。应用文件夹需包含 EXE 和四个 DLL。启动 BreezeWall.exe 后点击一张图片，窗口会收至托盘。主屏幕使用居中裁切填充。单击托盘图标打开壁纸库，右键可退出。若需要手动定位文件，请点“打开视频”。优先使用电脑 SSD，避免播放时依赖 U 盘。

## 在 Windows 上开发

[直接查看源码](src/) 或用 GitHub Desktop 登录后克隆此私有仓库。选片界面在 `src/gallery.h`，托盘和暂停逻辑在 `src/main.cpp`，桌面嵌入在 `src/desktop.h`，视频读取和渲染分别在 `src/reader.h` 和 `src/video.h`。

### 首次编译

在 Windows 11 的 WSL 2 中使用 Ubuntu 22.04 或更高版本的 x86_64 环境。也可在已安装命令行开发工具的 Apple Silicon Mac 上构建。仓库不含编译器、视频、个人配置或构建产物。首次运行需要联网下载并校验 LLVM-MinGW 和 FFmpeg 源码。

在 Ubuntu 终端中进入项目目录，建议使用不含空格的路径。可用下面的命令安装构建依赖。

```bash
sudo apt update
sudo apt install build-essential curl ca-certificates xz-utils libdigest-sha-perl python3
bash bootstrap.sh
```

在 Mac 上只需执行 `bash bootstrap.sh`。首次编译的依赖放在 `build/`，程序输出到 `dist/BreezeWall/`。在 WSL 中用 `explorer.exe dist` 打开输出目录，把完整的 BreezeWall 文件夹复制到 Windows 本地磁盘，再启动 EXE。Windows 下的构建步骤尚未在 WSL 实机验证。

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
- 版本与校验值见 `bootstrap.sh`。应用图标已提供，生成代码在 `src/icon.cpp`。

## 实现和验证

- 通过 AVFormat 打开 MOV、MP4 中的 H.264 或 HEVC 轨道。只处理视频，不创建音频设备。AVCodec 结合 D3D11VA，使用同一设备的视频处理器输出到 DXGI blt 交换链。硬件解码失败会尝试标准缓冲池和兼容路径。
- 对分层高帧率 HEVC，在 avcodec_send_packet 前按 NAL 的 temporal_id 筛选完整采样，保留原始 PTS、随机访问点和参数集。常规视频只限制显示帧率。兼容模式采用软件解码，输出限制到 1080p 和 15 帧，源解码仍可能消耗较多 CPU。
- 前台窗口在主屏最大化或全屏时会暂停。连续遮挡超过 45 秒、锁屏或关屏时释放播放器。恢复时从附近关键帧播放。暂停时没有定时渲染，保留每 800 ms 的窗口状态检查。
- 应用分别处理 Windows 11 新版抬升桌面和旧版 WorkerW。依赖 Explorer 未公开的窗口结构，桌面实现变动可能需要调整。参考 https://github.com/lively-community/lively/issues/2074
- check.sh 仅用于本机的 Apple Silicon 解码测试，需本地同组 11 段 MOV 和 Homebrew FFmpeg 8 开发文件。src/check.cpp 读取完整样本表，src/compare.cpp 对比 30 帧模式与完整解码的 YUV 像素，src/modes.cpp 测试尾部和回绕。未通过 Windows 机器实际测量内存、功耗或硬解。
- 在 Windows 上可检查托盘的硬件解码状态，观察任务管理器中 GPU 的 Video Decode 和共享 GPU 内存。测试主屏最大化、回到桌面、Win + L、显示器休眠及资源管理器重启。无程序签名。
