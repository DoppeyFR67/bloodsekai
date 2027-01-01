# Opens Bloodsekai behind everything, presses things in it with messages of its own (no real mouse), and takes pictures of that window only.
$env:BLOODSEKAI_LOG='1'; $b='K:\bloodsekai\build'
Remove-Item "$b\*.png","$b\end.txt" -EA SilentlyContinue
Add-Type -ReferencedAssemblies System.Drawing @'
using System; using System.Drawing; using System.Runtime.InteropServices; using System.Threading;
public static class U {
 [DllImport("user32.dll")] public static extern bool SetProcessDpiAwarenessContext(IntPtr c);
 [DllImport("user32.dll", CharSet=CharSet.Unicode)] static extern IntPtr FindWindowW(string c, string t);
 [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr h, out R r); [DllImport("user32.dll")] static extern bool GetClientRect(IntPtr h, out R r); [DllImport("user32.dll")] static extern bool PrintWindow(IntPtr h, IntPtr dc, uint f);
 [DllImport("user32.dll")] static extern bool PostMessageW(IntPtr h, uint m, IntPtr w, IntPtr l); [DllImport("user32.dll")] static extern uint GetDpiForWindow(IntPtr h);
 [StructLayout(LayoutKind.Sequential)] struct R { public int l,t,r,b; }
 static IntPtr H() { return FindWindowW("bloodsekai", null); }
 public static string Size() { R r; GetClientRect(H(), out r); return r.r+"x"+r.b+" dpi "+GetDpiForWindow(H()); }
 public static int W() { R r; GetClientRect(H(), out r); return r.r; } public static int T() { R r; GetClientRect(H(), out r); return r.b; } public static double K() { return GetDpiForWindow(H())/96.0; }
 public static void Move(int x,int y) { PostMessageW(H(), 0x200, IntPtr.Zero, (IntPtr)(y<<16|x)); }
 public static void Click(int x,int y) { Move(x,y); Thread.Sleep(120); PostMessageW(H(), 0x201, (IntPtr)1, (IntPtr)(y<<16|x)); Thread.Sleep(40); PostMessageW(H(), 0x202, IntPtr.Zero, (IntPtr)(y<<16|x)); }
 public static void Post(uint m, int w, int l) { PostMessageW(H(), m, (IntPtr)w, (IntPtr)l); }
 public static void Shot(string p) { R r; var h=H(); GetWindowRect(h, out r); using (var b=new Bitmap(r.r-r.l, r.b-r.t)) { using (var g=Graphics.FromImage(b)) { var dc=g.GetHdc(); PrintWindow(h, dc, 2); g.ReleaseHdc(dc); } b.Save(p); } }
}
'@
[void][U]::SetProcessDpiAwarenessContext([IntPtr](-4))
$p=Start-Process K:\bloodsekai\bloodsekai.exe -ArgumentList 'window' -PassThru -RedirectStandardError "$b\look.log"; $h=$p.Handle
try { & ([scriptblock]::Create((Get-Content "$b\steps.ps1" -Raw))) } catch { "error: $_" | Add-Content "$b\end.txt" }
[U]::Post(0x10,0,0); if(-not $p.WaitForExit(3000)){ Stop-Process -Id $p.Id; 'did not close by itself' | Add-Content "$b\end.txt" } else { "closed, code $($p.ExitCode)" | Add-Content "$b\end.txt" }
