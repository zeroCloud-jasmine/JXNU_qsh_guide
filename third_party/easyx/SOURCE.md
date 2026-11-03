# EasyX SDK

- 版本：26.10.25，来自 [EasyX 官网](https://easyx.cn/)。
- 原始包：[EasyX_26.10.25.exe](https://easyx.cn/download/EasyX_26.10.25.exe)。它是自解压 7z；本项目只解压文件，未执行安装器。
- 原始包 SHA-256：`782923f4ab3abcda4ad6e54563d3c9de8a83955db04481520e6ad3a48eddc3b7`。
- 保留原始 `include/easyx.h`、`include/graphics.h`、`lib_vc2015/x86/EasyXw.lib`、`lib_vc2015/x64/EasyXw.lib` 及 `readme.txt`，未修改 SDK 文件。
- `lib_vc2015` 为支持 VS2022 的 MSVC 库，项目按 Win32/x64 自动选用对应 Unicode 版本。
- 使用范围及版权以官方[版权声明](https://easyx.cn/copyright)为准；配置方式参见[手动安装说明](https://docs.easyx.cn/en-us/manual-setup)。

仅 `campus_gui.cpp` 需要包含 EasyX 并按 C++ 编译。业务接口用 C 链接；后台文件继续按 C17 编译。应用源码使用普通函数、结构体和数组，图片类型 `IMAGE` 由 SDK 提供。
