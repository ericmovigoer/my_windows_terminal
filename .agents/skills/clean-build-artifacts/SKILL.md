---
name: clean-build-artifacts
description: >-
  ONLY invoke when the user explicitly runs /clean-build-artifacts or explicitly
  requests the clean-build-artifacts skill. Safely cleans local build artifacts
  (obj, bin, src/**/Generated Files, CascadiaPackage outputs, and optionally
  packages) in the my_windows_terminal repository while preserving source code,
  .git, and artifacts/. NEVER invoke automatically during normal development,
  build troubleshooting, or general disk usage questions.
---

# 清理当前项目构建产物

> [!IMPORTANT]
> 本 Skill 仅限用户**手动显式触发**（例如输入 `/clean-build-artifacts`）。禁止在日常开发、编译排障或用户仅询问磁盘占用时自动触发或执行删除。

## 适用范围与安全边界

本 Skill 仅适用于当前 `my_windows_terminal` 仓库。

- **清理目标（默认）**：
  - 根目录 `obj/` 与 `bin/`
  - `src/` 下递归匹配的所有 `Generated Files/`、`obj/`、`bin/`、`AppPackages/` 目录
- **可选清理目标**：
  - 根目录 `packages/`（NuGet 依赖包缓存；删除后下次编译前需执行 NuGet restore）
- **绝对保留**：
  - 所有源码与未提交改动
  - `.git/`
  - `artifacts/`（特别是 `artifacts/MyWindowsTerminal-x64/`）
  - 任何包含 Git 追踪文件的目录（脚本会在删除前通过 `git ls-files` 校验，发现追踪文件或 Git 校验失败时自动拒绝删除）

## 执行步骤

1. **先执行预览（DryRun）**
   运行封装脚本查看待清理目录及预计释放空间，不修改任何文件：
   ```powershell
   powershell -NoProfile -ExecutionPolicy Bypass -File .agents/skills/clean-build-artifacts/scripts/clean.ps1 -DryRun
   ```
   如果用户已在命令中明确要求同时清理 `packages`，则加上 `-IncludePackages` 参数。

2. **确认清理范围**
   - 如果待清理目录为空，且 `packages/` 不存在（或用户不需要清理），直接报告当前仓库总占用并结束。
   - 如果用户只输入了 `/clean-build-artifacts` 而未说明是否清理 `packages/`，且 `packages/` 存在：
     - 展示预览结果和预计释放空间；
     - 询问用户仅清理构建产物，还是连同 `packages/` 一并清理（或直接按用户本次明确指示执行）。

3. **执行清理**
   - 仅清理构建产物：
     ```powershell
     powershell -NoProfile -ExecutionPolicy Bypass -File .agents/skills/clean-build-artifacts/scripts/clean.ps1
     ```
   - 连同 `packages/` 一并清理：
     ```powershell
     powershell -NoProfile -ExecutionPolicy Bypass -File .agents/skills/clean-build-artifacts/scripts/clean.ps1 -IncludePackages
     ```

4. **校验结果并汇报**
   - 检查脚本退出码是否为 `0`（如有被占用的文件导致失败，明确列出失败路径）。
   - 在仓库根目录运行 `git -c "safe.directory=$((Get-Location).Path -replace '\\','/')" status --short` 确认源码改动未被破坏。
   - 简洁汇报：已删除目录数、释放空间（估算）、剩余仓库总大小，以及 `artifacts/` 和 `packages/` 的保留/清理状态。
