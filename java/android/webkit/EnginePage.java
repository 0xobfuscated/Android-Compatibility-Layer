package android.webkit;

import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.graphics.Canvas;
import android.graphics.Rect;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.util.Base64;
import android.util.Log;
import android.view.KeyEvent;
import android.view.MotionEvent;

import org.json.JSONArray;
import org.json.JSONException;
import org.json.JSONObject;

import runtime.WebEngine;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileInputStream;
import java.io.IOException;
import java.io.InputStream;
import java.lang.reflect.Method;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;

final class EnginePage implements WebEngine.Listener
{
    private static final String TAG = "WebViewPage";
    private static final String LOCAL = "https://appassets.acl.invalid";
    private static final String ASSET_PREFIX = "file:///android_asset/";
    private static final String BRIDGE_MARK = "\u0001acl\u0001";
    private static final String USER_AGENT =
        "Mozilla/5.0 (Linux; Android 14; wv) AppleWebKit/537.36 (KHTML, like Gecko) Version/4.0 Chrome/128.0 Mobile Safari/537.36";

    private final WebView mView;
    private final WebEngine mEngine;
    private final Handler mMain = new Handler(Looper.getMainLooper());
    private final List<Runnable> mWaiting = new ArrayList<>();
    private final Map<String, byte[]> mInline = new ConcurrentHashMap<>();
    private final Map<String, String> mInlineTypes = new ConcurrentHashMap<>();

    private String mSession;
    private String mTarget;
    private String mBridgeScript;
    private String mRequested;
    private String mShownUrl;
    private volatile Bitmap mFrame;
    private int mInlineCount;
    private boolean mClosed;

    EnginePage(WebView view, WebEngine engine)
    {
        mView = view;
        mEngine = engine;

        mEngine.send(null, "Target.createTarget", object("url", "about:blank"), created ->
        {
            mTarget = created.optString("targetId");
            mEngine.send(null, "Target.attachToTarget", object("targetId", mTarget, "flatten", true), attached ->
            {
                attach(attached.optString("sessionId"));
            });
        });
    }

    private synchronized void attach(String session)
    {
        mSession = session;
        mEngine.listen(session, this);

        mEngine.send(session, "Page.enable", null, null);
        mEngine.send(session, "Fetch.enable", object("patterns", new JSONArray().put(object("urlPattern", "*"))), null);
        mEngine.send(session, "Emulation.setUserAgentOverride", object("userAgent", userAgent()), null);
        mEngine.send(session, "Emulation.setTouchEmulationEnabled", object("enabled", true), null);

        for (Runnable waiting : mWaiting)
        {
            waiting.run();
        }
        mWaiting.clear();
    }

    private String userAgent()
    {
        String chosen = mView.settings().getUserAgentString();
        if (chosen == null || chosen.isEmpty())
        {
            return USER_AGENT;
        }
        return chosen;
    }

    private synchronized void command(String method, JSONObject params, WebEngine.Reply reply)
    {
        Runnable send = () ->
        {
            mEngine.send(mSession, method, params, reply);
        };

        if (mClosed)
        {
            return;
        }
        if (mSession == null)
        {
            mWaiting.add(send);
        }
        else
        {
            send.run();
        }
    }

    void resize(int width, int height)
    {
        if (width <= 0 || height <= 0)
        {
            return;
        }

        float density = density();
        command("Emulation.setDeviceMetricsOverride",
            object("width", Math.round(width / density), "height", Math.round(height / density),
                "deviceScaleFactor", density, "mobile", true), null);
        command("Page.stopScreencast", null, null);
        command("Page.startScreencast", object("format", "jpeg", "quality", 90, "maxWidth", width, "maxHeight", height), null);
    }

    private float density()
    {
        return mView.getResources().getDisplayMetrics().density;
    }

    void load(String url, String inlineData)
    {
        String target = toBrowser(url);

        if (inlineData != null)
        {
            String type = "text/html";
            if (url.startsWith("data:"))
            {
                type = url.substring("data:".length(), url.indexOf(','));
            }
            if (!target.startsWith("http"))
            {
                target = LOCAL + "/inline/" + (++mInlineCount);
            }
            mInline.put(target, inlineData.getBytes(StandardCharsets.UTF_8));
            mInlineTypes.put(target, type);
        }

        mRequested = target;
        mShownUrl = url;

        resize(mView.getWidth(), mView.getHeight());
        command("Emulation.setScriptExecutionDisabled", object("value", !mView.settings().getJavaScriptEnabled()), null);
        command("Page.navigate", object("url", target), result ->
        {
            String error = result.optString("errorText");
            if (!error.isEmpty())
            {
                reportError(mShownUrl, error);
            }
        });
    }

    private void reportError(String url, String description)
    {
        mMain.post(() ->
        {
            WebView.LocalResourceRequest request = describe(url, "GET");
            WebView.LocalResourceError error = new WebView.LocalResourceError(WebViewClient.ERROR_UNKNOWN, description);
            mView.client().onReceivedError(mView, request, error);
        });
    }

    private static String toBrowser(String url)
    {
        if (url.startsWith(ASSET_PREFIX))
        {
            return LOCAL + "/android_asset/" + url.substring(ASSET_PREFIX.length());
        }
        if (url.startsWith("file://"))
        {
            return LOCAL + "/file" + url.substring("file://".length());
        }
        return url;
    }

    private static String toApp(String url)
    {
        if (url.startsWith(LOCAL + "/android_asset/"))
        {
            return ASSET_PREFIX + url.substring((LOCAL + "/android_asset/").length());
        }
        if (url.startsWith(LOCAL + "/file/"))
        {
            return "file://" + url.substring((LOCAL + "/file").length());
        }
        return url;
    }

    void evaluate(String script, ValueCallback<String> callback)
    {
        command("Runtime.evaluate", object("expression", script, "returnByValue", true), reply ->
        {
            if (callback == null)
            {
                return;
            }

            String encoded = encode(reply.optJSONObject("result"));
            mMain.post(() ->
            {
                callback.onReceiveValue(encoded);
            });
        });
    }

    private static String encode(JSONObject remote)
    {
        if (remote == null || !remote.has("value") || remote.isNull("value"))
        {
            return "null";
        }

        Object value = remote.opt("value");
        if (value instanceof String)
        {
            return JSONObject.quote((String)value);
        }
        return value.toString();
    }

    void installInterfaces(Map<String, Object> interfaces)
    {
        StringBuilder script = new StringBuilder();

        for (Map.Entry<String, Object> entry : interfaces.entrySet())
        {
            String name = JSONObject.quote(entry.getKey());
            script.append("window[").append(name).append("]={};");

            for (Method method : entry.getValue().getClass().getMethods())
            {
                if (!method.isAnnotationPresent(JavascriptInterface.class))
                {
                    continue;
                }

                String member = JSONObject.quote(method.getName());
                script.append("window[").append(name).append("][").append(member).append("]=function(){")
                    .append("var r=prompt(").append(JSONObject.quote(BRIDGE_MARK)).append("+JSON.stringify([")
                    .append(name).append(',').append(member).append(",Array.prototype.slice.call(arguments)]));")
                    .append("return r?JSON.parse(r)[0]:undefined;};");
            }
        }

        if (mBridgeScript != null)
        {
            command("Page.removeScriptToEvaluateOnNewDocument", object("identifier", mBridgeScript), null);
        }
        command("Page.addScriptToEvaluateOnNewDocument", object("source", script.toString()), result ->
        {
            mBridgeScript = result.optString("identifier");
        });
    }

    private String callInterface(String request) throws Exception
    {
        JSONArray call = new JSONArray(request);
        Object target = mView.javascriptInterface(call.getString(0));
        JSONArray arguments = call.getJSONArray(2);

        if (target == null)
        {
            return "";
        }

        for (Method method : target.getClass().getMethods())
        {
            Class<?>[] types = method.getParameterTypes();
            if (!method.getName().equals(call.getString(1)) || types.length != arguments.length()
                || !method.isAnnotationPresent(JavascriptInterface.class))
            {
                continue;
            }

            Object[] values = new Object[types.length];
            for (int index = 0; index < types.length; ++index)
            {
                values[index] = convert(arguments, index, types[index]);
            }

            method.setAccessible(true);
            Object result = method.invoke(target, values);
            if (result == null)
            {
                return "";
            }
            return new JSONArray().put(result).toString();
        }

        return "";
    }

    private static Object convert(JSONArray arguments, int index, Class<?> type) throws JSONException
    {
        if (type == int.class)
        {
            return arguments.optInt(index);
        }
        if (type == long.class)
        {
            return arguments.optLong(index);
        }
        if (type == boolean.class)
        {
            return arguments.optBoolean(index);
        }
        if (type == double.class)
        {
            return arguments.optDouble(index);
        }
        if (type == float.class)
        {
            return (float)arguments.optDouble(index);
        }
        if (arguments.isNull(index))
        {
            return null;
        }
        return arguments.getString(index);
    }

    @Override
    public void onEvent(String method, JSONObject params)
    {
        switch (method)
        {
            case "Page.screencastFrame":
                onFrame(params);
                break;
            case "Fetch.requestPaused":
                onRequest(params);
                break;
            case "Page.javascriptDialogOpening":
                onDialog(params);
                break;
            case "Page.frameRequestedNavigation":
                onExternalNavigation(params);
                break;
            case "Page.loadEventFired":
                onLoaded();
                break;
            default:
                break;
        }
    }

    private void onExternalNavigation(JSONObject params)
    {
        String url = params.optString("url");
        if (!mTarget.equals(params.optString("frameId")) || url.matches("(?i)(https?|data|blob|about|javascript):.*"))
        {
            return;
        }

        WebView.LocalResourceRequest asked = describe(url, "GET");
        mMain.post(() ->
        {
            mView.client().shouldOverrideUrlLoading(mView, asked);
        });
    }

    private void onFrame(JSONObject params)
    {
        byte[] data = Base64.decode(params.optString("data"), Base64.DEFAULT);
        mFrame = BitmapFactory.decodeByteArray(data, 0, data.length);
        command("Page.screencastFrameAck", object("sessionId", params.optInt("sessionId")), null);
        mView.postInvalidate();
    }

    private void onDialog(JSONObject params)
    {
        String message = params.optString("message");
        String answer = "";
        boolean accept = "alert".equals(params.optString("type"));

        if (message.startsWith(BRIDGE_MARK))
        {
            accept = true;
            try
            {
                answer = callInterface(message.substring(BRIDGE_MARK.length()));
            }
            catch (Exception cause)
            {
                Log.w(TAG, "a JavaScript interface call failed", cause);
            }
        }

        command("Page.handleJavaScriptDialog", object("accept", accept, "promptText", answer), null);
    }

    private void onLoaded()
    {
        command("Runtime.evaluate", object("expression", "[document.title, location.href]", "returnByValue", true),
            reply ->
            {
                JSONObject remote = reply.optJSONObject("result");
                if (remote == null)
                {
                    return;
                }

                JSONArray pair = remote.optJSONArray("value");
                if (pair == null || "about:blank".equals(pair.optString(1)))
                {
                    return;
                }

                String title = pair.optString(0);
                String location = pair.optString(1);
                String url;
                if (location.startsWith(LOCAL + "/inline/"))
                {
                    url = mShownUrl;
                }
                else
                {
                    url = toApp(location);
                }

                mMain.post(() ->
                {
                    mView.enginePageLoaded(url, title);
                });
            });
    }

    private void onRequest(JSONObject params)
    {
        String id = params.optString("requestId");
        JSONObject request = params.optJSONObject("request");
        String url = request.optString("url");
        String method = request.optString("method");
        boolean navigation = "Document".equals(params.optString("resourceType")) && mTarget.equals(params.optString("frameId"));

        if (navigation && !url.equals(mRequested))
        {
            WebView.LocalResourceRequest asked = describe(toApp(url), method);
            mMain.post(() ->
            {
                if (mView.client().shouldOverrideUrlLoading(mView, asked))
                {
                    refuse(id, "Aborted");
                    return;
                }

                mRequested = url;
                mShownUrl = toApp(url);
                mView.enginePageStarted(mShownUrl);
                serve(id, url, method);
            });
            return;
        }

        serve(id, url, method);
    }

    private void refuse(String id, String reason)
    {
        command("Fetch.failRequest", object("requestId", id, "errorReason", reason), null);
    }

    private static WebView.LocalResourceRequest describe(String url, String method)
    {
        return new WebView.LocalResourceRequest(Uri.parse(url), method, null);
    }

    private void serve(String id, String url, String method)
    {
        WebView.LocalResourceRequest asked = describe(toApp(url), method);
        byte[] inline = mInline.get(url);

        if (inline != null)
        {
            fulfill(id, 200, mInlineTypes.get(url), null, inline);
            return;
        }

        try
        {
            WebResourceResponse response = mView.client().shouldInterceptRequest(mView, asked);
            if (response != null)
            {
                byte[] body = new byte[0];
                if (response.getData() != null)
                {
                    body = readAll(response.getData());
                }
                int status = response.getStatusCode();
                if (status <= 0)
                {
                    status = 200;
                }
                fulfill(id, status, response.getMimeType(), response.getResponseHeaders(), body);
                return;
            }

            if (url.startsWith(LOCAL))
            {
                String path = Uri.parse(url).getPath();
                fulfill(id, 200, typeOf(path), null, readAll(openLocal(path)));
                return;
            }
        }
        catch (IOException cause)
        {
            refuse(id, "Failed");
            return;
        }

        if (mView.settings().getBlockNetworkLoads() && url.startsWith("http"))
        {
            refuse(id, "InternetDisconnected");
            return;
        }

        command("Fetch.continueRequest", object("requestId", id), null);
    }

    private InputStream openLocal(String path) throws IOException
    {
        if (path.startsWith("/android_asset/"))
        {
            return mView.getContext().getAssets().open(path.substring("/android_asset/".length()));
        }
        if (path.startsWith("/file/") && mView.settings().getAllowFileAccess())
        {
            return new FileInputStream(new File(path.substring("/file".length())));
        }
        throw new IOException("not served: " + path);
    }

    private void fulfill(String id, int status, String type, Map<String, String> headers, byte[] body)
    {
        JSONArray sent = new JSONArray();
        if (type != null && !type.isEmpty())
        {
            sent.put(object("name", "Content-Type", "value", type));
        }
        if (headers != null)
        {
            for (Map.Entry<String, String> header : headers.entrySet())
            {
                sent.put(object("name", header.getKey(), "value", header.getValue()));
            }
        }

        command("Fetch.fulfillRequest",
            object("requestId", id, "responseCode", status, "responseHeaders", sent,
                "body", Base64.encodeToString(body, Base64.NO_WRAP)), null);
    }

    private static byte[] readAll(InputStream stream) throws IOException
    {
        try (InputStream in = stream)
        {
            ByteArrayOutputStream out = new ByteArrayOutputStream();
            byte[] buffer = new byte[1 << 16];
            for (int count = in.read(buffer); count >= 0; count = in.read(buffer))
            {
                out.write(buffer, 0, count);
            }
            return out.toByteArray();
        }
    }

    private static String typeOf(String path)
    {
        String extension = path.substring(path.lastIndexOf('.') + 1);
        String type = MimeTypeMap.getSingleton().getMimeTypeFromExtension(extension);
        if (type == null)
        {
            type = "text/plain";
        }
        if (type.startsWith("text/"))
        {
            type += "; charset=utf-8";
        }
        return type;
    }

    void draw(Canvas canvas)
    {
        Bitmap frame = mFrame;
        if (frame != null)
        {
            canvas.drawBitmap(frame, null, new Rect(mView.getScrollX(), mView.getScrollY(),
                mView.getScrollX() + mView.getWidth(), mView.getScrollY() + mView.getHeight()), null);
        }
    }

    void touch(MotionEvent event)
    {
        String type;
        switch (event.getActionMasked())
        {
            case MotionEvent.ACTION_DOWN:
                type = "touchStart";
                break;
            case MotionEvent.ACTION_MOVE:
                type = "touchMove";
                break;
            case MotionEvent.ACTION_UP:
                type = "touchEnd";
                break;
            case MotionEvent.ACTION_CANCEL:
                type = "touchCancel";
                break;
            default:
                return;
        }

        JSONArray points = new JSONArray();
        if (type.equals("touchStart") || type.equals("touchMove"))
        {
            points.put(object("x", event.getX() / density(), "y", event.getY() / density()));
        }
        command("Input.dispatchTouchEvent", object("type", type, "touchPoints", points), null);
    }

    boolean key(KeyEvent event)
    {
        String name;
        int code;
        switch (event.getKeyCode())
        {
            case KeyEvent.KEYCODE_DEL:
                name = "Backspace";
                code = 8;
                break;
            case KeyEvent.KEYCODE_ENTER:
                name = "Enter";
                code = 13;
                break;
            case KeyEvent.KEYCODE_DPAD_LEFT:
                name = "ArrowLeft";
                code = 37;
                break;
            case KeyEvent.KEYCODE_DPAD_UP:
                name = "ArrowUp";
                code = 38;
                break;
            case KeyEvent.KEYCODE_DPAD_RIGHT:
                name = "ArrowRight";
                code = 39;
                break;
            case KeyEvent.KEYCODE_DPAD_DOWN:
                name = "ArrowDown";
                code = 40;
                break;
            default:
                int typed = event.getUnicodeChar();
                if (typed == 0)
                {
                    return false;
                }
                command("Input.insertText", object("text", new String(Character.toChars(typed))), null);
                return true;
        }

        String text = "";
        if (code == 13)
        {
            text = "\r";
        }
        command("Input.dispatchKeyEvent", object("type", "keyDown", "key", name, "windowsVirtualKeyCode", code, "text", text), null);
        command("Input.dispatchKeyEvent", object("type", "keyUp", "key", name, "windowsVirtualKeyCode", code), null);
        return true;
    }

    synchronized void close()
    {
        mClosed = true;
        if (mSession != null)
        {
            mEngine.listen(mSession, null);
            mEngine.send(null, "Target.closeTarget", object("targetId", mTarget), null);
        }
    }

    private static JSONObject object(Object... pairs)
    {
        JSONObject built = new JSONObject();
        try
        {
            for (int index = 0; index + 1 < pairs.length; index += 2)
            {
                built.put((String)pairs[index], pairs[index + 1]);
            }
        }
        catch (JSONException impossible)
        {
            throw new IllegalArgumentException(impossible);
        }
        return built;
    }
}
