package runtime;

import android.os.ParcelFileDescriptor;
import android.util.Log;

import org.json.JSONException;
import org.json.JSONObject;

import java.io.BufferedInputStream;
import java.io.ByteArrayOutputStream;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Map;

public final class WebEngine
{
    public interface Reply
    {
        void onReply(JSONObject result);
    }

    public interface Listener
    {
        void onEvent(String method, JSONObject params);
    }

    private static final String TAG = "WebEngine";
    private static final String DESCRIPTORS = "ACL_WEBVIEW_FDS";

    private static WebEngine sInstance;

    private final OutputStream mOut;
    private final Map<Integer, Reply> mReplies = new HashMap<>();
    private final Map<String, Listener> mListeners = new HashMap<>();
    private int mNextId = 1;

    public static synchronized WebEngine get()
    {
        String descriptors = System.getenv(DESCRIPTORS);
        if (sInstance == null && descriptors != null)
        {
            String[] pair = descriptors.split(",");
            sInstance = new WebEngine(Integer.parseInt(pair[0]), Integer.parseInt(pair[1]));
        }
        return sInstance;
    }

    private WebEngine(int toBrowser, int fromBrowser)
    {
        mOut = new FileOutputStream(ParcelFileDescriptor.adoptFd(toBrowser).getFileDescriptor());
        final InputStream in = new BufferedInputStream(
            new FileInputStream(ParcelFileDescriptor.adoptFd(fromBrowser).getFileDescriptor()), 1 << 16);

        Thread reader = new Thread("webview-engine")
        {
            @Override
            public void run()
            {
                read(in);
            }
        };
        reader.setDaemon(true);
        reader.start();
    }

    public synchronized void send(String session, String method, JSONObject params, Reply reply)
    {
        try
        {
            JSONObject message = new JSONObject();
            int id = mNextId++;
            message.put("id", id);
            message.put("method", method);
            if (params != null)
            {
                message.put("params", params);
            }
            if (session != null)
            {
                message.put("sessionId", session);
            }
            if (reply != null)
            {
                mReplies.put(id, reply);
            }

            mOut.write(message.toString().getBytes(StandardCharsets.UTF_8));
            mOut.write(0);
            mOut.flush();
        }
        catch (IOException | JSONException cause)
        {
            Log.w(TAG, "cannot send " + method + ": " + cause);
        }
    }

    public synchronized void listen(String session, Listener listener)
    {
        if (listener == null)
        {
            mListeners.remove(session);
        }
        else
        {
            mListeners.put(session, listener);
        }
    }

    private void read(InputStream in)
    {
        ByteArrayOutputStream message = new ByteArrayOutputStream();

        try
        {
            for (int next = in.read(); next >= 0; next = in.read())
            {
                if (next != 0)
                {
                    message.write(next);
                    continue;
                }

                dispatch(new String(message.toByteArray(), StandardCharsets.UTF_8));
                message.reset();
            }
        }
        catch (IOException cause)
        {
            Log.w(TAG, "the browser pipe failed: " + cause);
        }

        Log.w(TAG, "the host browser is gone, so WebView pages stop here");
    }

    private void dispatch(String text)
    {
        try
        {
            JSONObject message = new JSONObject(text);

            if (message.has("id"))
            {
                Reply reply;
                synchronized (this)
                {
                    reply = mReplies.remove(message.getInt("id"));
                }
                if (message.has("error"))
                {
                    Log.w(TAG, "the browser refused a command: " + message.getJSONObject("error"));
                }
                else if (reply != null)
                {
                    reply.onReply(message.getJSONObject("result"));
                }
                return;
            }

            Listener listener;
            synchronized (this)
            {
                listener = mListeners.get(message.optString("sessionId"));
            }
            if (listener != null)
            {
                listener.onEvent(message.getString("method"), message.getJSONObject("params"));
            }
        }
        catch (Exception cause)
        {
            Log.w(TAG, "a browser message was dropped", cause);
        }
    }
}
