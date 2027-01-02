using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Threading;

namespace MPFever.Tests
{
    /// <summary>A host (Relay, with a dedicated server's admission) and a player (Client) in two processes over TCP: the launcher's
    /// own classes at both ends, the message handling above them (MainForm) replaced by the few lines here. Either end may be the
    /// Windows launcher.</summary>
    static class LinkTest
    {
        const string Password = "p\u00e4ss \"w\\ord";
        const int Count = 1500, Part = 192 * 1024;

        static bool Wait(Func<bool> f, double s = 15) { var end = DateTime.UtcNow.AddSeconds(s); while (!f()) { if (DateTime.UtcNow > end) return false; Thread.Sleep(20); } return true; }

        /// <summary>The n-th message of a sender: small ones, every 100th big enough to travel deflated.</summary>
        static string Payload(string who, int n) => "{[\"n\"]=" + n + ",[\"who\"]=" + LuaLit.Quote(who) + ",[\"x\"]=" + LuaLit.Show(n * 0.125) + ",[\"s\"]="
            + LuaLit.Quote(n % 100 == 50 ? string.Concat(Enumerable.Repeat("Br\u00fccke \u6a4b\tline\n", 2500)) : "t\u00e9xt " + n) + "}";

        /// <summary>The other end's messages: in order, none twice, none missing, each exactly as sent.</summary>
        sealed class Inbox
        {
            readonly string who;
            public int Next; public string Wrong;
            public Inbox(string who) { this.who = who; }
            public void Take(Msg m)
            {
                if (Wrong == null && m.Payload != Payload(who, Next)) Wrong = "message " + Next + " expected, got " + m.Payload.Substring(0, Math.Min(60, m.Payload.Length));
                var t = LuaLit.Parse(m.Payload) as Dictionary<object, object>;
                if (Wrong == null && !((double)t["x"]).Equals(Next * 0.125)) Wrong = "number of message " + Next + " changed: " + t["x"];
                Interlocked.Increment(ref Next);
            }
        }

        public static int Host(string portFile, string sim)
        {
            SetSim(sim);
            var cfg = new ServerConfig { Password = Password };
            var relay = new Relay { Grace = 20, MayWait = p => true };
            relay.Admit = (p, m) => cfg.Admission(m.Payload, 0, out _);
            var inbox = new Inbox("player");
            int left = 0, away = 0, resumed = 0;
            var world = Facts.World(3);
            relay.Joined += p => relay.Send(p, Msg.Make("welcome", "Host", "{[\"you\"]=" + LuaLit.Quote(p.Name) + ",[\"v\"]=" + LuaLit.Quote(MainForm.Version) + Sim.Field + ",[\"rtok\"]=" + LuaLit.Quote(p.Link?.Token ?? "") + "}"));
            relay.Left += p => left++;
            relay.Away += p => away++;
            relay.Resumed += (p, s, n) => resumed++;
            relay.Received += (p, m) =>
            {
                if (m.Kind == "act") inbox.Take(m);
                else if (m.Kind == "go") new Thread(() => { for (int i = 0; i < Count; i++) { relay.Send(p, Msg.Make("act", "Host", Payload("host", i))); if (i % 10 == 0) Thread.Sleep(5); } }) { IsBackground = true }.Start();
                else if (m.Kind == "want_save") new Thread(() =>
                {
                    int parts = (world.Length + Part - 1) / Part;
                    for (int i = 0; i < parts; i++)
                        relay.TrySend(p, Msg.MakeBinary("resync_bin", "Host", "[\"id\"]=1,[\"i\"]=" + i + ",[\"n\"]=" + parts + ",[\"sha\"]=" + LuaLit.Quote(Facts.Sha(world)), world, i * Part, Math.Min(Part, world.Length - i * Part)));
                }) { IsBackground = true }.Start();
                else if (m.Kind == "how") relay.Send(p, Msg.Make("how", "Host", "{[\"got\"]=" + inbox.Next + ",[\"wrong\"]=" + LuaLit.Quote(inbox.Wrong ?? "") + ",[\"away\"]=" + away + ",[\"resumed\"]=" + resumed + ",[\"left\"]=" + left + "}"));
            };
            relay.Start(0);
            File.WriteAllText(portFile + ".tmp", relay.Port.ToString());
            File.Move(portFile + ".tmp", portFile);
            // (the end: the player went on purpose; its place is given up at once, no grace)
            bool ended = Wait(() => left > 0, 90);
            Shared.Check(ended, "host: a player who leaves is not waited for");
            Shared.Check(inbox.Next == Count && inbox.Wrong == null, "host: " + inbox.Next + " of " + Count + " messages of the player, in order" + (inbox.Wrong != null ? " (" + inbox.Wrong + ")" : ""));
            Shared.Check(away == 1 && resumed == 1, "host: the player's connection dropped once and came back (" + away + ", " + resumed + ")");
            relay.Dispose();
            return Shared.bad == 0 ? 0 : 1;
        }

        static void SetSim(string sim)
        {
            if (sim == "win-x64") return;
#if NET
            Sim.ForTest = sim;
#else
            throw new ArgumentException("the Windows launcher has one simulation only");
#endif
        }

        /// <summary>The answer to a "join" typed here by hand: the refusal's reason, or the kind of the first message.</summary>
        static string Ask(int port, string payload)
        {
            using (var c = new TcpClient("127.0.0.1", port))
            {
                c.ReceiveTimeout = 10000;
                var w = new StreamWriter(c.GetStream(), new UTF8Encoding(false)) { NewLine = "\n", AutoFlush = true };
                Msg.Make("join", "Raw", payload).WriteTo(w);
                var m = new NetReader(c.GetStream()).Read();
                if (m == null) return "closed";
                return m.Kind == "denied" && LuaLit.Parse(m.Payload) is Dictionary<object, object> d ? (string)d["reason"] : m.Kind;
            }
        }

        public static int Join(int port, string hostSim)
        {
            string v = "[\"v\"]=" + LuaLit.Quote(MainForm.Version), pw = ",[\"pw\"]=" + LuaLit.Quote(Password);
            if (!Sim.Together(hostSim, Sim.Own))
            {
                // the host plays another build of the game: refused, and told so
                Dictionary<object, object> why = null;
                var x = new Client();
                x.Denied += d => why = d;
                x.Connect("127.0.0.1", port, "Player", Password);
                Wait(() => why != null);
                Shared.Check(why != null && (string)why["reason"] == "sim" && Sim.Of(why) == hostSim, "player: refused by a host whose game computes another world (" + hostSim + ")");
                Shared.Check(why != null && MainForm.DeniedText(why).Contains(hostSim), "player:   and told which one");
                x.Dispose();
                return Shared.bad == 0 ? 0 : 1;
            }
            Shared.Check(Ask(port, "{[\"v\"]=\"0.1.2\"" + pw + "}") == "version", "host: another version is refused");
            Shared.Check(Ask(port, "{" + v + pw + ",[\"sim\"]=\"linux-x64\"}") == "sim", "host: a native Linux game is refused");
            Shared.Check(Ask(port, "{" + v + ",[\"sim\"]=\"macos-arm64\"}") == "password", "host: the native Mac game is not refused for its build (asked for the password)");
            Shared.Check(Ask(port, "{" + v + pw + ",[\"sim\"]=\"macos-x64\"}") == "sim", "host: a Mac build nobody knows is refused");
            Shared.Check(Ask(port, "{" + v + "}") == "password", "host: no password is refused");

            Dictionary<object, object> denied = null;
            var bad = new Client();
            bad.Denied += d => denied = d;
            bad.Connect("127.0.0.1", port, "Player", "wrong");
            Wait(() => denied != null);
            Shared.Check(denied != null && (string)denied["reason"] == "password", "player: told that the password is wrong");
            bad.Dispose();

            using (var wire = new Wire(port))
            {
                var link = new SessionLink();
                var inbox = new Inbox("host");
                string you = null, how = null;
                byte[][] parts = null; string sha = null;
                bool back = false, refused = false;
                Client Connect(bool resume)
                {
                    var c = new Client(link);
                    c.Denied += d => denied = d;
                    c.Resumed += () => back = true;
                    c.ResumeRefused += () => refused = true;
                    c.Received += m =>
                    {
                        var t = LuaLit.Parse(m.Payload) as Dictionary<object, object>;
                        if (m.Kind == "welcome") { if (Sim.Of(t) == hostSim && (string)t["v"] == MainForm.Version) you = (string)t["you"]; }
                        else if (m.Kind == "act") inbox.Take(m);
                        else if (m.Kind == "how") how = m.Payload;
                        else if (m.Kind == "resync_bin") { parts = parts ?? new byte[(int)(double)t["n"]][]; parts[(int)(double)t["i"]] = m.Data; sha = (string)t["sha"]; }
                    };
                    c.Connect("127.0.0.1", wire.Port, "Pl\u00e4yer 1", Password, resume);
                    return c;
                }
                denied = null;
                var cl = Connect(false);
                Shared.Check(Wait(() => you != null) && you.StartsWith("Pl\u00e4yer1#", StringComparison.Ordinal), "player: let in with the password, welcomed by name (" + you + ")");

                // both ends send at once; in the middle, the network goes away
                cl.Send(Msg.Make("go", "p", "{}"));
                bool cut = false;
                for (int i = 0; i < Count; i++)
                {
                    cl.Send(Msg.Make("act", "p", Payload("player", i)));
                    if (i % 10 == 0) Thread.Sleep(5);
                    if (i == Count / 2)
                    {
                        wire.Cut(); cut = true;
                        // (what is sent meanwhile waits in the link)
                        for (int k = 0; k < 40; k++) cl.Send(Msg.Make("act", "p", Payload("player", ++i)));
                        cl.Dispose();
                        Thread.Sleep(700);
                        cl = Connect(true);
                    }
                }
                Shared.Check(cut && Wait(() => back) && !refused && denied == null, "player: back in the same session after a cut");
                Shared.Check(Wait(() => inbox.Next >= Count, 40) && inbox.Next == Count && inbox.Wrong == null, "player: " + inbox.Next + " of " + Count + " messages of the host, in order" + (inbox.Wrong != null ? " (" + inbox.Wrong + ")" : ""));

                cl.Send(Msg.Make("want_save", "p", "{}"));
                bool whole = Wait(() => parts != null && parts.All(p => p != null), 30);
                var all = whole ? parts.SelectMany(p => p).ToArray() : new byte[0];
                Shared.Check(whole && Facts.Sha(all) == sha && all.SequenceEqual(Facts.World(3)), "player: the savegame in " + (parts?.Length ?? 0) + " parts, checksum right");

                cl.Send(Msg.Make("how", "p", "{}"));
                Shared.Check(Wait(() => how != null) && how == "{[\"got\"]=" + Count + ",[\"wrong\"]=\"\",[\"away\"]=1,[\"resumed\"]=1,[\"left\"]=0}", "player: the host got everything (" + how + ")");
                cl.Leave();
            }
            return Shared.bad == 0 ? 0 : 1;
        }

        /// <summary>A wire that can be cut: passes a local port's connections on to the host.</summary>
        sealed class Wire : IDisposable
        {
            readonly TcpListener l = new TcpListener(IPAddress.Loopback, 0);
            readonly List<TcpClient> all = new List<TcpClient>();
            public int Port => ((IPEndPoint)l.LocalEndpoint).Port;
            public Wire(int to)
            {
                l.Start();
                new Thread(() =>
                {
                    try
                    {
                        while (true)
                        {
                            var a = l.AcceptTcpClient(); var b = new TcpClient("127.0.0.1", to);
                            lock (all) { all.Add(a); all.Add(b); }
                            Pump(a, b); Pump(b, a);
                        }
                    }
                    catch { }
                }) { IsBackground = true }.Start();
            }
            static void Pump(TcpClient a, TcpClient b) => new Thread(() =>
            {
                try { var s = a.GetStream(); var d = b.GetStream(); var buf = new byte[65536]; int n; while ((n = s.Read(buf, 0, buf.Length)) > 0) d.Write(buf, 0, n); } catch { }
                try { a.Close(); } catch { }
                try { b.Close(); } catch { }
            }) { IsBackground = true }.Start();
            public void Cut() { lock (all) { foreach (var c in all) try { c.Client.LingerState = new LingerOption(true, 0); c.Close(); } catch { } all.Clear(); } }
            public void Dispose() { Thread.Sleep(300); try { l.Stop(); } catch { } Cut(); }
        }
    }
}
