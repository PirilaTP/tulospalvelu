# Data entry on an API computer that is a copy of the main computer: two
# programs on this computer, linked by the program's own UDP data transfer
# (requirements V-VKA-1..5, V-SYO-23; doc/rest-api-toteutus.md 13.11).
# Windows PowerShell 5.1.
#
#   .\run-replica.ps1 -Domain hk
#   .\run-replica.ps1 -Domain relay
#
# 1. Tests/load/GenerateLoadData.java writes one competition; it is copied
#    to two folders under %LOCALAPPDATA%\tulospalvelu-dev\replica\<domain>:
#    primary (main computer, API on 8081, entry.source = primary) and
#    replica (API computer, API on 8080, entry.source = replica).
#    laskenta.cfg links them: YHTEYS1=UDP:<own port>:127.0.0.1:<other port>.
# 2. Both programs start; replica.py --phase sync checks the link state and
#    entries both ways.
# 3. The primary is closed; --phase down: an entry is queued, and the next
#    one after entry.max_stale_s is refused (503 stale_replica).
# 4. The primary starts again; --phase up: the queued entry arrives.
# 5. --phase undo puts the changes back; both programs are closed.
#
# Needs: JBang, the GUI programs built, the C++Builder runtime (-RuntimePath)
# and Python 3. Local UDP ports 15911 and 15912.

param(
	[ValidateSet('hk', 'relay')] [string]$Domain = 'hk',
	[int]$Count = 200,
	[string]$DataRoot = "$env:LOCALAPPDATA\tulospalvelu-dev\replica",
	[string]$JBang = '',
	[string]$Python = $env:TP_PYTHON,
	[int]$MaxStaleS = 5,
	[string]$RuntimePath = 'C:\Program Files (x86)\Embarcadero\Studio\37.0\bin;C:\Users\Public\Documents\Embarcadero\Studio\37.0\Bpl'
)

$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$v52 = Resolve-Path (Join-Path $here '..\..')
$repo = Resolve-Path (Join-Path $v52 '..\..')
$opsKey = 'load-test-operations'   # written into restapi.xml by GenerateLoadData.java
$entryKey = 'contract-test-entry'

if (-not $JBang) {
	$c = Get-Command jbang -ErrorAction SilentlyContinue
	$JBang = if ($c) { $c.Source } else { "$env:LOCALAPPDATA\tulospalvelu-dev\jbang\bin\jbang.cmd" }
}
if (-not (Test-Path $JBang)) { throw "JBang not found: give -JBang" }
if (-not $Python) { $Python = 'python' }
$exe = if ($Domain -eq 'hk') { Join-Path $repo 'TPexe\Hk\V521\HkKisaWin.exe' } else { Join-Path $repo 'TPexe\Juk\V521\ViestiWin.exe' }
if (-not (Test-Path $exe)) { throw "$exe not found: build the GUI programs first" }

Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices;
public class TpReplicaClose {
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
	if (-not $p -or $p.HasExited) { return }
	$null = $p.CloseMainWindow()
	for ($i = 0; $i -lt 20 -and -not $p.HasExited; $i++) {
		Start-Sleep -Milliseconds 500
		$b = [TpReplicaClose]::FindYes($p.Id)
		if ($b -ne [IntPtr]::Zero) { [void][TpReplicaClose]::SendMessage($b, 0xF5, [IntPtr]::Zero, [IntPtr]::Zero) }
	}
	if (-not $p.WaitForExit(15000)) { Write-Warning "program did not exit; stopping it"; Stop-Process -Id $p.Id -Force }
}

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
$root = Join-Path $DataRoot $Domain
if (Test-Path $root) { Remove-Item -Recurse -Force $root }
$gen = Join-Path $root 'generated'
$rc = Invoke-Native $JBang @((Join-Path $v52 'Tests\load\GenerateLoadData.java'), '--domain', $Domain, '--variant', 'many',
	'--count', $Count, '--shootings', 4, '--out', $gen)
if ($rc -ne 0) { throw "GenerateLoadData failed" }
$sha = [Security.Cryptography.SHA256]::Create()
$entryHash = (($sha.ComputeHash([Text.Encoding]::UTF8.GetBytes($entryKey)) | ForEach-Object { $_.ToString('x2') }) -join '')
$dirs = @{}
foreach ($role in 'primary', 'replica') {
	$d = Join-Path $root $role
	Copy-Item -Recurse $gen $d
	$dirs[$role] = $d
	$port = if ($role -eq 'primary') { 8081 } else { 8080 }
	$own = if ($role -eq 'primary') { 15911 } else { 15912 }
	$other = if ($role -eq 'primary') { 15912 } else { 15911 }
	$kone = if ($role -eq 'primary') { 'PK' } else { 'RK' }
	$xmlPath = Join-Path $d 'restapi.xml'
	$xml = [IO.File]::ReadAllText($xmlPath)
	$xml = $xml.Replace('port="8080"', "port=`"$port`"")
	$xml = $xml.Replace('</auth>', "  <key client_id=`"replica-entry`" description=`"Replica test data entry`" sha256=`"$entryHash`" roles=`"entry`"/>`n  </auth>")
	$xml = $xml.Replace('</restapi>', "  <entry enabled=`"yes`" source=`"$role`" max_stale_s=`"$MaxStaleS`" operations=`"dns,start_time,badge,penalties,runner`"/>`n</restapi>")
	[IO.File]::WriteAllText($xmlPath, $xml, (New-Object Text.UTF8Encoding($false)))
	$cfgPath = Join-Path $d 'laskenta.cfg'
	[IO.File]::AppendAllText($cfgPath, "KONE=$kone`r`nYHTEYS1=UDP:${own}:127.0.0.1:$other`r`n", [Text.Encoding]::ASCII)
	# Init.cfg names laskenta.cfg with its full path: point it at the copy.
	[IO.File]::WriteAllText((Join-Path $d 'Init.cfg'), "TULOSP`r`nAVAA`r`nCFG=$cfgPath`r`n", [Text.Encoding]::GetEncoding(28591))
}
$state = Join-Path $root 'replica-state.json'
$env:PATH = "$RuntimePath;$env:PATH"

function Start-Role($role) {
	$p = Start-Process -FilePath $exe -WorkingDirectory $dirs[$role] -PassThru
	$port = if ($role -eq 'primary') { 8081 } else { 8080 }
	# On a restart the program asks whether to keep the messages of
	# COMFILE.DAT ("Tietojen sailyttaminen"); keep them, as an operator would.
	$until = (Get-Date).AddSeconds(120)
	while ((Get-Date) -lt $until) {
		if (Wait-Url "http://127.0.0.1:$port/api/v1/status" 2) { return $p }
		$b = [TpReplicaClose]::FindYes($p.Id)
		if ($b -ne [IntPtr]::Zero) {
			Write-Host "$role`: answered yes to a start-up question"
			[void][TpReplicaClose]::SendMessage($b, 0xF5, [IntPtr]::Zero, [IntPtr]::Zero)
		}
	}
	throw "the $role API did not become ready"
}

function Invoke-Phase($phase) {
	$r = Invoke-Native $Python @('-I', (Join-Path $here 'replica.py'), '--phase', $phase, '--domain', $Domain,
		'--entry-key', $entryKey, '--ops-key', $opsKey, '--max-stale', $MaxStaleS, '--state', $state)
	if ($r -ne 0) { $script:rc = 1 }
}

$primary = $null
$replica = $null
$rc = 0
try {
	# 2. Both running
	$primary = Start-Role 'primary'
	$replica = Start-Role 'replica'
	Invoke-Phase 'sync'
	# 3. Main computer closed
	Stop-Program $primary
	Invoke-Phase 'down'
	# 4. Main computer started again
	$primary = Start-Role 'primary'
	Invoke-Phase 'up'
	# 5. Undo
	Invoke-Phase 'undo'
}
finally {
	if ($replica) { Stop-Program $replica }
	if ($primary) { Stop-Program $primary }
}
Write-Host "replica test $Domain`: $(if ($rc) { 'FAILED' } else { 'passed' })"
exit $rc
