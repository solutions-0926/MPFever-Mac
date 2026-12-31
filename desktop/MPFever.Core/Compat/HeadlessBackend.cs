// No window at all: the launcher's logic with a thread of its own for what the interface's thread does. The dedicated server
// (--server on a machine without a screen) and the tests run on it.
using System;
using System.Collections.Concurrent;
using System.Drawing;
using System.Threading;

namespace System.Windows.Forms
{
    public sealed class HeadlessBackend : FormsBackend
    {
        readonly BlockingCollection<Action> queue = new BlockingCollection<Action>();
        int uiThread;
        Form main;
        public Form Main => main;
        /// <summary>Called with every question nobody can answer here (the text, the answer taken).</summary>
        public static Action<string, DialogResult> Unanswered;
        public override bool HasWindows => false;
        public override bool OnUiThread => uiThread == 0 || Environment.CurrentManagedThreadId == uiThread;
        public override void Post(Action a) => queue.Add(a);

        public override void Run(Form f)
        {
            main = f;
            uiThread = Environment.CurrentManagedThreadId;
            f.RaiseShown();
            while (!f.Closed_)
            {
                if (!queue.TryTake(out var a, 200)) continue;
                try { a(); }
                catch (Exception e) { Console.Error.WriteLine("error: " + e); }
            }
            uiThread = 0;
        }

        /// <summary>A dialog that nobody can see is cancelled.</summary>
        public override DialogResult ShowDialog(Form f, IWin32Window owner) { Unanswered?.Invoke(f.Text, DialogResult.Cancel); return DialogResult.Cancel; }

        /// <summary>The answer that changes nothing: OK for a notice, else No or Cancel.</summary>
        public override DialogResult Message(IWin32Window owner, string text, string caption, MessageBoxButtons buttons, MessageBoxIcon icon)
        {
            var r = buttons == MessageBoxButtons.OK ? DialogResult.OK : buttons == MessageBoxButtons.YesNo ? DialogResult.No : DialogResult.Cancel;
            Unanswered?.Invoke(text, r);
            return r;
        }
        public override string OpenFile(string title, string filter) => null;
        public override void SetClipboard(string text) { }
        public override void ShowMenu(Control at, ContextMenuStrip menu) => menu.RaiseClosed();
        public override IDisposable StartTimer(int ms, Action tick)
        {
            // (one tick waiting at most: a busy interface thread does not find a pile of them)
            int waiting = 0;
            return new System.Threading.Timer(_ =>
            {
                if (Interlocked.Exchange(ref waiting, 1) == 1) return;
                Post(() => { Interlocked.Exchange(ref waiting, 0); tick(); });
            }, null, ms, ms);
        }
        public override void Changed(Control c) { }
        public override void Close(Form f) { if (f == main) Post(() => { }); }
        public override void Focus(Control c) { }
        public override void DrawTo(Form f, Bitmap b) { }
    }
}
