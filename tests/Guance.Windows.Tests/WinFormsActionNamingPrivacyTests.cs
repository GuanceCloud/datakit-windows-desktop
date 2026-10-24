#if WINDOWS
using System.Collections.Concurrent;
using System.Net;
using System.Net.Http;
using System.IO;
using System.Reflection;
using Xunit;
using Forms = System.Windows.Forms;

namespace Guance.Windows.Tests;

[Collection(WpfUiTestCollection.Name)]
[Trait("Execution", "DesktopUiRuntime")]
public sealed class WinFormsActionNamingPrivacyTests
{
    [Fact]
    public async Task InputActionsAndShortcuts_NeverUseInputValues_WhenReplayIsDisabled()
    {
        var completed = new TaskCompletionSource(TaskCreationOptions.RunContinuationsAsynchronously);
        var thread = new Thread(() =>
        {
            try
            {
                VerifyInputNames();
                completed.SetResult();
            }
            catch (Exception error)
            {
                completed.SetException(error);
            }
        }) { IsBackground = true };
        thread.SetApartmentState(ApartmentState.STA);
        thread.Start();
        await completed.Task.WaitAsync(TimeSpan.FromSeconds(30));
    }

    private static void VerifyInputNames()
    {
        var cache = Path.Combine(Path.GetTempPath(), "guance-action-privacy-" + Guid.NewGuid());
        var bodies = new ConcurrentQueue<string>();
        var client = new GuanceClient(new GuanceConfig
        {
            DatakitUrl = "http://127.0.0.1:1",
            RumAppId = "synthetic-action-privacy",
            CacheDirectory = cache,
            CompressIntakeRequests = false,
            FlushInterval = TimeSpan.FromHours(1),
            SessionReplay = new RumSessionReplayConfig { Enabled = false },
            HttpMessageHandlerFactory = () => new CaptureHandler(bodies)
        });
        try
        {
            using var form = new Forms.Form
            {
                Text = "Synthetic privacy test", ShowInTaskbar = false,
                StartPosition = Forms.FormStartPosition.Manual,
                Location = new System.Drawing.Point(-30000, -30000)
            };
            Forms.Control[] inputs =
            [
                new Forms.TextBox { Text = "synthetic-personal-input" },
                new Forms.TextBox { Text = "synthetic-password-system", UseSystemPasswordChar = true },
                new Forms.TextBox { Text = "synthetic-password-custom", PasswordChar = '*' },
                new Forms.TextBox { Text = "synthetic-named-password", Name = "PasswordInput", UseSystemPasswordChar = true },
                new Forms.RichTextBox { Text = "synthetic-rich-input" },
                new Forms.MaskedTextBox { Text = "synthetic-masked-input" },
                new Forms.ComboBox { Text = "synthetic-combo-input" },
                new Forms.NumericUpDown { Maximum = 1000000, Value = 987654 },
                new Forms.DateTimePicker { Format = Forms.DateTimePickerFormat.Custom, CustomFormat = "yyyyMMdd", Value = new DateTime(2001, 2, 3) }
            ];
            form.Controls.AddRange(inputs);
            using var strip = new Forms.ToolStrip();
            var stripInput = new Forms.ToolStripTextBox { Text = "synthetic-toolbar-input" };
            strip.Items.Add(stripInput);
            form.Controls.Add(strip);
            client.EnableAutomaticInstrumentation(new AutomaticInstrumentationOptions
            {
                EnableWpf = false, EnableWinForms = true, EnableWinUI = false,
                EnableWebView = false, EnableHttpClient = false, EnableAppLaunch = false,
                EnableUnhandledException = false, EnableUiThreadBlock = false
            });
            Exception? callbackError = null;
            using var timer = new Forms.Timer { Interval = 200 };
            timer.Tick += (_, _) =>
            {
                timer.Stop();
                try
                {
                    foreach (var input in inputs)
                    {
                        // Each interaction gets its own action window, avoiding the action protection interval.
                        client.StartView("Input focus");
                        input.Focus();
                        client.StopView();
                        client.StartView("Input shortcut");
                        typeof(Forms.Control).GetMethod("OnKeyDown", BindingFlags.Instance | BindingFlags.NonPublic)!
                            .Invoke(input, [new Forms.KeyEventArgs(Forms.Keys.Control | Forms.Keys.A)]);
                        client.StopView();
                    }
                    client.StartView("Toolbar input");
                    stripInput.PerformClick();
                    client.StopView();
                }
                catch (Exception error) { callbackError = error; }
                finally { form.Close(); }
            };
            form.Shown += (_, _) => timer.Start();
            Forms.Application.Run(form);
            SynchronizationContext.SetSynchronizationContext(null);
            if (callbackError is not null) throw callbackError;
            client.FlushAsync().GetAwaiter().GetResult();
            var payload = string.Join("\n", bodies);
            Assert.DoesNotContain("synthetic-personal-input", payload);
            Assert.DoesNotContain("synthetic-password", payload);
            Assert.DoesNotContain("synthetic-named-password", payload);
            Assert.DoesNotContain("synthetic-rich-input", payload);
            Assert.DoesNotContain("synthetic-masked-input", payload);
            Assert.DoesNotContain("synthetic-combo-input", payload);
            Assert.DoesNotContain("synthetic-toolbar-input", payload);
            Assert.DoesNotContain("987654", payload);
            Assert.DoesNotContain("20010203", payload);
            foreach (var name in new[] { "TextBox", "PasswordInput", "RichTextBox", "MaskedTextBox", "ComboBox", "NumericUpDown", "DateTimePicker" })
            {
                Assert.Contains("action_name=" + name + ".Control+A", payload);
            }
        }
        finally
        {
            SynchronizationContext.SetSynchronizationContext(null);
            client.DisposeAsync().AsTask().GetAwaiter().GetResult();
            Directory.Delete(cache, recursive: true);
        }
    }

    private sealed class CaptureHandler(ConcurrentQueue<string> bodies) : HttpMessageHandler
    {
        protected override async Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancellationToken)
        {
            bodies.Enqueue(await request.Content!.ReadAsStringAsync(cancellationToken));
            return new HttpResponseMessage(HttpStatusCode.OK);
        }
    }
}
#endif
