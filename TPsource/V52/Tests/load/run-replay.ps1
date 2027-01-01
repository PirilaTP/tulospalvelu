# Replays a finished HK competition to HkKisaWin so that it can be watched
# through the REST API and its applications (CIS, mobile status).
# Windows PowerShell 5.1. See README.md, section "Replay of a competition".
#
#   .\run-replay.ps1 -Source C:\data\kisa -Minutes 10
#   .\run-replay.ps1 -Source C:\data\kisa -Minutes 10 -Proxy -Caddy C:\tools\caddy.exe
#
# 1. replay-results.py prepare: a copy of -Source without results in
#    -Folder (default %LOCALAPPDATA%\tulospalvelu-dev\replay).
# 2. HkKisaWin (TPexe) opens it with RESTAPI=1 (port 8080) and a
#    receive-only UDP connection on -UdpPort.
# 3. -Proxy: the proxy package runs in Caddy on 127.0.0.1:8090 (CIS at
#    /app/cis/).
# 4. replay-results.py send: the results of -Source in race order,
#    compressed to -Minutes.
# 5. replay-results.py check: the result in the program equals -Source.
# The program and Caddy are left running for viewing; -Close closes them.
#
# Needs: the GUI programs built (RADStudio10/build-gui.ps1), the C++Builder
# runtime (-RuntimePath), Python 3.8+ (-Python or TP_PYTHON; no packages),
# for -Proxy Caddy 2 (-Caddy). Ports 8080 and -UdpPort (and 8090) free.

param(
	[Parameter(Mandatory = $true)] [string]$Source,
	[double]$Minutes = 10,
	[string]$Folder = "$env:LOCALAPPDATA\tulospalvelu-dev\replay",
	[int]$UdpPort = 15901,
	[int]$Stage = 1,
	[switch]$Proxy,
	[switch]$Close,
	[switch]$Quiet,
	[string]$Caddy = '',
	[string]$Python = $env:TP_PYTHON,
	[string]$RuntimePath = 'C:\Program Files (x86)\Embarcadero\Studio\37.0\bin;C:\Users\Public\Documents\Embarcadero\Studio\37.0\Bpl'
)

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$repo = Resolve-Path (Join-Path $here '..\..\..\..')
$tool = Join-Path $here 'replay-results.py'
$exe = Join-Path $repo 'TPexe\Hk\V521\HkKisaWin.exe'
if (-not (Test-Path $exe)) { throw "$exe not found: build the GUI programs first" }
if (-not (Test-Path (Join-Path $Source 'KILP.DAT'))) { throw "$Source\KILP.DAT not found" }

# Python: -Python, TP_PYTHON, the py launcher or python on PATH (not the
# Microsoft Store stub in WindowsApps).
$pyArgs = @()
if (-not $Python) {
	$c = Get-Command py -ErrorAction SilentlyContinue
	if ($c) { $Python = $c.Source; $pyArgs = @('-3') }
	else {
		$c = Get-Command python -ErrorAction SilentlyContinue | Where-Object { $_.Source -notmatch 'WindowsApps' } | Select-Object -First 1
		if ($c) { $Python = $c.Source } else { throw "Python not found: give -Python" }
	}
}

function Invoke-Tool([object[]]$argv) {
	$old = $ErrorActionPreference
	$ErrorActionPreference = 'Continue'
	try { & $Python @pyArgs -I $tool @argv 2>&1 | ForEach-Object { "$_" } | Out-Host }
	finally { $ErrorActionPreference = $old }
	return $LASTEXITCODE
}

# Closing through the program's own exit dialog (as in run-load.ps1).
Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices;
public class TpReplayClose {
  public delegate bool EP(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EP f, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EP f, IntPtr l);
  [DllImport("user32.dll")] public static extern int GetWindowThreadProcessId(IntPtr h, out int pid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  public static IntPtr FindYes(int pid) {
    IntPtr found = IntPtr.Zero;
    EnumWindows((h,l) => { int p; GetWindowThreadProcessId(h, out p); if (p==pid) {
      var c=new StringBuilder(64); GetClassName(h,c,64); if (c.ToString()=="#32770") {
        EnumChildWindows(h, (h2,l2)=>{ var t=new StringBuilder(64); GetWindowText(h2,t,64);
          string s=t.ToString().Replace("&",""); if (s.StartsWith("Kyll") || s=="Yes") found=h2; return true;}, IntPtr.Zero); } }
      return true; }, IntPtr.Zero);
    return found; } }
"@

function Stop-Program($p) {
	if ($p.HasExited) { return }
	$null = $p.CloseMainWindow()
	for ($i = 0; $i -lt 20 -and -not $p.HasExited; $i++) {
		Start-Sleep -Milliseconds 500
		$b = [TpReplayClose]::FindYes($p.Id)
		if ($b -ne [IntPtr]::Zero) { [void][TpReplayClose]::SendMessage($b, 0xF5, [IntPtr]::Zero, [IntPtr]::Zero) }
	}
	if (-not $p.WaitForExit(15000)) { Write-Warning "program did not exit; stopping it"; Stop-Process -Id $p.Id -Force }
}

function Wait-Url($url, $seconds) {
	$until = (Get-Date).AddSeconds($seconds)
	while ((Get-Date) -lt $until) {
		# status needs role commentator: the replay's CIS key (replay-results.py CIS_KEY)
		try { if ((Invoke-WebRequest $url -UseBasicParsing -TimeoutSec 5 -Headers @{ Authorization = 'Bearer replay-cis' }).StatusCode -eq 200) { return $true } } catch {}
		Start-Sleep -Milliseconds 500
	}
	return $false
}

foreach ($port in 8080, 8090) {
	if ($port -eq 8090 -and -not $Proxy) { continue }
	if (Get-NetTCPConnection -LocalPort $port -State Listen -ErrorAction SilentlyContinue) { throw "port $port is in use: close the program or Caddy using it" }
}
if (Get-NetUDPEndpoint -LocalPort $UdpPort -ErrorAction SilentlyContinue) { throw "UDP port $UdpPort is in use" }

# 1. Start state
if (Test-Path $Folder) { Remove-Item -Recurse -Force $Folder }
if ((Invoke-Tool @('prepare', '--src', $Source, '--out', $Folder, '--udp-port', $UdpPort, '--stage', $Stage)) -ne 0) { throw "prepare failed" }

# 2. Program
$env:PATH = "$RuntimePath;$env:PATH"
$program = Start-Process -FilePath $exe -WorkingDirectory $Folder -PassThru
if (-not (Wait-Url 'http://127.0.0.1:8080/api/v1/status' 120)) { throw "the API did not become ready" }
Write-Host "HkKisaWin ready (pid $($program.Id)), API http://127.0.0.1:8080/api/v1/"

# 3. Proxy
$caddyProc = $null
if ($Proxy) {
	if (-not $Caddy) { $c = Get-Command caddy -ErrorAction SilentlyContinue; if ($c) { $Caddy = $c.Source } }
	if (-not $Caddy -or -not (Test-Path $Caddy)) { throw "Caddy not found: give -Caddy" }
	$pk = "$Folder-proxy"
	if (Test-Path $pk) { Remove-Item -Recurse -Force $pk }
	New-Item -ItemType Directory $pk | Out-Null
	$old = $ErrorActionPreference; $ErrorActionPreference = 'Continue'
	& $Python @pyArgs -I (Join-Path $repo 'proxy\tools\paketoi.py') paketoi --version replay --out $pk 2>&1 | ForEach-Object { "$_" } | Out-Host
	$ErrorActionPreference = $old
	Expand-Archive (Join-Path $pk 'tulospalvelu-proxy-replay.zip') $pk
	$pkg = Join-Path $pk 'tulospalvelu-proxy'
	$cf = Get-Content (Join-Path $pkg 'Caddyfile') -Raw
	$cf = $cf.Replace('http://USER_NETWORK_ADDRESS:80', 'http://127.0.0.1:8090').Replace('bind USER_NETWORK_ADDRESS', 'bind 127.0.0.1').Replace('auto_https off', "auto_https off`n`tadmin off")
	[IO.File]::WriteAllText((Join-Path $pkg 'Caddyfile.local'), $cf)
	$env:TULOSPALVELU_PROXY_ROOT = $pkg
	$caddyProc = Start-Process -FilePath $Caddy -ArgumentList 'run', '--config', 'Caddyfile.local', '--adapter', 'caddyfile' -WorkingDirectory $pkg -PassThru -WindowStyle Hidden
	if (-not (Wait-Url 'http://127.0.0.1:8090/api/v1/status' 60)) { throw "Caddy did not pass the API through" }
	Write-Host "Caddy ready (pid $($caddyProc.Id)): CIS http://127.0.0.1:8090/app/cis/, mobile status http://127.0.0.1:8090/app/mobile-status/"
}

# 4. Replay and 5. check
$sendArgs = @('send', '--src', $Source, '--minutes', $Minutes, '--port', $UdpPort, '--stage', $Stage)
if ($Quiet) { $sendArgs += '--quiet' }
$rc = Invoke-Tool $sendArgs
if ($rc -eq 0) { $rc = Invoke-Tool @('check', '--src', $Source, '--out', $Folder, '--stage', $Stage) }

if ($Close) {
	if ($caddyProc -and -not $caddyProc.HasExited) { Stop-Process -Id $caddyProc.Id -Force }
	Stop-Program $program
} else {
	Write-Host "Left running: HkKisaWin pid $($program.Id)$(if ($caddyProc) { ", Caddy pid $($caddyProc.Id)" })."
}
exit $rc
