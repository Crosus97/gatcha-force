# Captura fotogramas del runtime (solo su ventana) para comparar dos modos de dibujo.
#
# Uso, desde PowerShell:
#   captura.ps1 -Nombre trozos -Fotogramas 4900,4901,4902 -Salida <carpeta>
#   captura.ps1 -Nombre entero -Fotogramas 4900,4901,4902 -Salida <carpeta> -Extra '--gx-entero'
#   captura.ps1 -Compara trozos,entero -Salida <carpeta>
#
# La demo usa el reloj real, así que dos ejecuciones pueden ir desplazadas algún fotograma. Por eso se
# piden ráfagas de fotogramas seguidos y -Compara busca, para cada imagen de la primera, la más
# parecida de la segunda. Las capturas son imágenes del juego: nunca en git.
[CmdletBinding()]
param(
    [string]$Nombre,
    [int[]]$Fotogramas,
    [Parameter(Mandatory)][string]$Salida,
    [string]$Extra = '',
    [int]$Limite = 150,
    [string]$Guion = '600:UP,660:A',
    [string]$Semilla = '0x1234',   # 0: azar y reloj de verdad
    [string]$Tarjeta = '',   # carpeta de la tarjeta de memoria; vacío, sin tarjeta
    [string]$Exe = (Join-Path $PSScriptRoot '..\..\build\win-clang-cl\gatcha-runtime.exe'),
    [string[]]$Compara
)
$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
Add-Type -AssemblyName System.Drawing
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Drawing; using System.Drawing.Imaging; using System.Runtime.InteropServices;
public static class Captura {
  [StructLayout(LayoutKind.Sequential)] public struct RECT { public int L, T, R, B; }
  [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr h, out RECT r);
  [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
  [DllImport("user32.dll")] public static extern bool SetProcessDPIAware();
  public static Bitmap Ventana(IntPtr h) {
    RECT r; if (!GetClientRect(h, out r) || r.R == 0) throw new Exception("sin ventana");
    var b = new Bitmap(r.R, r.B);
    using (var g = Graphics.FromImage(b)) { var dc = g.GetHdc();
      bool ok = PrintWindow(h, dc, 3);  // PW_CLIENTONLY | PW_RENDERFULLCONTENT
      g.ReleaseHdc(dc); if (!ok) throw new Exception("PrintWindow falla"); }
    return b; }
  public static byte[] Lee(string f) {
    using (var b = new Bitmap(f)) {
      var d = b.LockBits(new Rectangle(0, 0, b.Width, b.Height), ImageLockMode.ReadOnly, PixelFormat.Format32bppArgb);
      var o = new byte[b.Width * b.Height * 4]; Marshal.Copy(d.Scan0, o, 0, o.Length); b.UnlockBits(d); return o; } }
  // Píxeles distintos, diferencia máxima y media (sobre 255).
  public static double[] Dif(byte[] a, byte[] b) {
    if (a.Length != b.Length) throw new Exception("tamaños distintos");
    long n = 0, sum = 0; int max = 0;
    for (int i = 0; i < a.Length; i += 4) {
      int x = Math.Abs(a[i] - b[i]), y = Math.Abs(a[i+1] - b[i+1]), z = Math.Abs(a[i+2] - b[i+2]);
      int m = Math.Max(x, Math.Max(y, z)); if (m > 0) { n++; sum += x + y + z; if (m > max) max = m; } }
    return new double[] { n, max, sum / (a.Length * 0.75) }; }
}
'@
[void][Captura]::SetProcessDPIAware()

if ($Compara) {
    $a, $b = $Compara | ForEach-Object {
        $l = [ordered]@{}
        Get-ChildItem $Salida -Filter "$_-*.png" | Sort-Object Name | ForEach-Object { $l[$_.BaseName] = [Captura]::Lee($_.FullName) }
        , $l }
    $iguales = 0
    foreach ($x in $a.Keys) {
        $mejor = $null
        foreach ($y in $b.Keys) {
            $d = [Captura]::Dif($a[$x], $b[$y])
            if ($null -eq $mejor -or $d[2] -lt $mejor[2]) { $mejor = $d; $con = $y }
        }
        if ($mejor[0] -eq 0) { $iguales++ }
        '{0} ~ {1}: {2} píxeles distintos, máx {3}, media {4:F4}/255' -f $x, $con, $mejor[0], $mejor[1], $mejor[2]
    }
    "$iguales de $($a.Count) con pareja idéntica"
    exit 0
}

New-Item -ItemType Directory -Force $Salida | Out-Null
$log = Join-Path $Salida "$Nombre.log"
Remove-Item $log -ErrorAction SilentlyContinue
$ranura = if ($Tarjeta) { "--tarjeta `"$Tarjeta`"" } else { '--sin-tarjeta' }
$args_ = "$ranura --console devkit --guion `"$Guion`" --semilla $Semilla --sin-sonido --congelar $($Fotogramas -join ',') --avance $($Fotogramas[-1]) $Extra"
$p = Start-Process -FilePath $Exe -ArgumentList $args_ -WorkingDirectory $Salida -RedirectStandardOutput $log -RedirectStandardError "$log.err" -PassThru
$mal = 0
try {
    $t = [Diagnostics.Stopwatch]::StartNew()
    $fs = $null
    while (-not $fs) { try { $fs = [IO.File]::Open($log, 'Open', 'Read', 'ReadWrite') } catch { Start-Sleep -Milliseconds 50 } }
    $lector = New-Object IO.StreamReader($fs, [Text.Encoding]::UTF8)
    foreach ($f in $Fotogramas) {
        $texto = ''
        while ($texto -notmatch "fotograma $f del juego presentado: congelado") {
            if ($p.HasExited) { throw "el programa ha terminado: $(Get-Content "$log.err" -Tail 5)" }
            if ($t.Elapsed.TotalSeconds -gt $Limite) { throw "tiempo agotado antes del fotograma $f" }
            Start-Sleep -Milliseconds 20
            $texto += $lector.ReadToEnd()
        }
        Start-Sleep -Milliseconds 150  # que el compositor de Windows enseñe lo presentado
        $p.Refresh()
        $img = [Captura]::Ventana($p.MainWindowHandle)
        # Si el juego ya ha seguido, la captura no vale.
        if ($lector.ReadToEnd() -match "fotograma $f del juego: sigue") { $mal++; "$Nombre ${f}: tarde, descartada"; continue }
        $img.Save((Join-Path $Salida "$Nombre-$f.png")); $img.Dispose()
    }
    "$Nombre`: $($Fotogramas.Count - $mal) capturas en $([int]$t.Elapsed.TotalSeconds) s"
} finally { if (-not $p.HasExited) { Stop-Process -Id $p.Id -Force } }
if ($mal) { exit 1 }
