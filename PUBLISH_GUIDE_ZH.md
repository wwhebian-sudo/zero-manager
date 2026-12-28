# Zero Manager 新手打包与上架教程（给非专业开发者）

老师您好！这个文件夹里已经把 **Zero Manager（Zero 管家）** 的核心代码、中英文切换、界面布局和配置文件都准备好了。你不需要自己配复杂的 Linux 编译环境，按下面 **4 步** 就能把它变成安装包并提交给官方商店。

---

## 第 1 步：把代码放到你的 GitHub

1. 打开 [github.com](https://github.com) 注册/登录账号。
2. 点击右上角 **`+` → New repository**，新建一个公开仓库，名字叫 `zero-manager`。
3. 把电脑上 `C:\Users\hebia\.gemini\antigravity\scratch\zero-manager` 里的所有文件和文件夹上传到这个仓库里。
   - 上传完成后，GitHub 的 **Actions** 页面会自动帮你编译测试，看到绿色对勾 ✅ 就说明代码没问题！

---

## 第 2 步：套用官方“打包模板”生成安装包（`.deb`）

Cardputer Zero 官方提供了一个专门帮普通人自动打包的工具叫 **`CardputerZero-AppBuilder`**，它会借用 GitHub 的免费云电脑把你的代码编译成真机能装的 `.deb` 文件：

1. 在电脑上打开 **命令提示符 / PowerShell**，输入：
   ```bash
   git clone https://github.com/CardputerZero/CardputerZero-AppBuilder.git
   cd CardputerZero-AppBuilder
   python czdev new zero-manager
   ```
   （如果提示 `czdev` 不存在，按该仓库首页 README 的两行命令操作即可。）
2. 把本工程 `src/` 里的三个文件夹（`model`、`viewmodel`、`view`）以及 `assets/applications/zero-manager.desktop` 复制到生成的新工程里。
3. **关于中文显示的小提醒**：默认模板里的字体只有英文字母。要让中文模式显示出汉字，需要往模板里放一个精简中文字体（14px 左右即可，比如思源黑体精简版），接到 `ZeroManagerView::Create(..., cjkFont)` 的第三个参数上。

---

## 第 3 步：先在自己的 Cardputer Zero 真机上试装

拿到自动打包生成的 `zero-manager_1.0.0_arm64.deb` 文件后：

1. 把 `.deb` 传到 Cardputer Zero（用数据线/ADB 或 U盘/SD卡都可以）。
2. 在设备终端里执行一次安装：
   ```bash
   sudo dpkg -i zero-manager_1.0.0_arm64.deb
   ```
3. 重启桌面或重新打开菜单，就能看到 **Zero Manager（Zero 管家）** 图标了。
4. 试一遍：
   - 切到 **中文 / English** 看文字是否正常；
   - 打开 **Apps** 看看列表和受保护包的 `[LOCK]` 标记；
   - 找一个测试用的无害小软件试试卸载。

> 💡 **测试提示**：建议用手机拍一段 30 秒的操作小视频，官方商店审核的时候常常会要求看真机演示视频。

---

## 第 4 步：提交上架官方应用商店（`cardputer.cc`）

真机测通后，在 `CardputerZero-AppBuilder` 目录里依次执行这三条命令即可：

```bash
./czdev login
./czdev bump --deb build/zero-manager_1.0.0_arm64.deb
./czdev publish --deb build/zero-manager_1.0.1_arm64.deb
```

它会自动帮你向官方商店仓库发起“上架申请”，审核通过后所有人就能在 Cardputer Zero 商店里搜到 **Zero Manager** 了！

---

## 遇到报错怎么办？
直接把屏幕上的报错文字截图或复制发给 AI（比如我），告诉我“第几步卡住了”，我就一步步带你修。
