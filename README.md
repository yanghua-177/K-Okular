# K-Okular

**打开 PDF，拿起笔，直接写。**

## 为什么做 K-Okular

> 自己淋过的雨嘛。

我以前在 Windows 上找一款能顺手写 PDF 的软件，最后选了 Drawboard。它能满足我的手写需求，但对我来说有些重，价格也偏高。我想做一个免费、开源、轻量的选择，让遇到同样问题的人也能多一个选项。

K-Okular 基于 KDE Okular，把手写放在 PDF 阅读和批注体验的中心。读讲义时圈重点，做题时直接写过程，批作业或读论文时也能把批注留在 PDF 里。它面向学生、教师、科研人员，以及习惯用二合一电脑或平板读写的人。

**Windows、Linux 和 Android 都在项目路线里。** 当前可下载的是在 Fedora 45 x86_64 上验证过的 [Linux 预览版](https://github.com/yanghua-177/K-Okular/releases)。Windows 和 Android 仍待适配与验证。项目计划长期维护，逐步完善版本发布、问题反馈和跨平台测试。

## 现在可以做什么

- 压感手写、常用笔预设，以及独立的鼠标、触屏和手写笔模式。
- 可横竖切换、拖动和自定义的浮动工具栏。
- 整笔、局部和区域擦除，支持删除形状批注及撤销重做。
- 可折叠顶部栏、视图快捷菜单和按文档恢复阅读布局。

## 统一源码与分平台打包

开发只需检出 `main`。公共文档逻辑在 `core/`，桌面界面在 `part/` 和 `shell/`，移动界面在 `mobile/`。桌面和移动端都使用 `part/annotationtools.cpp` 和 `part/inkcut.h`，输入事件和重绘由各自界面处理。

推送到 `main` 后，[K-Okular packages](.github/workflows/packages.yml) 从同一个提交并行构建下列包。在 GitHub Actions 手动运行时可选择 `all` 或单个平台。构建产物在对应运行的 Artifacts 中，工作流不会自动发布 Release。

| 选择 | 构建环境 | 产物 | 打包入口 |
| --- | --- | --- | --- |
| linux | Ubuntu 26.04、Fedora 45 独立容器 | DEB、RPM | [build.sh](packaging/linux/build.sh) |
| windows | Windows x64、MSVC、Craft | 便携 ZIP | [构建说明](packaging/windows/README.md) |
| android | KDE Android Qt 镜像、Craft | ARM64 预览 APK | [build.sh](packaging/android/build.sh) |

Linux 打包脚本会安装生成的包并验证桌面入口，限在一次性容器中使用。开发试跑请用下方命令。Android 预览包使用临时测试签名。

## 从源码构建

需要支持 C++ 的工具链、CMake 3.22+、Qt 6.8+、KDE Frameworks 6.13+ 和 Extra CMake Modules。PDF 支持需要 Poppler 的 Qt 6 开发包。其余依赖见 CMake 配置输出和[上游构建说明](README.upstream.md#build-instructions)。

在本仓库根目录运行以下命令，安装到独立目录并从该目录启动。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DOKULAR_UI=desktop \
  -DCMAKE_INSTALL_PREFIX="$PWD/local-install"
cmake --build build --parallel
cmake --install build
source build/prefix.sh
okular
```

若要反馈批注或触屏问题，请在本仓库提交 Issue，并附上系统版本、输入设备及复现步骤。

## 上游与许可

本项目源自 [KDE Okular](https://invent.kde.org/graphics/okular)，基线为上游提交 `93201b8`。保留了上游版权声明、文件级 SPDX 标识及 [LICENSES](LICENSES/) 中的许可文本。应用源码以 GPL-2.0-or-later 等文件所标明的许可发布，具体以相应文件的声明为准。上游说明见 [README.upstream.md](README.upstream.md)。
