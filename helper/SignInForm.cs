using System.Diagnostics;
using System.Drawing;
using System.Linq;
using System.Windows.Forms;
using Microsoft.Web.WebView2.WinForms;

// SoundCloud sign-in in the WebView2 profile the game also uses. Only Go+ tracks need it.
class SignInForm : Form
{
    readonly WebView2 _wv = new WebView2 { Dock = DockStyle.Fill };

    public SignInForm()
    {
        Text = "Sign in to SoundCloud (DS2 Walkman)";
        Size = new Size(980, 760);
        MinimumSize = new Size(600, 500);
        StartPosition = FormStartPosition.CenterScreen;
        Controls.Add(_wv);
        Load += async (s, e) =>
        {
            if (!Web.RuntimeInstalled())
            {
                if (MessageBox.Show(this, "Microsoft Edge WebView2 Runtime is missing. SoundCloud playback needs it.\n\nOpen the download page?",
                        Text, MessageBoxButtons.YesNo, MessageBoxIcon.Warning) == DialogResult.Yes)
                    Process.Start("https://go.microsoft.com/fwlink/p/?LinkId=2124703");
                Close();
                return;
            }
            await _wv.EnsureCoreWebView2Async(await Web.CreateEnvAsync());
            _wv.CoreWebView2.Navigate("https://soundcloud.com/signin");
            _wv.CoreWebView2.SourceChanged += async (s2, e2) =>
            {
                var cookies = await _wv.CoreWebView2.CookieManager.GetCookiesAsync("https://soundcloud.com");
                if (cookies.Any(c => c.Name == "oauth_token" && c.Value.Length > 0))
                {
                    MessageBox.Show(this, "Signed in. You can close this window and start the game.", Text);
                    Close();
                }
            };
        };
    }
}
