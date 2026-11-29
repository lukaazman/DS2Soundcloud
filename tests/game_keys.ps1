# Sends keys to DS2 with SendInput scancodes (games read raw input), then saves a half-size screenshot.
# game_keys.ps1 -Keys ESC,DOWN -Shot out\g.png [-HoldMs 80] [-GapMs 400]
param([string[]]$Keys = @(), [string]$Shot = '', [int]$HoldMs = 80, [int]$GapMs = 500)
Add-Type -AssemblyName System.Windows.Forms, System.Drawing
Add-Type @'
using System; using System.Runtime.InteropServices;
public static class K {
  [StructLayout(LayoutKind.Sequential)] struct KI { public ushort vk, scan; public uint flags, time; public IntPtr extra; }
  [StructLayout(LayoutKind.Explicit, Size = 40)] struct IN { [FieldOffset(0)] public uint type; [FieldOffset(8)] public KI ki; }
  [DllImport("user32.dll")] static extern uint SendInput(uint n, IN[] i, int size);
  [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
  public static void Key(ushort scan, bool ext, bool up) {
    var i = new IN[1]; i[0].type = 1; i[0].ki.scan = scan;
    i[0].ki.flags = 0x0008u | (ext ? 0x0001u : 0u) | (up ? 0x0002u : 0u); // SCANCODE, EXTENDED, KEYUP
    SendInput(1, i, Marshal.SizeOf(typeof(IN)));
  }
}
'@
$map = @{ ESC = @(0x01, $false); ENTER = @(0x1C, $false); SPACE = @(0x39, $false); TAB = @(0x0F, $false)
          UP = @(0x48, $true); DOWN = @(0x50, $true); LEFT = @(0x4B, $true); RIGHT = @(0x4D, $true)
          Q = @(0x10, $false); E = @(0x12, $false); F = @(0x21, $false); R = @(0x13, $false); M = @(0x32, $false); X = @(0x2D, $false)
          W = @(0x11, $false); A = @(0x1E, $false); S = @(0x1F, $false); D = @(0x20, $false); C = @(0x2E, $false); V = @(0x2F, $false)
          T = @(0x14, $false); K = @(0x25, $false); Y = @(0x15, $false); Z = @(0x2C, $false); N1 = @(0x02, $false); N2 = @(0x03, $false); N3 = @(0x04, $false); N4 = @(0x05, $false); BACK = @(0x0E, $false) }
$p = Get-Process DS2 -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $p) { 'DS2 not running'; exit 1 }
[void][K]::SetForegroundWindow($p.MainWindowHandle); Start-Sleep -Milliseconds 400
foreach ($k in $Keys) {
  $m = $map[$k.ToUpper()]; if (-not $m) { "unknown key $k"; continue }
  [K]::Key([uint16]$m[0], $m[1], $false); Start-Sleep -Milliseconds $HoldMs; [K]::Key([uint16]$m[0], $m[1], $true)
  Start-Sleep -Milliseconds $GapMs
}
if ($Shot) {
  $b = [System.Windows.Forms.Screen]::PrimaryScreen.Bounds
  $bmp = New-Object System.Drawing.Bitmap $b.Width, $b.Height; $g = [System.Drawing.Graphics]::FromImage($bmp)
  $g.CopyFromScreen($b.Location, [System.Drawing.Point]::Empty, $b.Size)
  (New-Object System.Drawing.Bitmap $bmp, ([int]($b.Width / 2)), ([int]($b.Height / 2))).Save($Shot); "saved $Shot"
}
