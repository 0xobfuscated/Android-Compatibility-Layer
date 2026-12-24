package acl.webview;

import android.app.Activity;
import android.os.Bundle;
import android.util.Log;
import android.webkit.JavascriptInterface;
import android.webkit.ValueCallback;
import android.webkit.WebResourceRequest;
import android.webkit.WebView;
import android.webkit.WebViewClient;

public class WebViewActivity extends Activity
{
    private static final String TAG = "WebViewGate";

    public static class Bridge
    {
        @JavascriptInterface
        public int add(int first, int second)
        {
            return first + second;
        }

        @JavascriptInterface
        public void report(int value)
        {
            Log.i(TAG, "page computed " + value);
        }
    }

    @Override
    protected void onCreate(Bundle saved)
    {
        super.onCreate(saved);

        WebView view = new WebView(this);
        view.getSettings().setJavaScriptEnabled(true);
        view.addJavascriptInterface(new Bridge(), "Bridge");
        view.setWebViewClient(new WebViewClient()
        {
            @Override
            public void onPageFinished(WebView finished, String url)
            {
                Log.i(TAG, "finished " + url + " titled " + finished.getTitle());
                finished.evaluateJavascript("document.getElementById('answer').textContent", new ValueCallback<String>()
                {
                    @Override
                    public void onReceiveValue(String value)
                    {
                        Log.i(TAG, "evaluated " + value);
                    }
                });
            }

            @Override
            public boolean shouldOverrideUrlLoading(WebView from, WebResourceRequest request)
            {
                Log.i(TAG, "link " + request.getUrl());
                return true;
            }
        });
        setContentView(view);
        view.loadUrl("file:///android_asset/index.html");
    }
}
