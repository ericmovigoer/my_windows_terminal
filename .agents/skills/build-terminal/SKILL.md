---
name: build-terminal
description: >-
  Builds and packages the my_windows_terminal repository locally using VS2022
  MSBuild (HostX64, SDK 10.0.22621.0, CL_MPCount=1, BuildInParallel=false) and
  updates artifacts/MyWindowsTerminal-x64 via pwsh.exe while preserving portable
  settings. Use this skill whenever compiling, rebuilding, packaging, updating
  artifacts/MyWindowsTerminal-x64, or diagnosing slow/hanging builds in this
  repository.
---

# 编译并打包 MyWindowsTerminal

本 Skill 固化当前 `my_windows_terminal` 仓库已验证的 VS2022 编译与免安装打包流程，避免重复触发 `LNK1112`、`MSB8036`、并发 `cl.exe` 磁盘卡死和 PowerShell 5.1 XML 合并报错。

## 关键约束（必须遵守）

1. **必须编译 `OpenConsole.slnx` 的 `Terminal\CascadiaPackage` 目标**
   - 禁止直接编译 `CascadiaPackage.wapproj` 并手工传入带双反斜杠 `\\` 末尾的 `/p:SolutionDir`。这会改变 MSBuild tlog 路径签名并触发大规模重编。
2. **必须传入 `/p:PreferredToolArchitecture=x64`**
   - 省略该参数会调用 `HostX86\x64\Lib.exe`。`Microsoft.Terminal.Settings.ModelLib` 含 `.res` 资源文件，且 `src/common.build.pre.props` 仅对 `Win32` 指定了 `TargetMachine=MachineX86`，会导致 `LNK4068` 与 `LNK1112` 报错。
   - 每次编译保持同一 `PreferredToolArchitecture=x64`，避免 `HostX86`/`HostX64` 来回切换引发全量重编。
3. **必须传入安装存在的 Windows SDK 版本**
   - `src/common.build.pre.props` 默认要求 `10.0.26100.0`。本机仅安装 `10.0.22621.0` 时，必须传入 `/p:WindowsTargetPlatformVersion=10.0.22621.0 /p:TargetPlatformVersion=10.0.22621.0`（脚本会自动检测可用 SDK）。
4. **必须限制并发以防磁盘 I/O 卡死**
   - 禁止无限制使用 `/m` 与默认 `/MP`。实测 7 个并发 `cl.exe` 编译 `TerminalAppLib` 时会各自占用约 0.9～1.1 GB 内存，并陷入 `Wait / PageIn` 或 `Wait / Executive`（CPU `0%`、磁盘活动 `96%`），长时间无进展。
   - 必须传入 `/p:CL_MPCount=1 /p:BuildInParallel=false`，且不要加 `/m`。
   - 若用户要求加速，可先建议将仓库目录加入 Defender 实时防护排除列表；禁止自行修改系统安全配置。
5. **正确识别末尾 3 个已知 Appx 徽标校验错误**
   - `Package-Dev.appxmanifest` 存在 3 个已有自定义图标校验错误：`APPX1619`（`SmallTile.scale-150.png`、`StoreLogo.scale-125.png`）和 `APPX3207`（`LargeTile.scale-400.png`）。
   - 它们发生在 `TerminalApp.dll`、`MyWindowsTerminal.exe`、`resources.pri` 和 `CascadiaPackage.build.appxrecipe` 生成之后，不影响便携版打包。
   - 禁止修改 `Package-Dev.appxmanifest` 或 `res/terminal/images-Dev/*` 来绕过；也禁止忽略除这 3 条以外的任何错误。
6. **必须使用 `pwsh.exe` 执行打包脚本**
   - 禁止用 Windows PowerShell 5.1 运行 `New-UnpackagedTerminalDistribution.ps1`（`Merge-TerminalAndXamlResources.ps1` 会在 PS 5.1 下报 `XmlDocument` 类型转换错误）。
   - 打包前确保 `MyWindowsTerminal.exe` 未在运行；若正在运行，先提示用户关闭，禁止擅自强制结束用户终端进程。

## 执行步骤

1. **（可选）预览参数与环境检测**
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .agents/skills/build-terminal/scripts/build.ps1 -DryRun
   ```
   确认脚本找到了 VS2022 `MSBuild.exe`、Windows SDK、`MakeAppx.exe`、`pwsh.exe`，且无正在运行的 `MyWindowsTerminal.exe`。

2. **执行增量编译并打包到 `artifacts/MyWindowsTerminal-x64`**
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .agents/skills/build-terminal/scripts/build.ps1
   ```
   - 该命令会运行耗时数分钟的编译。在后台执行时设置合理的 `NotificationTimeoutSeconds`（如 `180`），不要轮询。
   - 脚本默认参数：`-Configuration Release -Platform x64 -Target Terminal\CascadiaPackage -ClMpCount 1`。
   - 仅编译不打包：加 `-BuildOnly`。
   - 仅重新打包已有 `CascadiaPackage.build.appxrecipe`：加 `-PackageOnly`。

3. **排查编译停滞（仅当长时间无进度时）**
   若编译明显停滞，检查 `cl.exe`、`MSBuild.exe` 的 CPU 增量、`ThreadState`/`WaitReason` 与系统磁盘活动时间：
   ```powershell
   Get-Process -Name "cl","link","lib","MSBuild" -ErrorAction SilentlyContinue | ForEach-Object { $t = $_.Threads[0]; [PSCustomObject]@{ Name=$_.Name; Id=$_.Id; CPU=[math]::Round($_.CPU,2); WS_MB=[math]::Round($_.WorkingSet64/1MB,0); Start=$_.StartTime; State=$t.ThreadState; Wait=$t.WaitReason } }
   ```
   - 若多个 `cl.exe` 长时间处于 `Wait / PageIn` 或 `Wait / Executive` 且 CPU 几乎不动，确认 `-ClMpCount 1` 已生效，必要时终止任务并排查残留进程与磁盘负载。

4. **校验结果并汇报**
   - 检查脚本退出码是否为 `0`（如果失败，查看脚本打印的日志路径与非已知错误行）。
   - 确认输出目录 `artifacts/MyWindowsTerminal-x64/` 中以下文件的更新时间与大小：
     - `MyWindowsTerminal.exe`
     - `TerminalApp.dll`
     - `resources.pri`（修改 XAML 时通常会随 XBF 变化）
     - `settings/`（若原本存在，确认仍保留）
   - 运行 `git status -s` 确认未产生意外改动。
   - 向用户简洁汇报编译/打包结果、产物路径、日志中是否仅含上述 3 个已知 Appx 校验错误，以及未验证项（如未启动 GUI 实测）。

## 常见问题速查

| 现象 | 原因 | 处理 |
| :--- | :--- | :--- |
| `MSB8036`: 找不到 `10.0.26100.0` | 未覆盖为本机已安装的 SDK | 使用 `build.ps1` 自动传入 `10.0.22621.0` |
| `LNK4068` / `LNK1112`: `x64` 与 `x86` 冲突 | 缺少 `/p:PreferredToolArchitecture=x64` | 始终传入 `/p:PreferredToolArchitecture=x64` |
| `TerminalAppLib` 长时间 `0%` CPU、`96%` 磁盘 | 多进程 `cl.exe` 并发争抢磁盘/PCH | 使用 `/p:CL_MPCount=1 /p:BuildInParallel=false`，去掉 `/m` |
| `Merge-TerminalAndXamlResources.ps1` 报 `XmlDocument` 错误 | 用了 Windows PowerShell 5.1 | 改用 `pwsh.exe` 运行打包脚本 |
| 打包时替换目录失败 | `MyWindowsTerminal.exe` 正在运行锁定文件 | 提示用户关闭运行中的终端后再执行 `-PackageOnly` |
| `Package-Dev.appxmanifest` 报 `APPX1619` / `APPX3207` | 已有自定义图标不符合 Store 校验 | 若仅这 3 条且构建产物已生成，继续执行免安装打包 |
