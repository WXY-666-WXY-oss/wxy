# ============================================================
# 一键烧录 FreeRTOS 主程序到野火指南者 STM32F103ZET6
# 用法：在文件上右键 -> 使用 PowerShell 运行
#       或在 PowerShell 中执行： powershell -ExecutionPolicy Bypass -File "一键烧录_FreeRTOS.ps1"
# 工具链：Keil(armcc) 编译 + mcuisp 串口 ISP(COM3/CH340) 烧录
# ============================================================

$ErrorActionPreference = "Stop"

$ProjectDir  = "D:\WXY\Demo_Code"
$UvProj      = "$ProjectDir\Project\RVMDK（uv4）\iSO-STM32.uvprojx"
$HexSrc      = "$ProjectDir\Output\Task09_FreeRTOS.hex"
$HexDesktop  = "C:\Users\武星\Desktop\FreeRTOS_Task09.hex"
$McuispExe   = "C:\Users\武星\Desktop\mcuisp.exe"
$McuispCfg   = "C:\Users\武星\Desktop\mcuispConfig.ini"
$UV4         = "C:\Keil_v5\UV4\UV4.exe"
$BuildLog    = "$ProjectDir\Output\build_freertos.log"

function Write-Tip($msg) { Write-Host "[提示] $msg" -ForegroundColor Cyan }
function Write-Ok($msg)  { Write-Host "[ OK ] $msg" -ForegroundColor Green }
function Write-Err($msg) { Write-Host "[错误] $msg" -ForegroundColor Red }

Write-Host "===================================================="
Write-Host " FreeRTOS 主程序 一键编译 + 烧录"
Write-Host "===================================================="

# ---- 第 0 步：处理中文 TEMP 导致 armcc 内联汇编无法生成 port.o 的问题 ----
# armcc 编译 port.c 的内联汇编时会调用系统汇编器，TEMP/TMP 路径含中文会静默失败。
# 这里临时把 TEMP/TMP 指向纯英文目录，编译完再恢复（同时写入进程环境）。
$asciiTmp = "C:\wxy_tmp"
if (-not (Test-Path $asciiTmp)) { New-Item -ItemType Directory -Path $asciiTmp -Force | Out-Null }
$oldTemp = $env:TEMP
$oldTmp  = $env:TMP
$env:TEMP = $asciiTmp
$env:TMP  = $asciiTmp

# ---- 第 1 步：用 Keil 命令行重新编译工程 ----
Write-Tip "正在用 Keil 编译工程（确保 main.c 的 DEMO_SELECT = DEMO_FREERTOS）..."
if (-not (Test-Path $UV4)) { Write-Err "找不到 Keil UV4.exe：$UV4"; exit 1 }

Push-Location (Split-Path $UvProj)
& $UV4 -j0 -b $UvProj -t "代码模板" -o $BuildLog | Out-Null
$code = $LASTEXITCODE
Pop-Location

# 恢复 TEMP/TMP
$env:TEMP = $oldTemp
$env:TMP  = $oldTmp

if ($code -ne 0) {
    Write-Err "编译失败（UV4 退出码 $code）。请查看日志：$BuildLog"
    if (Test-Path $BuildLog) { Get-Content $BuildLog | Select-Object -Last 30 }
    exit 1
}
if (-not (Test-Path $HexSrc)) { Write-Err "编译未生成 hex：$HexSrc"; exit 1 }
Write-Ok "编译成功，固件已生成：$HexSrc"

# ---- 第 2 步：复制 hex 到桌面（方便 mcuisp 加载，避免中文长路径） ----
Copy-Item -LiteralPath $HexSrc -Destination $HexDesktop -Force
Write-Ok "已复制固件到桌面：$HexDesktop"

# ---- 第 3 步：自动改写 mcuisp 配置，指向新 hex（保留原有 COM 口/波特率/校验设置） ----
if (Test-Path $McuispCfg) {
    $cfg = Get-Content -LiteralPath $McuispCfg -Encoding UTF8
    $cfg = $cfg | ForEach-Object {
        if ($_ -match '^FileName=') { "FileName=$HexDesktop" } else { $_ }
    }
    # 确保不写选项字节（A5 是读保护，会锁片），校验保持开启
    $cfg = $cfg | ForEach-Object {
        if ($_ -match '^cbSTMWriteOption=') { "cbSTMWriteOption=0" } else { $_ }
    }
    $cfg = $cfg | ForEach-Object {
        if ($_ -match '^cbVerify=') { "cbVerify=1" } else { $_ }
    }
    Set-Content -LiteralPath $McuispCfg -Value $cfg -Encoding UTF8
    Write-Ok "已更新 mcuisp 配置：固件指向 FreeRTOS_Task09.hex，校验开、不写选项字节"
} else {
    Write-Tip "未找到 mcuisp 配置文件，请手动在 mcuisp 里加载桌面上的 $HexDesktop"
}

# ---- 第 4 步：打开 mcuisp，等待用户点“开始编程” ----
if (Test-Path $McuispExe) {
    Write-Tip "正在打开 mcuisp，请在软件里确认端口后点【开始编程】"
    Start-Process -FilePath $McuispExe
} else {
    Write-Err "找不到 mcuisp.exe：$McuispExe，请手动打开并加载 $HexDesktop"
}

Write-Host ""
Write-Host "====================================================" -ForegroundColor Yellow
Write-Host " 接下来的手动步骤（重要）：" -ForegroundColor Yellow
Write-Host "  1) 让开发板进入 ISP 模式：BOOT0 接 3.3V、BOOT1 接 GND，按一次复位" -ForegroundColor Yellow
Write-Host "     （若板子支持 DTR/RTS 一键下载，可跳过此步）" -ForegroundColor Yellow
Write-Host "  2) mcuisp 里点【读器件信息】，确认连上芯片（端口 COM3 / CH340）" -ForegroundColor Yellow
Write-Host "  3) 确认已加载 FreeRTOS_Task09.hex，保持【校验】勾选、不勾【写选项字节】" -ForegroundColor Yellow
Write-Host "  4) 点【开始编程】，等待烧录 + 校验完成" -ForegroundColor Yellow
Write-Host "  5) 烧完把 BOOT0 接回 GND 再复位，程序才会运行" -ForegroundColor Yellow
Write-Host "  6) 串口 115200 应看到 'FreeRTOS MAIN TASK (5 sub-tasks)' 横幅" -ForegroundColor Yellow
Write-Host "====================================================" -ForegroundColor Yellow
