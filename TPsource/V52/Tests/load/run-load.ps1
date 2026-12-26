# REST API load test, one run (requirements V-KUO-1..7, V-PRX-9;
# doc/rest-api-toteutus.md 9.10). Windows PowerShell 5.1.
#
#   .\run-load.ps1 -Domain hk -Variant many -Profile direct
#   .\run-load.ps1 -Domain relay -Variant single -Profile proxy -SameClass
#   .\run-load.ps1 -Domain hk -Variant single -Profile direct -SameClass -Stream
#
# 1. GenerateLoadData.java writes a fresh competition folder
#    (%LOCALAPPDATA%\tulospalvelu-dev\load\<domain>-<variant> by default).
# 2. HkKisaWin or ViestiWin (TPexe) opens it with RESTAPI=1 (port 8080).
# 3. Profile proxy: the proxy package (proxy/tools/paketoi.py) runs in Caddy
#    on 127.0.0.1:8090 in front of the program.
# 4. LoadTest.java simulates the end users and writes the report to
#    Tests/load/results/<label>-<domain>-<variant>-<profile>[-same][-stream].md.
#    -Stream: ResultStream.java sends results to the program over its UDP
#    workstation connection at the same time (V-KUO-2: steady -StreamRate,
#    a -BurstRate burst for -BurstLength s) and writes <name>-results.md.
#    -NoDocuments: without the document clients of phase 4 (V-KUO-3a), to
#    compare (report name ...-nodocs).
#    -NoApi: baseline for the stream, without RESTAPI and without clients
#    (report <label>-<domain>-<variant>-noapi-results.md).
# 5. The program is closed through its own exit dialog.
#
# Needs: JBang (jbang on PATH or -JBang), the GUI programs built
# (RADStudio10/build-gui.ps1), the C++Builder runtime on PATH
# (-RuntimePath), for the proxy profile Caddy (-Caddy) and Python (-Python).

param(
	[ValidateSet('hk', 'relay')] [string]$Domain = 'hk',
	[ValidateSet('many', 'single')] [string]$Variant = 'many',
	[ValidateSet('direct', 'proxy')] [string]$Profile = 'direct',
	[int]$Duration = 120,
	[int]$Warmup = 10,
	[switch]$SameClass,
	[switch]$NoDocuments,
	[switch]$Stream,
	[switch]$NoApi,
	[double]$StreamRate = 20,
	[double]$BurstRate = 100,
	[int]$BurstLength = 60,
	[int]$UdpPort = 15901,
	[string]$Label = '',
	[string]$DataRoot = "$env:LOCALAPPDATA\tulospalvelu-dev\load",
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
$safetyKey = 'load-test-safety'    # likewise, role safety (phase 3 clients)

if (-not $JBang) {
	$c = Get-Command jbang -ErrorAction SilentlyContinue
	$JBang = if ($c) { $c.Source } else { "$env:LOCALAPPDATA\tulospalvelu-dev\jbang\bin\jbang.cmd" }
}
if (-not (Test-Path $JBang)) { throw "JBang not found: give -JBang" }
if (-not $Label) { $Label = (git -C $repo rev-parse --short HEAD).Trim() }

$exe = if ($Domain -eq 'hk') { Join-Path $repo 'TPexe\Hk\V521\HkKisaWin.exe' } else { Join-Path $repo 'TPexe\Juk\V521\ViestiWin.exe' }
if (-not (Test-Path $exe)) { throw "$exe not found: build the GUI programs first" }

Add-Type @"
using System; using System.Text; using System.Runtime.InteropServices;
public class TpLoadClose {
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
		$b = [TpLoadClose]::FindYes($p.Id)
		if ($b -ne [IntPtr]::Zero) { [void][TpLoadClose]::SendMessage($b, 0xF5, [IntPtr]::Zero, [IntPtr]::Zero) }
	}
	if (-not $p.WaitForExit(15000)) { Write-Warning "program did not exit; stopping it"; Stop-Process -Id $p.Id -Force }
}

# Native tools (JBang, Python) write progress to stderr; in Windows
# PowerShell 5.1 that is an error record, which must not stop the run.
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
$data = Join-Path $DataRoot "$Domain-$Variant"
$gargs = @((Join-Path $here 'GenerateLoadData.java'), '--domain', $Domain, '--variant', $Variant, '--out', $data)
if ($NoApi) { $Stream = $true; $gargs += '--no-api' }
if ($Stream) { $gargs += @('--udp-port', $UdpPort) }
$rc = Invoke-Native $JBang $gargs
if ($rc -ne 0) { throw "GenerateLoadData failed" }
if ($Stream) {
	# Compile now and run the jar with JBang's JDK: two jbang.cmd started in
	# the same second share a temporary file (%RANDOM%) and one of them fails.
	$rc = Invoke-Native $JBang @('build', (Join-Path $here 'ResultStream.java'))
	if ($rc -ne 0) { throw "ResultStream build failed" }
	$old = $ErrorActionPreference
	$ErrorActionPreference = 'Continue'
	$info = (& $JBang info tools (Join-Path $here 'ResultStream.java') 2>$null) -join "`n" | ConvertFrom-Json
	$ErrorActionPreference = $old
	$streamJava = Join-Path $info.availableJdkPath 'bin\java.exe'
	if (-not (Test-Path $streamJava) -or -not (Test-Path $info.applicationJar)) { throw "ResultStream jar or JDK not found" }
}

$program = $null
$caddyProc = $null
$streamProc = $null
try {
	# 2. Program
	$env:PATH = "$RuntimePath;$env:PATH"
	$program = Start-Process -FilePath $exe -WorkingDirectory $data -PassThru
	$t = Get-Date
	if ($NoApi) {
		# No API to wait for: the stream repeats its ALKUT until the program answers.
		Start-Sleep -Seconds 3
	} elseif (-not (Wait-Url 'http://127.0.0.1:8080/api/v1/status' 120)) { throw "the API did not become ready" }
	Write-Host ("program ready after {0:N0} s (pid {1})" -f ((Get-Date) - $t).TotalSeconds, $program.Id)

	# 3. Proxy
	$base = 'http://127.0.0.1:8080'
	if ($Profile -eq 'proxy' -and -not $NoApi) {
		if (-not $Caddy) { $c = Get-Command caddy -ErrorAction SilentlyContinue; if ($c) { $Caddy = $c.Source } }
		if (-not $Caddy -or -not (Test-Path $Caddy)) { throw "Caddy not found: give -Caddy" }
		if (-not $Python) { $Python = 'python' }
		$pk = Join-Path $DataRoot 'proxy'
		if (Test-Path $pk) { Remove-Item -Recurse -Force $pk }
		New-Item -ItemType Directory $pk | Out-Null
		$null = Invoke-Native $Python @('-I', (Join-Path $repo 'proxy\tools\paketoi.py'), 'paketoi', '--version', 'load', '--out', $pk)
		Expand-Archive (Join-Path $pk 'tulospalvelu-proxy-load.zip') $pk
		$pkg = Join-Path $pk 'tulospalvelu-proxy'
		$cf = Get-Content (Join-Path $pkg 'Caddyfile') -Raw
		$cf = $cf.Replace('http://USER_NETWORK_ADDRESS:80', 'http://127.0.0.1:8090').Replace('bind USER_NETWORK_ADDRESS', 'bind 127.0.0.1').Replace('auto_https off', "auto_https off`n`tadmin off")
		[IO.File]::WriteAllText((Join-Path $pkg 'Caddyfile.load'), $cf)
		$env:TULOSPALVELU_PROXY_ROOT = $pkg
		$caddyProc = Start-Process -FilePath $Caddy -ArgumentList 'run', '--config', 'Caddyfile.load', '--adapter', 'caddyfile' -WorkingDirectory $pkg -PassThru -WindowStyle Hidden
		$base = 'http://127.0.0.1:8090'
		if (-not (Wait-Url "$base/api/v1/status" 60)) { throw "Caddy did not pass the API through" }
	}

	# 4. Load
	$name = if ($NoApi) { "$Label-$Domain-$Variant-noapi" } else {
		"$Label-$Domain-$Variant-$Profile" + $(if ($SameClass) { '-same' } else { '' }) + $(if ($Stream) { '-stream' } else { '' }) +
		$(if ($NoDocuments) { '-nodocs' } else { '' }) }
	$report = Join-Path $here "results\$name.md"
	if ($Stream) {
		# The stream reads the state from KILP.DAT and measures visibility on
		# the program's own port (not through the proxy). The burst starts
		# 30 s into the measurement.
		$sbase = if ($NoApi) { 'none' } else { 'http://127.0.0.1:8080' }
		$sargs = @('-cp', $info.applicationJar, $info.mainClass, '--domain', $Domain, '--data', $data,
			'--port', $UdpPort, '--base', $sbase, '--rate', $StreamRate,
			'--burst-rate', $BurstRate, '--burst-start', ($Warmup + 30), '--burst-length', $BurstLength,
			'--duration', ($Warmup + $Duration), '--label', "$name-results",
			'--report', (Join-Path $here "results\$name-results.md"))
		$quoted = $sargs | ForEach-Object { '"' + $_ + '"' }
		$streamLog = Join-Path $DataRoot "$name-results.log"
		$streamProc = Start-Process -FilePath $streamJava -ArgumentList $quoted -PassThru -WindowStyle Hidden `
			-RedirectStandardOutput $streamLog -RedirectStandardError "$streamLog.err"
		$null = $streamProc.Handle   # keeps the handle so that ExitCode is available later
	}
	$rc = 0
	if (-not $NoApi) {
		$jargs = @((Join-Path $here 'LoadTest.java'), '--base', $base, '--duration', $Duration, '--warmup', $Warmup,
			'--ops-key', $opsKey, '--safety-key', $safetyKey, '--pid', $program.Id, '--label', $name, '--profile', $Profile, '--report', $report)
		if ($SameClass) { $jargs += '--same-class' }
		if ($NoDocuments) { $jargs += @('--documents', '0', '--iof', '0') }
		if ($Stream) { $jargs += @('--stream', "results/$name-results.md") }
		$rc = Invoke-Native $JBang $jargs
	}
	if ($streamProc) {
		$wait = if ($NoApi) { ($Warmup + $Duration + 60) * 1000 } else { 60000 }
		if (-not $streamProc.WaitForExit($wait)) { Write-Warning "result stream did not end"; $rc = 1 }
		Get-Content $streamLog, "$streamLog.err" | Out-Host
		if ($streamProc.ExitCode -ne 0) { Write-Warning "result stream failed ($($streamProc.ExitCode))"; if ($rc -eq 0) { $rc = 1 } }
	}
}
finally {
	if ($streamProc -and -not $streamProc.HasExited) { Stop-Process -Id $streamProc.Id -Force }
	if ($caddyProc -and -not $caddyProc.HasExited) { Stop-Process -Id $caddyProc.Id -Force }
	if ($program) { Stop-Program $program }
}
exit $rc
