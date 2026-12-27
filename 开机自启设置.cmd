@echo off
setlocal DisableDelayedExpansion
chcp 65001 >nul
set "PIXELDESK_FOLDER=%~dp0"
set "PIXELDESK_ACTION=ask"
if /i "%~1"=="/enable" set "PIXELDESK_ACTION=1"
if /i "%~1"=="/disable" set "PIXELDESK_ACTION=2"
if /i "%~1"=="/status" set "PIXELDESK_ACTION=0"
"%SystemRoot%\System32\WindowsPowerShell\v1.0\powershell.exe" -NoLogo -NoProfile -Command ^
  "$ErrorActionPreference='Stop';" ^
  "try {" ^
  "  $exe=Join-Path $env:PIXELDESK_FOLDER '猫猫桌面.exe';" ^
  "  $name='猫猫桌面'; $path='Software\Microsoft\Windows\CurrentVersion\Run';" ^
  "  $user=[Microsoft.Win32.Registry]::CurrentUser; $key=$user.OpenSubKey($path);" ^
  "  $value=if($key){$key.GetValue($name); $key.Dispose()};" ^
  "  $target=([string][char]34)+$exe+[char]34;" ^
  "  Write-Host '猫猫桌面 · 开机自启设置' -ForegroundColor Cyan;" ^
  "  Write-Host '仅对当前 Windows 账号生效，登录后启动。';" ^
  "  Write-Host ('当前程序  '+$exe);" ^
  "  if($null -eq $value){Write-Host '当前状态  未开启'}" ^
  "  elseif($value -eq $target){Write-Host '当前状态  已开启' -ForegroundColor Green}" ^
  "  elseif($value -is [string] -and $value -match '^\x22[^\x22]+\\猫猫桌面\.exe\x22$'){Write-Host ('已登记其他目录  '+$value); Write-Host '选择开启会改用当前目录。' -ForegroundColor Yellow}" ^
  "  else{throw '已有同名的其他启动项，已保留原设置。'};" ^
  "  $action=$env:PIXELDESK_ACTION;" ^
  "  if($action -eq 'ask'){" ^
  "    Write-Host ''; Write-Host '  1  开启自启     2  关闭自启     0  退出';" ^
  "    $action=Read-Host '请输入数字并回车';" ^
  "  };" ^
  "  if($action -eq '0' -or !$action){exit 0};" ^
  "  if($action -eq '1'){" ^
  "    if(!(Test-Path -LiteralPath $exe -PathType Leaf)){throw '请先完整解压，并把脚本和猫猫桌面.exe 放在同一文件夹。'};" ^
  "    $key=$user.CreateSubKey($path);" ^
  "    try{$key.SetValue($name,$target,[Microsoft.Win32.RegistryValueKind]::String); if($key.GetValue($name) -ne $target){throw '启动项校验失败。'}}finally{$key.Dispose()};" ^
  "    Write-Host '已开启，下次登录 Windows 时自动运行。' -ForegroundColor Green;" ^
  "  }elseif($action -eq '2'){" ^
  "    if($null -ne $value){" ^
  "      $key=$user.OpenSubKey($path,$true);" ^
  "      try{if($key.GetValue($name) -ne $value){throw '启动项已变更，请重新运行。'}; $key.DeleteValue($name,$false); if($null -ne $key.GetValue($name)){throw '关闭失败。'}}finally{$key.Dispose()};" ^
  "    };" ^
  "    Write-Host '已关闭开机自启。' -ForegroundColor Green;" ^
  "  }else{throw '选项无效，本次未修改设置。'};" ^
  "}catch{Write-Host $_.Exception.Message -ForegroundColor Red; exit 1}"
set "result=%errorlevel%"
if /i "%PIXELDESK_ACTION%"=="ask" pause
exit /b %result%
