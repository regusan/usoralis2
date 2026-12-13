param(
    [string]$Port = "",
    [string]$Output = "benchmark-results",
    [int]$TimeoutMinutes = 60
)
$ErrorActionPreference = "Stop"
New-Item -ItemType Directory -Path $Output -Force | Out-Null
$deadline = (Get-Date).AddMinutes($TimeoutMinutes)
$rows = New-Object 'System.Collections.Generic.List[string]'
$collecting = $false
$expectedRows = 0
$done = $false
$info = ""
$serial = $null
$logPath = Join-Path $Output "serial.log"

try {
    while ((Get-Date) -lt $deadline -and -not $done) {
        if ($null -eq $serial -or -not $serial.IsOpen) {
            if (-not $Port) {
                $ports = @(Get-CimInstance Win32_SerialPort | Where-Object {
                    $_.PNPDeviceID -match 'VID_2E8A'
                } | Select-Object -ExpandProperty DeviceID)
                if ($ports.Count -ne 1) { Start-Sleep -Seconds 1; continue }
                $device = $ports[0]
            } else { $device = $Port }
            try {
                $serial = New-Object System.IO.Ports.SerialPort($device, 115200)
                $serial.ReadTimeout = 1000
                $serial.DtrEnable = $true
                $serial.Open()
                $collecting = $false
                $rows.Clear()
            } catch { Start-Sleep -Seconds 1; continue }
        }
        try { $line = $serial.ReadLine().Trim() }
        catch [System.TimeoutException] { continue }
        catch { $serial.Dispose(); $serial = $null; continue }
        Add-Content -Path $logPath -Value $line -Encoding UTF8
        if ($line -like 'BENCH_INFO,*') { $info = $line }
        if ($line -like 'BENCH_CASE,*') { Write-Host $line }
        if ($line -match '^BENCH_BEGIN,1,(\d+)
            $rows.Clear()
            $collecting = $true
            continue
        }
        if ($collecting -and $line -eq 'BENCH_END') {
            if ($rows.Count -eq $expectedRows + 1) {
                $done = $true
                break
            }
            $collecting = $false
            continue
        }
        if ($collecting) { $rows.Add($line) }
    }
} finally {
    if ($null -ne $serial) { $serial.Dispose() }
}
if (-not $done -or $rows.Count -lt 2) {
    throw "完全なベンチマーク結果を受信できませんでした。serial.logを確認してください。"
}
$csvPath = Join-Path $Output "raw.csv"
$rows | Set-Content -Path $csvPath -Encoding UTF8
$data = Import-Csv $csvPath
$info | Set-Content (Join-Path $Output "system.txt") -Encoding UTF8
$summary = $data | Group-Object name, parameter, unit | ForEach-Object {
    $g = $_.Group
    if ($g.Count -ne 3 -or (@($g.repeat | Sort-Object -Unique)).Count -ne 3) { throw "計測回数不一致: $($_.Name)" }
    $rates = @($g | ForEach-Object {
        [double]$_.iterations * [double]$_.work_per_iteration * 1000000 / [double]$_.elapsed_us
    } | Sort-Object)
    $mean = ($rates | Measure-Object -Average).Average
    $variance = ($rates | ForEach-Object { ($_ - $mean) * ($_ - $mean) } | Measure-Object -Average).Average
    [PSCustomObject]@{
        name = $g[0].name
        parameter = $g[0].parameter
        unit = $g[0].unit + "/s"
        minimum = $rates[0]
        median = $rates[1]
        maximum = $rates[2]
        stddev = [Math]::Sqrt($variance)
        median_million_per_second = $rates[1] / 1000000
        median_fps = if ([double]$g[0].frames_per_iteration -gt 0) { (@($g | ForEach-Object { [double]$_.iterations * [double]$_.frames_per_iteration * 1000000 / [double]$_.elapsed_us } | Sort-Object))[1] } else { $null }
        median_xip_hit_percent = (@($g | ForEach-Object { if ([double]$_.xip_accesses -gt 0) { 100 * [double]$_.xip_hits / [double]$_.xip_accesses } else { 0 } } | Sort-Object))[1]
        median_pixels_per_second = if ([double]$g[0].pixels_per_iteration -gt 0) { (@($g | ForEach-Object { [double]$_.iterations * [double]$_.pixels_per_iteration * 1000000 / [double]$_.elapsed_us } | Sort-Object))[1] } else { $null }
        median_vertices_per_second = if ([double]$g[0].vertices_per_iteration -gt 0) { (@($g | ForEach-Object { [double]$_.iterations * [double]$_.vertices_per_iteration * 1000000 / [double]$_.elapsed_us } | Sort-Object))[1] } else { $null }
        median_iteration_us = (@($g | ForEach-Object { [double]$_.elapsed_us / [double]$_.iterations } | Sort-Object))[1]
    }
}
$summary | Export-Csv (Join-Path $Output "summary.csv") -NoTypeInformation -Encoding UTF8
$summary | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $Output "summary.json") -Encoding UTF8
$summary | ConvertTo-Html -Title "uSoralis2 benchmark" | Set-Content (Join-Path $Output "report.html") -Encoding UTF8
Write-Host "集計完了: $Output"
) {
            $expectedRows = [int]$Matches[1]
            $rows.Clear()
            $collecting = $true
            continue
        }
        if ($collecting -and $line -eq 'BENCH_END') {
            $done = $true
            break
        }
        if ($collecting) { $rows.Add($line) }
    }
} finally {
    if ($null -ne $serial) { $serial.Dispose() }
}
if (-not $done -or $rows.Count -lt 2) {
    throw "完全なベンチマーク結果を受信できませんでした。serial.logを確認してください。"
}
$csvPath = Join-Path $Output "raw.csv"
$rows | Set-Content -Path $csvPath -Encoding UTF8
$data = Import-Csv $csvPath
$info | Set-Content (Join-Path $Output "system.txt") -Encoding UTF8
$summary = $data | Group-Object name, parameter, unit | ForEach-Object {
    $g = $_.Group
    if ($g.Count -ne 3) { throw "計測回数不一致: $($_.Name)" }
    $rates = @($g | ForEach-Object {
        [double]$_.iterations * [double]$_.work_per_iteration * 1000000 / [double]$_.elapsed_us
    } | Sort-Object)
    $mean = ($rates | Measure-Object -Average).Average
    $variance = ($rates | ForEach-Object { ($_ - $mean) * ($_ - $mean) } | Measure-Object -Average).Average
    [PSCustomObject]@{
        name = $g[0].name
        parameter = $g[0].parameter
        unit = $g[0].unit + "/s"
        minimum = $rates[0]
        median = $rates[1]
        maximum = $rates[2]
        stddev = [Math]::Sqrt($variance)
        median_million_per_second = $rates[1] / 1000000
        median_xip_hit_percent = (@($g | ForEach-Object { if ([double]$_.xip_accesses -gt 0) { 100 * [double]$_.xip_hits / [double]$_.xip_accesses } else { 0 } } | Sort-Object))[1]
        median_pixels_per_second = if ([double]$g[0].pixels_per_iteration -gt 0) { (@($g | ForEach-Object { [double]$_.iterations * [double]$_.pixels_per_iteration * 1000000 / [double]$_.elapsed_us } | Sort-Object))[1] } else { $null }
        median_vertices_per_second = if ([double]$g[0].vertices_per_iteration -gt 0) { (@($g | ForEach-Object { [double]$_.iterations * [double]$_.vertices_per_iteration * 1000000 / [double]$_.elapsed_us } | Sort-Object))[1] } else { $null }
        median_iteration_us = (@($g | ForEach-Object { [double]$_.elapsed_us / [double]$_.iterations } | Sort-Object))[1]
    }
}
$summary | Export-Csv (Join-Path $Output "summary.csv") -NoTypeInformation -Encoding UTF8
$summary | ConvertTo-Json -Depth 4 | Set-Content (Join-Path $Output "summary.json") -Encoding UTF8
$summary | ConvertTo-Html -Title "uSoralis2 benchmark" | Set-Content (Join-Path $Output "report.html") -Encoding UTF8
Write-Host "集計完了: $Output"
