<#
.SYNOPSIS
Send external sensor values to a MeshCom node over UDP ({"type":"tele"}).

.DESCRIPTION
The node must have --extudpip set and --extudp on. Every accepted datagram
with a beacon value makes the node transmit a position beacon on the radio
(wind and rain alone do not). UDP gives no
confirmation; see the node's serial log (ext.tele / ext.fail).
Works with Windows PowerShell 5.1 and PowerShell 7.
Values may use a decimal point (23.3) or a quoted decimal comma ("23,3").
Exit codes: 0 sent, 2 bad input, 1 network error.

.PARAMETER NodeHost
Node IP address or name. Required except with -DryRun.

.PARAMETER Temp
Temperature in C, -55..125.

.PARAMETER Hum
Relative humidity in %, 0..100.

.PARAMETER Press
Station pressure (QFE) in hPa, 300..1100.

.PARAMETER Temp2
Second temperature in C, -55..125.

.PARAMETER Qnh
Sea level pressure (QNH) in hPa, 850..1100.

.PARAMETER Gasres
Gas resistance in kOhm, 0..9999.9.

.PARAMETER Co2
CO2 in ppm, 0..8192. 0 removes the value from the beacon.

.PARAMETER Wind
Wind speed in km/h, 0..400.

.PARAMETER Gust
Wind gust in km/h, 0..400.

.PARAMETER Wdir
Wind direction in degrees, 0..360.

.PARAMETER Rain1h
Rain in the last hour in mm, 0..500.

.PARAMETER Rain24h
Rain in the last 24 hours in mm, 0..2000.

.PARAMETER Port
UDP port, default 1799.

.PARAMETER DryRun
Print the datagram, do not send it.

.EXAMPLE
.\extudp_send.ps1 -NodeHost 192.168.1.50 -Temp 23.3 -Hum 60 -Press 1018.5
#>
param(
    [string]$NodeHost,
    [object]$Temp,
    [object]$Hum,
    [object]$Press,
    [object]$Temp2,
    [object]$Qnh,
    [object]$Gasres,
    [object]$Co2,
    [object]$Wind,
    [object]$Gust,
    [object]$Wdir,
    [object]$Rain1h,
    [object]$Rain24h,
    [object]$Port = 1799,
    [switch]$DryRun
)

# Same names and ranges as FIELDS in extudp_send.py.
$Fields = [ordered]@{
    temp   = @{ Min = -55; Max = 125 }
    hum    = @{ Min = 0; Max = 100 }
    press  = @{ Min = 300; Max = 1100 }
    temp2  = @{ Min = -55; Max = 125 }
    qnh    = @{ Min = 850; Max = 1100 }
    gasres = @{ Min = 0; Max = 9999.9 }
    co2    = @{ Min = 0; Max = 8192 }
    wind   = @{ Min = 0; Max = 400 }
    gust   = @{ Min = 0; Max = 400 }
    wdir   = @{ Min = 0; Max = 360 }
    rain1h = @{ Min = 0; Max = 500 }
    rain24h = @{ Min = 0; Max = 2000 }
}
$MaxPayload = 254
$Inv = [System.Globalization.CultureInfo]::InvariantCulture

function Stop-BadInput([string]$Message) {
    [Console]::Error.WriteLine("error: $Message")
    exit 2
}

if ($args.Count -gt 0) {
    Stop-BadInput "unknown argument: $($args -join ' ')"
}

$portNumber = 0
if (-not [int]::TryParse([string]$Port, [ref]$portNumber) -or $portNumber -lt 1 -or $portNumber -gt 65535) {
    Stop-BadInput "-Port must be 1..65535"
}
if (-not $NodeHost -and -not $DryRun) {
    Stop-BadInput "-NodeHost is required (except with -DryRun)"
}

$parts = @('"type":"tele"')
foreach ($name in $Fields.Keys) {
    if (-not $PSBoundParameters.ContainsKey($name)) { continue }
    $raw = $PSBoundParameters[$name]
    # An unquoted 23,3 arrives as the array (23, 3): never guess what was meant.
    if ($raw -is [array]) {
        Stop-BadInput "-${name}: use a decimal point (23.3) or quote the value (`"23,3`")"
    }
    $text = [System.Convert]::ToString($raw, $Inv)
    if ($text -match '^[^.,]*,[^.,]*$') { $text = $text.Replace(',', '.') }
    $value = 0.0
    if (-not [double]::TryParse($text, [System.Globalization.NumberStyles]::Float, $Inv, [ref]$value)) {
        Stop-BadInput "-${name}: not a number: '$text'"
    }
    if ([double]::IsNaN($value) -or [double]::IsInfinity($value)) {
        Stop-BadInput "-${name}: not a finite number"
    }
    $range = $Fields[$name]
    if ($value -lt $range.Min -or $value -gt $range.Max) {
        $limits = [string]::Format($Inv, "{0}..{1}", $range.Min, $range.Max)
        Stop-BadInput "-${name}: $($value.ToString($Inv)) is outside $limits"
    }
    if ($value -eq [math]::Floor($value)) {
        $number = ([long]$value).ToString($Inv)
    } else {
        $number = $value.ToString("R", $Inv)
    }
    $parts += "`"$name`":$number"
}
if ($parts.Count -eq 1) {
    Stop-BadInput "no values given"
}

$json = "{" + ($parts -join ",") + "}"
$bytes = [System.Text.Encoding]::ASCII.GetBytes($json)
if ($bytes.Length -gt $MaxPayload) {
    Stop-BadInput "datagram has $($bytes.Length) bytes, the node reads $MaxPayload"
}

$shownHost = $NodeHost
if (-not $shownHost) { $shownHost = "<no host>" }
$target = "${shownHost}:$portNumber"

if ($DryRun) {
    Write-Output "dry run, not sent to ${target}: $json"
    exit 0
}

try {
    $address = [System.Net.Dns]::GetHostAddresses($NodeHost) |
        Where-Object { $_.AddressFamily -eq [System.Net.Sockets.AddressFamily]::InterNetwork } |
        Select-Object -First 1
    if (-not $address) { throw "no IPv4 address found" }
    $endpoint = New-Object System.Net.IPEndPoint($address, $portNumber)
    $client = New-Object System.Net.Sockets.UdpClient
    try {
        [void]$client.Send($bytes, $bytes.Length, $endpoint)
    } finally {
        $client.Close()
    }
} catch {
    [Console]::Error.WriteLine("network error: cannot send to ${target}: $($_.Exception.Message)")
    exit 1
}

Write-Output "sent to ${target}: $json"
Write-Output "UDP gives no confirmation. Check the node's serial log: 'ext.tele' = accepted, 'ext.fail' = refused; nothing = not received."
exit 0
