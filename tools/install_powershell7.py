"""在 Windows 11 安裝 PowerShell 7.6 LTS。只需 Python 3.8 以上版本的標準函式庫。"""

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import subprocess
import sys
import tempfile
from urllib.request import urlopen


RELEASES = "https://api.github.com/repos/PowerShell/PowerShell/releases?per_page=30"


def installed_version(exe):
    if not exe.is_file():
        return None
    result = subprocess.run(
        [str(exe), "-NoProfile", "-NonInteractive", "-Version"],
        capture_output=True, timeout=15,
    )
    if result.returncode == 0:
        match = re.fullmatch(rb"PowerShell (7\.\d+\.\d+)", result.stdout.strip())
        if match:
            return match[1].decode("ascii")
    return None


def latest_msi(arch):
    with urlopen(RELEASES, timeout=30) as response:
        releases = json.load(response)
    # 7.7 起不再提供 MSI。只選擇 7.6 LTS 的正式版。
    candidates = {}
    for release in releases:
        match = re.fullmatch(r"v7\.6\.(\d+)", release["tag_name"])
        if not match or release["draft"] or release["prerelease"]:
            continue
        name = f"PowerShell-7.6.{match[1]}-win-{arch}.msi"
        for asset in release["assets"]:
            if asset["name"] == name:
                candidates[int(match[1])] = asset
    if not candidates:
        raise RuntimeError(f"找不到適用於 {arch} 的 PowerShell 7.6 LTS 安裝檔。")
    return candidates[max(candidates)]


def download(asset, path):
    print(f"正在下載 {asset['name']} ...", flush=True)
    digest = hashlib.sha256()
    with urlopen(asset["browser_download_url"], timeout=60) as src, path.open("wb") as dst:
        while chunk := src.read(1024 * 1024):
            digest.update(chunk)
            dst.write(chunk)
    if asset.get("digest") != "sha256:" + digest.hexdigest():
        raise RuntimeError("SHA-256 驗證失敗，已停止安裝。")


def run_installer(path, check_only):
    system = Path(os.environ["SystemRoot"]) / "System32"
    powershell = system / "WindowsPowerShell/v1.0/powershell.exe"
    # 透過環境變數傳入檔案路徑，避免空格和特殊字元影響命令。
    command = r"""
        $ErrorActionPreference = 'Stop'
        $env:PSModulePath = "$PSHOME\Modules"
        $sig = Get-AuthenticodeSignature -LiteralPath $env:PS7_MSI
        if ($sig.Status -ne 'Valid' -or
            $sig.SignerCertificate.GetNameInfo('SimpleName', $false) -ne 'Microsoft Corporation') {
            exit 90001
        }
    """
    if not check_only:
        command += r"""
            $options = '/i "{0}" /passive /norestart ADD_PATH=1' -f $env:PS7_MSI
            $process = Start-Process -FilePath "$env:SystemRoot\System32\msiexec.exe" `
                -ArgumentList $options -Verb RunAs -Wait -PassThru
            exit $process.ExitCode
        """
    result = subprocess.run(
        [str(powershell), "-NoProfile", "-NonInteractive", "-Command", command],
        env={**os.environ, "PS7_MSI": str(path)},
    )
    if result.returncode == 90001:
        raise RuntimeError("無法驗證 Microsoft 數位簽章，已停止安裝。")
    if check_only and result.returncode:
        raise RuntimeError("無法完成數位簽章驗證。")
    if result.returncode not in (0, 3010):
        raise RuntimeError(f"安裝失敗或已取消，錯誤碼為 {result.returncode}。")
    return result.returncode


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="只下載並驗證安裝檔，不安裝。")
    args = parser.parse_args()
    if sys.platform != "win32":
        raise RuntimeError("請在 Windows 執行此指令碼。")

    program_files = os.environ.get("ProgramW6432") or os.environ["ProgramFiles"]
    target = Path(program_files) / "PowerShell/7/pwsh.exe"
    store = Path(os.environ["LOCALAPPDATA"]) / "Microsoft/WindowsApps/pwsh.exe"
    if not args.check:
        for exe in (target, store):
            version = installed_version(exe)
            if version:
                print(f"已安裝 PowerShell {version}，略過安裝。")
                return

    machine = os.environ.get("PROCESSOR_ARCHITEW6432") or platform.machine()
    arch = {"amd64": "x64", "arm64": "arm64"}.get(machine.lower())
    if not arch:
        raise RuntimeError(f"不支援此處理器架構 {machine}。")
    asset = latest_msi(arch)
    with tempfile.TemporaryDirectory() as folder:
        path = Path(folder) / asset["name"]
        download(asset, path)
        if not args.check:
            print("正在驗證數位簽章。請在 Windows 提示時允許安裝。", flush=True)
        code = run_installer(path, args.check)

    if args.check:
        print("SHA-256 和 Microsoft 數位簽章驗證成功。未執行安裝。")
    elif code == 3010:
        print("請重新啟動電腦以完成安裝。")
    else:
        version = installed_version(target)
        if not version:
            raise RuntimeError(f"安裝程式已結束，但無法確認版本。請檢查 {target}")
        print(f"已安裝 PowerShell {version}。請開啟新的終端機，輸入 pwsh。")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, KeyError, RuntimeError, subprocess.SubprocessError) as exc:
        sys.exit(f"錯誤：{exc}")
