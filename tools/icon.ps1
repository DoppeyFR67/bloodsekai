# Puts art\bloodsekai.ico into bloodsekai.exe (number 1, the one Windows shows).   powershell -File tools\icon.ps1 bloodsekai.exe art\bloodsekai.ico
param([string]$exe, [string]$ico)
Add-Type @'
using System; using System.IO; using System.Runtime.InteropServices;
public static class Icons {
    [DllImport("kernel32.dll", CharSet = CharSet.Unicode, SetLastError = true)] static extern IntPtr BeginUpdateResourceW(string f, bool clear);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool UpdateResourceW(IntPtr h, IntPtr type, IntPtr name, ushort lang, byte[] d, uint n);
    [DllImport("kernel32.dll", SetLastError = true)] static extern bool EndUpdateResourceW(IntPtr h, bool discard);
    public static bool Put(string exe, string ico) {
        byte[] b = File.ReadAllBytes(ico); int n = BitConverter.ToUInt16(b, 4); byte[] group = new byte[6 + 14 * n]; Array.Copy(b, group, 6); IntPtr h = BeginUpdateResourceW(exe, false); if (h == IntPtr.Zero) return false; bool ok = true;
        for (int i = 0; i < n; i++) { int e = 6 + 16 * i, size = BitConverter.ToInt32(b, e + 8), at = BitConverter.ToInt32(b, e + 12); byte[] one = new byte[size]; Array.Copy(b, at, one, 0, size); Array.Copy(b, e, group, 6 + 14 * i, 12); BitConverter.GetBytes((ushort)(i + 1)).CopyTo(group, 6 + 14 * i + 12); ok &= UpdateResourceW(h, (IntPtr)3, (IntPtr)(i + 1), 0, one, (uint)size); }
        ok &= UpdateResourceW(h, (IntPtr)14, (IntPtr)1, 0, group, (uint)group.Length); return EndUpdateResourceW(h, !ok) && ok;
    }
}
'@
if (-not [Icons]::Put((Resolve-Path $exe).Path, (Resolve-Path $ico).Path)) { Write-Error 'the icon could not be put in'; exit 1 }
