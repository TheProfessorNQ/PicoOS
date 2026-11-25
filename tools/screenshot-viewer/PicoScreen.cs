using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.Drawing.Imaging;
using System.IO;
using System.IO.Ports;
using System.Security.Cryptography;
using System.Text;
using System.Threading;
using System.Threading.Tasks;
using System.Windows.Forms;

namespace PicoOS.Screen {
    internal static class Frame {
        internal static string Hash(byte[] data) {
            using (var sha = SHA256.Create()) return BitConverter.ToString(sha.ComputeHash(data)).Replace("-", "").ToLowerInvariant();
        }
        static int Hex(char c) {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return c - 'a' + 10;
            throw new InvalidDataException("Invalid screenshot hex data.");
        }
        internal static byte[] Decode(Func<string> read, Action<int> progress) {
            if (read() != "BEGIN 320 320 RGB666") throw new InvalidDataException("Unsupported screenshot format.");
            var pixels = new byte[320 * 320 * 3];
            for (int row = 0; row < 320; ++row) {
                for (int part = 0; part < 4; ++part) {
                    string line = read(), prefix = "ROW " + row + " " + part + " ";
                    if (!line.StartsWith(prefix, StringComparison.Ordinal) || line.Length != prefix.Length + 480)
                        throw new InvalidDataException("Missing or damaged screenshot row " + row + ".");
                    for (int i = 0; i < 240; ++i)
                        pixels[row * 960 + part * 240 + i] = (byte)((Hex(line[prefix.Length + i * 2]) << 4) | Hex(line[prefix.Length + i * 2 + 1]));
                }
                if (progress != null && row % 8 == 7) progress((row + 1) * 100 / 320);
            }
            if (read() != "END " + Hash(pixels) || read() != "OK SNAP")
                throw new InvalidDataException("Screenshot checksum or completion did not match.");
            return pixels;
        }
        internal static Bitmap Bitmap(byte[] pixels) {
            if (pixels.Length != 320 * 320 * 3) throw new InvalidDataException("Incomplete pixels.");
            var image = new Bitmap(320, 320, PixelFormat.Format24bppRgb);
            try {
                for (int y = 0; y < 320; ++y) for (int x = 0; x < 320; ++x) {
                    int i = (y * 320 + x) * 3;
                    int r = pixels[i] & 252, g = pixels[i + 1] & 252, b = pixels[i + 2] & 252;
                    image.SetPixel(x, y, Color.FromArgb(r | (r >> 6), g | (g >> 6), b | (b >> 6)));
                }
                return image;
            } catch { image.Dispose(); throw; }
        }
    }
    internal sealed class Capture : IDisposable {
        readonly SerialPort port;
        readonly CancellationToken cancel;
        readonly Stopwatch total = Stopwatch.StartNew();
        readonly string token = Guid.NewGuid().ToString("N").Substring(0, 8);
        uint sequence;
        bool opened;
        internal Capture(string name, CancellationToken cancellation) {
            cancel = cancellation;
            port = new SerialPort(name, 115200, Parity.None, 8, StopBits.One) {
                Encoding = Encoding.ASCII, ReadTimeout = 250, WriteTimeout = 3000,
                DtrEnable = true, NewLine = "\n"
            };
        }
        void Send(string verb) { cancel.ThrowIfCancellationRequested(); port.WriteLine("PUI1 " + token + " " + sequence.ToString("x") + " " + verb); }
        string Read() {
            string prefix = "@PUI1 " + token + " " + sequence.ToString("x") + " ";
            var line = new StringBuilder(560);
            var response = Stopwatch.StartNew();
            while (response.ElapsedMilliseconds < 15000 && total.ElapsedMilliseconds < 45000) {
                cancel.ThrowIfCancellationRequested();
                int c;
                try { c = port.ReadChar(); } catch (TimeoutException) { continue; }
                if (c == '\r') continue;
                if (c == '\n') {
                    string value = line.ToString(); line.Clear();
                    if (!value.StartsWith(prefix, StringComparison.Ordinal)) continue;
                    value = value.Substring(prefix.Length);
                    if (value.StartsWith("ERR ", StringComparison.Ordinal)) throw new IOException("Calc: " + value.Substring(4));
                    return value;
                }
                if (c < 0 || c > 127 || line.Length >= 1024) throw new InvalidDataException("Invalid or oversized USB response.");
                line.Append((char)c);
            }
            throw new TimeoutException("The Calc did not finish the capture. Check its screen and USB connection.");
        }
        internal byte[] Run(Action<int> progress) {
            port.Open(); port.DiscardInBuffer(); port.Write("\n");
            Send("OPEN"); if (Read() != "OK OPEN") throw new IOException("Unexpected session response."); opened = true;
            ++sequence; Send("CAPS"); string caps = Read();
            if (caps != "OK CAPS SNAP" && caps != "OK CAPS SNAP KEY") throw new IOException("This firmware does not provide screenshots.");
            ++sequence; Send("SNAP"); byte[] pixels = Frame.Decode(Read, progress);
            ++sequence; Send("CLOSE"); if (Read() != "OK CLOSED") throw new IOException("Screenshot session did not close cleanly.");
            opened = false; return pixels;
        }
        public void Dispose() {
            if (opened && port.IsOpen) {
                // Best effort only; no key/write command or automatic capture retry.
                try { ++sequence; port.WriteLine("PUI1 " + token + " " + sequence.ToString("x") + " CLOSE"); } catch (IOException) { } catch (InvalidOperationException) { } catch (TimeoutException) { }
            }
            port.Dispose();
        }
    }
    internal sealed class PixelView : Control {
        internal Bitmap Image;
        internal PixelView() { DoubleBuffered = true; BackColor = Color.FromArgb(28, 32, 38); }
        protected override void OnPaint(PaintEventArgs e) {
            base.OnPaint(e);
            if (Image == null) {
                TextRenderer.DrawText(e.Graphics, "Capture the Calc's current screen", Font, ClientRectangle, Color.LightGray,
                    TextFormatFlags.HorizontalCenter | TextFormatFlags.VerticalCenter); return;
            }
            int scale = Math.Max(1, Math.Min(Width, Height) / 320), size = scale * 320;
            e.Graphics.InterpolationMode = InterpolationMode.NearestNeighbor;
            e.Graphics.PixelOffsetMode = PixelOffsetMode.Half;
            e.Graphics.DrawImage(Image, new Rectangle((Width - size) / 2, (Height - size) / 2, size, size));
        }
    }
    internal sealed class Window : Form {
        readonly ComboBox ports = new ComboBox { DropDownStyle = ComboBoxStyle.DropDownList, Width = 100 };
        readonly Button refresh = new Button { Text = "Refresh", AutoSize = true };
        readonly Button capture = new Button { Text = "Capture", AutoSize = true };
        readonly Button cancel = new Button { Text = "Cancel", AutoSize = true, Enabled = false };
        readonly Button save = new Button { Text = "Save PNG…", AutoSize = true, Enabled = false };
        readonly Button copy = new Button { Text = "Copy", AutoSize = true, Enabled = false };
        readonly Label status = new Label { Dock = DockStyle.Bottom, Height = 45, Padding = new Padding(10), Text = "Select the Pico USB port. Close other serial tools first." };
        readonly PixelView view = new PixelView { Dock = DockStyle.Fill };
        CancellationTokenSource cancellation;
        bool closeAfterCapture;
        internal Window(bool enumeratePorts = true) {
            Text = "PicoOS Screenshots"; ClientSize = new Size(690, 735); MinimumSize = new Size(690, 450);
            Font = new Font("Segoe UI", 10); StartPosition = FormStartPosition.CenterScreen;
            var bar = new FlowLayoutPanel { Dock = DockStyle.Top, Height = 48, Padding = new Padding(8) };
            bar.Controls.AddRange(new Control[] { ports, refresh, capture, cancel, save, copy });
            Controls.Add(view); Controls.Add(bar); Controls.Add(status);
            refresh.Click += delegate { RefreshPorts(); };
            capture.Click += async delegate { await CaptureScreen(); };
            cancel.Click += delegate { if (cancellation != null) cancellation.Cancel(); };
            save.Click += delegate { SaveImage(); };
            copy.Click += delegate { try { if (view.Image != null) Clipboard.SetImage(view.Image); } catch (Exception ex) { status.Text = ex.Message; } };
            FormClosing += delegate(object sender, FormClosingEventArgs e) {
                if (cancellation != null) { e.Cancel = true; closeAfterCapture = true; cancellation.Cancel(); }
            };
            FormClosed += delegate { if (view.Image != null) view.Image.Dispose(); };
            if (enumeratePorts) RefreshPorts();
        }
        internal void Preview(string path) {
            ports.Items.Add("COM11"); ports.SelectedIndex = 0;
            status.Text = "Layout preview — no Calc connected.";
            // Create child handles without showing a window or using a COM port.
            typeof(Control).GetMethod("CreateControl", System.Reflection.BindingFlags.Instance | System.Reflection.BindingFlags.NonPublic,
                null, new Type[] { typeof(bool) }, null).Invoke(this, new object[] { true });
            PerformLayout();
            using (var bitmap = new Bitmap(Width, Height)) {
                DrawToBitmap(bitmap, new Rectangle(0, 0, Width, Height));
                bitmap.Save(path, ImageFormat.Png);
            }
        }
        void RefreshPorts() {
            string selected = ports.Text; ports.Items.Clear();
            var names = SerialPort.GetPortNames(); Array.Sort(names, StringComparer.OrdinalIgnoreCase); ports.Items.AddRange(names);
            if (ports.Items.Contains(selected)) ports.SelectedItem = selected;
            else if (names.Length == 1) ports.SelectedIndex = 0;
            capture.Enabled = ports.Items.Count > 0;
            if (names.Length == 0) status.Text = "No serial ports found. Connect the Pico's USB data cable, then Refresh.";
        }
        async Task CaptureScreen() {
            if (ports.SelectedItem == null) { status.Text = "Select the Calc's COM port first."; return; }
            string name = ports.Text;
            cancellation = new CancellationTokenSource();
            ports.Enabled = refresh.Enabled = capture.Enabled = save.Enabled = copy.Enabled = false; cancel.Enabled = true;
            status.Text = "Capturing… the Calc pauses drawing briefly.";
            var captureCancellation = cancellation;
            var progress = new Progress<int>(p => { if (cancellation == captureCancellation) status.Text = "Capturing… " + p + "%"; });
            try {
                byte[] pixels = await Task.Run(() => { using (var client = new Capture(name, cancellation.Token)) return client.Run(p => ((IProgress<int>)progress).Report(p)); });
                var next = Frame.Bitmap(pixels); var old = view.Image; view.Image = next; if (old != null) old.Dispose(); view.Invalidate();
                status.Text = "Verified 320 × 320 screenshot — " + DateTime.Now.ToString("T");
            } catch (OperationCanceledException) { status.Text = "Capture cancelled. Previous image retained."; }
              catch (Exception ex) { status.Text = ex.Message + " Previous image retained."; }
            finally {
                cancellation.Dispose(); cancellation = null;
                ports.Enabled = refresh.Enabled = capture.Enabled = true; cancel.Enabled = false;
                save.Enabled = copy.Enabled = view.Image != null;
                if (closeAfterCapture) Close();
            }
        }
        void SaveImage() {
            using (var dialog = new SaveFileDialog { Filter = "PNG image|*.png", FileName = "PicoOS-" + DateTime.Now.ToString("yyyyMMdd-HHmmss") + ".png", AddExtension = true, OverwritePrompt = true }) {
                if (dialog.ShowDialog(this) != DialogResult.OK) return;
                string temporary = dialog.FileName + "." + Guid.NewGuid().ToString("N") + ".tmp";
                try {
                    view.Image.Save(temporary, ImageFormat.Png);
                    if (File.Exists(dialog.FileName)) File.Replace(temporary, dialog.FileName, null); else File.Move(temporary, dialog.FileName);
                    status.Text = "Saved " + dialog.FileName;
                } catch (Exception ex) { status.Text = "Save failed: " + ex.Message; }
                finally { try { if (File.Exists(temporary)) File.Delete(temporary); } catch (IOException) { } catch (UnauthorizedAccessException) { } }
            }
        }
    }
    internal static class Program {
        [STAThread] static int Main(string[] args) {
            if (args.Length == 1 && args[0] == "--self-test") { try { Tests.Run(); return 0; } catch (Exception ex) { Console.Error.WriteLine(ex); return 1; } }
            Application.EnableVisualStyles(); Application.SetCompatibleTextRenderingDefault(false);
            if (args.Length == 2 && args[0] == "--render-preview") { using (var window = new Window(false)) window.Preview(args[1]); return 0; }
            Application.Run(new Window()); return 0;
        }
    }
    internal static class Tests {
        static List<string> Fixture(byte[] pixels) {
            var lines = new List<string> { "BEGIN 320 320 RGB666" };
            for (int y = 0; y < 320; ++y) for (int p = 0; p < 4; ++p)
                lines.Add("ROW " + y + " " + p + " " + BitConverter.ToString(pixels, y * 960 + p * 240, 240).Replace("-", "").ToLowerInvariant());
            lines.Add("END " + Frame.Hash(pixels)); lines.Add("OK SNAP"); return lines;
        }
        static void Reject(List<string> lines) {
            int at = 0; try { Frame.Decode(() => lines[at++], null); } catch (InvalidDataException) { return; }
            throw new Exception("Malformed frame accepted.");
        }
        internal static void Run() {
            var data = new byte[320 * 320 * 3]; for (int i = 0; i < data.Length; ++i) data[i] = (byte)(i & 252);
            var lines = Fixture(data); int at = 0, percent = 0;
            var decoded = Frame.Decode(() => lines[at++], p => percent = p);
            if (percent != 100 || Frame.Hash(decoded) != Frame.Hash(data)) throw new Exception("Round trip failed.");
            using (var image = Frame.Bitmap(decoded)) if (image.Width != 320 || image.GetPixel(4, 3).A != 255) throw new Exception("Bitmap failed.");
            var bad = new List<string>(lines); bad[0] = "BEGIN 321 320 RGB666"; Reject(bad);
            bad = new List<string>(lines); bad[2] = bad[1]; Reject(bad);
            bad = new List<string>(lines); bad[1] = bad[1].Substring(0, bad[1].Length - 1); Reject(bad);
            bad = new List<string>(lines); bad[1] = bad[1].Substring(0, bad[1].Length - 1) + "z"; Reject(bad);
            bad = new List<string>(lines); bad[1281] = "END " + new string('0', 64); Reject(bad);
            bad = new List<string>(lines); bad[1282] = "ERR CANCELLED"; Reject(bad);
            at = 0; try { Frame.Decode(() => { if (at == 10) throw new IOException("Disconnected"); return lines[at++]; }, null); throw new Exception("Disconnected frame accepted."); } catch (IOException) { }
            Console.WriteLine("Screenshot decoder: valid frame, ordering, bounds, hex, checksum, completion and disconnect passed.");
        }
    }
}
