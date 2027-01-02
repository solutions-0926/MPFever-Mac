# The machine code of a few functions of the Windows game, for docs/NATIVE_INTEGRATION.md: where the simulation draws random numbers
# or shuffles a list, the Windows and the Mac game may do it by other rules (each system's C++ library has its own).
# It only READS the game's program and writes one text file to the desktop. Nothing about the player, their savegames or their account.
param([string]$Game = 'C:\Program Files (x86)\Steam\steamapps\common\Transport Fever 3\TransportFever3.exe', [string]$Out = '')
$ErrorActionPreference = 'Stop'
if (-not $Out) { $Out = Join-Path ([Environment]::GetFolderPath('Desktop')) 'mpfever-win.txt' }
Add-Type -TypeDefinition @'
using System; using System.Collections.Generic; using System.IO; using System.Text;
public static class MPFeverDump {
    static byte[] d; static int[] va, sz, of; static int U(int o) { return BitConverter.ToInt32(d, o); }
    static int Off(int rva) { for (int i = 0; i < va.Length; i++) if (rva >= va[i] && rva < va[i] + sz[i]) return rva - va[i] + of[i]; return -1; }
    public static string Run(string game, string output, int[] places) {
        d = File.ReadAllBytes(game);
        int pe = U(0x3c), n = BitConverter.ToUInt16(d, pe + 6), sec = pe + 24 + BitConverter.ToUInt16(d, pe + 20);
        va = new int[n]; sz = new int[n]; of = new int[n]; int text = -1;
        for (int i = 0; i < n; i++) { int s = sec + 40 * i; va[i] = U(s + 12); sz[i] = U(s + 16); of[i] = U(s + 20); if (Encoding.ASCII.GetString(d, s, 5) == ".text") text = i; }
        int pd = Off(U(pe + 24 + 112 + 24)), np = U(pe + 24 + 112 + 28) / 12;
        int[] from = new int[np], to = new int[np], head = new int[np];
        for (int i = 0; i < np; i++) { from[i] = U(pd + 12 * i); to[i] = U(pd + 12 * i + 4); }
        for (int i = 0; i < np; i++) {                              // a function in several pieces: each names the one before
            int k = i;
            for (int depth = 0; depth < 32; depth++) { int u = Off(U(pd + 12 * k + 8)); if (u < 0 || (d[u] >> 3 & 4) == 0) break; int c = u + 4 + 2 * ((d[u + 2] + 1) & ~1); int j = Array.BinarySearch(from, U(c)); if (j < 0) break; k = j; }
            head[i] = k;
        }
        Dictionary<int, string> want = new Dictionary<int, string>(); List<int> order = new List<int>();
        Action<int, string> add = (rva, why) => { int i = Array.BinarySearch(from, rva); if (i < 0) i = ~i - 1; if (i < 0 || rva >= to[i]) return; i = head[i]; if (!want.ContainsKey(i)) { want[i] = ""; order.Add(i); } if (want[i].Length < 300) want[i] += " " + why; };
        foreach (int p in places) add(p, "at:" + p.ToString("x"));
        int[] num = { 0x6C078965, 0x6BC7, 48271, 16807, 44488, 0x7fffffff, unchecked((int)0x9908B0DF) }; string[] name = { "mt-seed", "", "48271", "16807", "44488", "", "mt" };
        int[] found = new int[num.Length];
        for (int o = of[text]; o < of[text] + sz[text] - 4; o++) { int v = U(o); for (int k = 0; k < num.Length; k++) if (v == num[k] && name[k] != "") { found[k]++; add(o - of[text] + va[text], name[k] + ":" + (o - of[text] + va[text]).ToString("x")); } }
        // the functions the wanted ones call that are short (the library's own draws and shuffles are)
        foreach (int i in order.ToArray()) for (int p = 0; p < np; p++) { if (head[p] != i) continue; int o = Off(from[p]), e = o + to[p] - from[p] - 5;
            for (; o < e; o++) if (d[o] == 0xE8) { int t = o - of[text] + va[text] + 5 + U(o + 1); int j = Array.BinarySearch(from, t); if (j >= 0 && to[j] - from[j] < 700) add(t, "called"); } }
        long total = 0; int left = 0;
        using (StreamWriter w = new StreamWriter(output, false, new ASCIIEncoding())) {
            w.Write("mpfever-win 1\nsize " + d.Length + "\nstamp " + U(pe + 8).ToString("x") + "\n");
            for (int k = 0; k < num.Length; k++) if (name[k] != "") w.Write("count " + name[k] + " " + found[k] + "\n");
            foreach (int i in order) {
                List<int> parts = new List<int>(); int size = 0; for (int p = 0; p < np; p++) if (head[p] == i) { parts.Add(p); size += to[p] - from[p]; }
                w.Write("function " + from[i].ToString("x") + " size " + size.ToString("x") + want[i] + "\n");
                if (size > 40000 || total + size > 3000000) { left++; w.Write("  (left out)\n"); continue; }
                total += size;
                foreach (int p in parts) { int o = Off(from[p]), z = to[p] - from[p]; w.Write(" part " + from[p].ToString("x") + "\n"); for (int q = 0; q < z; q += 32) w.Write("  " + BitConverter.ToString(d, o + q, Math.Min(32, z - q)).Replace("-", "") + "\n"); }
            }
            w.Write("end\n");
        }
        return order.Count + " functions, " + left + " left out";
    }
}
'@
$places = 0xd79a1e, 0xd906a9, 0xe12c29, 0xf5b80c, 0xfd4b61, 0x1022729, 0x46d7d3d, 0x10cfda5, 0xd546a0, 0xd507e0, 0x45f5b60, 0x1099580, 0x4fa2870, 0x4fefcb0
$say = [MPFeverDump]::Run((Resolve-Path -LiteralPath $Game).ProviderPath, $Out, [int[]]$places)
"MPFever: $say, written to $Out ($([int]((Get-Item -LiteralPath $Out).Length / 1KB)) KB)"
