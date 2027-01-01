# REST API contract test against the running program, both profiles
# (requirements V-TST-2, V-PRX-9; doc/rest-api-toteutus.md 12.12.2).
# Windows PowerShell 5.1.
#
#   .\run-contract.ps1 -Domain hk -Caddy C:\tools\caddy.exe
#   .\run-contract.ps1 -Domain relay -Caddy C:\tools\caddy.exe
#   .\run-contract.ps1 -Domain hk -NoProxy        # direct profile only
#
# 1. Tests/load/GenerateLoadData.java writes a small competition folder
#    (%LOCALAPPDATA%\tulospalvelu-dev\contract\<domain>).
#    The script adds data entry to its restapi.xml (phase 5): entry.enabled,
#    entry.source = primary (no main computer to check), DNS only, and a key
#    with the role entry and without force.
# 2. HkKisaWin or ViestiWin (TPexe) opens it with RESTAPI=1 (port 8080).
# 3. contract.py checks every operation directly on 127.0.0.1:8080.
# 4. The proxy package (proxy/tools/paketoi.py) runs in Caddy on
#    127.0.0.1:8090 and contract.py checks the same through it.
# 5. The program is closed through its own exit dialog.
# Reports: Tests/contract/results/<label>-<domain>-<profile>.md (local, not
# in version control).
#
# Needs: JBang, the GUI programs built (RADStudio10/build-gui.ps1), the
# C++Builder runtime (-RuntimePath), Python with the locked description
# tools (doc/api/tools/requirements.lock; -Python or TP_PYTHON) and for the
# proxy profile Caddy 2 (-Caddy). The PDF lists need the printer
# "Microsoft Print to PDF" (documents.pdf_printer).

param(
	[ValidateSet('hk', 'relay')] [string]$Domain = 'hk',
	[int]$Count = 200,
	[switch]$NoProxy,
	[string]$Label = '',
	[string]$DataRoot = "$env:LOCALAPPDATA\tulospalvelu-dev\contract",
	[string]$JBang = '',
	[string]$Caddy = '',
	[string]$Python = $env:TP_PYTHON,
	[string]$RuntimePath = 'C:\Program Files (x86)\Embarcadero\Studio\37.0\bin;C:\Users\Public\Documents\Embarcadero\Studio\37.0\Bpl'
)

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$v52 = Resolve-Path (Join-Path $here '..\..')
$repo = Resolve-Path (Join-Path $v52 '..\..')
$opsKey = 'load-test-operations'   # written into restapi.xml by GenerateLoadData.java
$safetyKey = 'load-test-safety'
$entryKey = 'contract-test-entry'

if (-not $JBang) {
	$c = Get-Command jbang -ErrorAction SilentlyContinue
	$JBang = if ($c) { $c.Source } else { "$env:LOCALAPPDATA\tulospalvelu-dev\jbang\bin\jbang.cmd" }
}
if (-not (Test-Path $JBang)) { throw "JBang not found: give -JBang" }
if (-not $Python) { $Python = 'python' }
if (-not $NoProxy) {
	if (-not $Caddy) { $c = Get-Command caddy -ErrorAction SilentlyContinue; if ($c) { $Caddy = $c.Source } }
	if (-not $Caddy -or -not (Test-Path $Caddy)) { throw "Caddy not found: give -Caddy or -NoProxy" }
}
if (-not $Label) { $Label = (git -C $repo rev-parse --short HEAD).Trim() }

$exe = if ($Domain -eq 'hk') { Join-Path $repo 'TPexe\Hk\V521\HkKisaWin.exe' } else { Join-Path $repo 'TPexe\Juk\V521\ViestiWin.exe' }
if (-not (Test-Path $exe)) { throw "$exe not found: build the GUI programs first" }

Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices;
public class TpContractClose {
  public delegate bool EP(IntPtr h, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumWindows(EP f, IntPtr l);
  [DllImport("user32.dll")] public static extern bool EnumChildWindows(IntPtr p, EP f, IntPtr l);
  [DllImport("user32.dll")] public static extern int GetWindowThreadProcessId(IntPtr h, out int pid);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetWindowText(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll", CharSet=CharSet.Unicode)] public static extern int GetClassName(IntPtr h, StringBuilder s, int n);
  [DllImport("user32.dll")] public static extern IntPtr SendMessage(IntPtr h, uint m, IntPtr w, IntPtr l);
  // The "yes" button of a confirmation dialog of process pid ("Kyll&a" / "&Yes").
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
		$b = [TpContractClose]::FindYes($p.Id)
		if ($b -ne [IntPtr]::Zero) { [void][TpContractClose]::SendMessage($b, 0xF5, [IntPtr]::Zero, [IntPtr]::Zero) }
	}
	if (-not $p.WaitForExit(15000)) { Write-Warning "program did not exit; stopping it"; Stop-Process -Id $p.Id -Force }
}

# Native tools write progress to stderr; in Windows PowerShell 5.1 that is
# an error record, which must not stop the run.
function Invoke-Native([string]$exe, [object[]]$argv) {
	$old = $ErrorActionPreference
	$ErrorActionPreference = 'Continue'
	try { & $exe @argv 2>&1 | ForEach-Object { "$_" } | Out-Host }
	finally { $ErrorActionPreference = $old }
	return $LASTEXITCODE
}

function Wait-Url($url, $seconds) {
	$until = (Get-Date).AddSeconds($seconds)
	while ((Get-Date) -lt $until) {
		try { if ((Invoke-WebRequest $url -UseBasicParsing -TimeoutSec 5).StatusCode -eq 200) { return $true } } catch {}
		Start-Sleep -Milliseconds 500
	}
	return $false
}

# 1. Data
$data = Join-Path $DataRoot $Domain
$rc = Invoke-Native $JBang @((Join-Path $v52 'Tests\load\GenerateLoadData.java'), '--domain', $Domain, '--variant', 'many',
	'--count', $Count, '--shootings', 4, '--out', $data)
if ($rc -ne 0) { throw "GenerateLoadData failed" }
$xmlPath = Join-Path $data 'restapi.xml'
$sha = [Security.Cryptography.SHA256]::Create()
$entryHash = (($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($entryKey)) | ForEach-Object { $_.ToString('x2') }) -join '')
$xml = [IO.File]::ReadAllText($xmlPath)
$xml = $xml.Replace('</auth>', "  <key client_id=`"contract-entry`" description=`"Contract test data entry`" sha256=`"$entryHash`" roles=`"entry`"/>`n  </auth>")
$xml = $xml.Replace('</restapi>', "  <entry enabled=`"yes`" source=`"primary`" operations=`"dns,start_time,badge,penalties,runner`"/>`n</restapi>")
[IO.File]::WriteAllText($xmlPath, $xml, (New-Object Text.UTF8Encoding($false)))
New-Item -ItemType Directory -Force (Join-Path $here 'results') | Out-Null

$program = $null
$caddyProc = $null
$rc = 0
try {
	# 2. Program
	$env:PATH = "$RuntimePath;$env:PATH"
	$program = Start-Process -FilePath $exe -WorkingDirectory $data -PassThru
	if (-not (Wait-Url 'http://127.0.0.1:8080/api/v1/status' 120)) { throw "the API did not become ready" }

	$profiles = @(@{ Name = 'direct'; Base = 'http://127.0.0.1:8080' })
	if (-not $NoProxy) {
		# 4. Proxy, as in Tests/load/run-load.ps1
		$pk = Join-Path $DataRoot 'proxy'
		if (Test-Path $pk) { Remove-Item -Recurse -Force $pk }
		New-Item -ItemType Directory $pk | Out-Null
		$null = Invoke-Native $Python @('-I', (Join-Path $repo 'proxy\tools\paketoi.py'), 'paketoi', '--version', 'contract', '--out', $pk)
		Expand-Archive (Join-Path $pk 'tulospalvelu-proxy-contract.zip') $pk
		$pkg = Join-Path $pk 'tulospalvelu-proxy'
		$cf = Get-Content (Join-Path $pkg 'Caddyfile') -Raw
		$cf = $cf.Replace('http://USER_NETWORK_ADDRESS:80', 'http://127.0.0.1:8090').Replace('bind USER_NETWORK_ADDRESS', 'bind 127.0.0.1').Replace('auto_https off', "auto_https off`n`tadmin off")
		[IO.File]::WriteAllText((Join-Path $pkg 'Caddyfile.contract'), $cf)
		$env:TULOSPALVELU_PROXY_ROOT = $pkg
		$caddyProc = Start-Process -FilePath $Caddy -ArgumentList 'run', '--config', 'Caddyfile.contract', '--adapter', 'caddyfile' -WorkingDirectory $pkg -PassThru -WindowStyle Hidden
		if (-not (Wait-Url 'http://127.0.0.1:8090/api/v1/status' 60)) { throw "Caddy did not pass the API through" }
		$profiles += @{ Name = 'proxy'; Base = 'http://127.0.0.1:8090' }
	}

	# 3. and 4. Contract
	foreach ($p in $profiles) {
		$report = Join-Path $here ("results\{0}-{1}-{2}.md" -f $Label, $Domain, $p.Name)
		$r = Invoke-Native $Python @('-I', (Join-Path $here 'contract.py'), '--base', $p.Base, '--domain', $Domain,
			'--safety-key', $safetyKey, '--ops-key', $opsKey, '--entry-key', $entryKey, '--profile', $p.Name,
			'--report', $report)
		Write-Host "report: $report"
		if ($r -ne 0) { $rc = 1 }
	}
}
finally {
	if ($caddyProc -and -not $caddyProc.HasExited) { Stop-Process -Id $caddyProc.Id -Force }
	if ($program) { Stop-Program $program }
}
exit $rc
