# The program in a console nobody sees, as from the task scheduler or CI: what it says is said, and it ends, with no
# wait for a key that nobody can press.
# powershell -File cli_no_window_test.ps1 <imlui_git> <a path with nothing there>
param([string]$Program, [string]$Missing)
$failed = $false
foreach ($way in 'no window', 'hidden window') {
    if ($way -eq 'no window') {
        $start = New-Object System.Diagnostics.ProcessStartInfo
        $start.FileName = $Program
        $start.Arguments = "`"$Missing`""
        $start.UseShellExecute = $false
        $start.CreateNoWindow = $true
        $process = [System.Diagnostics.Process]::Start($start)
    } else {
        $process = Start-Process -FilePath $Program -ArgumentList "`"$Missing`"" -WindowStyle Hidden -PassThru
    }
    if (-not $process.WaitForExit(30000)) {
        $process.Kill()
        Write-Output "imlui_git in a console with $($way): it waited, and was ended"
        $failed = $true
    } elseif ($process.ExitCode -ne 1) {
        Write-Output "imlui_git in a console with $($way): exit code $($process.ExitCode), not 1"
        $failed = $true
    }
}
if ($failed) { exit 1 }
