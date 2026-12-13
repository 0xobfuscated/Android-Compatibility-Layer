package android.content;

import java.util.ArrayList;
import java.util.List;

public class ClipboardManager extends android.text.ClipboardManager
{
    private ClipData mPrimary;
    private final List<OnPrimaryClipChangedListener> mListeners = new ArrayList<>();

    public interface OnPrimaryClipChangedListener
    {
        void onPrimaryClipChanged();
    }

    private boolean mShared;

    public void setPrimaryClip(ClipData clip)
    {
        if (clip == null)
        {
            throw new NullPointerException("clip");
        }

        publish(clip);
    }

    private void publish(ClipData clip)
    {
        synchronized (this)
        {
            mPrimary = clip;

            CharSequence text = null;
            if (clip != null)
            {
                text = textOf(clip);
            }

            runtime.WindowBridge window = runtime.WindowBridge.get();
            mShared = window != null && window.setClipboardText(text);
        }

        for (OnPrimaryClipChangedListener listener : new ArrayList<>(mListeners)) listener.onPrimaryClipChanged();
    }

    private static CharSequence textOf(ClipData clip)
    {
        if (clip.getItemCount() == 0)
        {
            return "";
        }

        ClipData.Item item = clip.getItemAt(0);
        if (item.getText() != null)
        {
            return item.getText();
        }
        if (item.getIntent() != null)
        {
            return item.getIntent().toUri(Intent.URI_INTENT_SCHEME);
        }
        if (item.getUri() != null)
        {
            return item.getUri().toString();
        }
        return "";
    }

    public ClipData getPrimaryClip()
    {
        String host = null;
        runtime.WindowBridge window = runtime.WindowBridge.get();
        if (window != null)
        {
            host = window.clipboardText();
        }

        synchronized (this)
        {
            if (host == null)
            {
                if (mShared)
                {
                    return null;
                }
                return mPrimary;
            }
            if (mPrimary != null && host.contentEquals(textOf(mPrimary)))
            {
                return mPrimary;
            }

            return ClipData.newPlainText("", host);
        }
    }

    public boolean hasPrimaryClip()
    {
        return getPrimaryClip() != null;
    }

    public ClipDescription getPrimaryClipDescription()
    {
        ClipData clip = getPrimaryClip();
        if (clip == null)
        {
            return null;
        }
        return clip.getDescription();
    }

    public void clearPrimaryClip()
    {
        publish(null);
    }

    public CharSequence getText()
    {
        ClipData clip = getPrimaryClip();
        if (clip == null || clip.getItemCount() == 0)
        {
            return null;
        }

        return clip.getItemAt(0).getText();
    }

    public void setText(CharSequence text)
    {
        setPrimaryClip(ClipData.newPlainText("", text));
    }

    public boolean hasText()
    {
        CharSequence text = getText();
        return text != null && text.length() > 0;
    }

    public void addPrimaryClipChangedListener(OnPrimaryClipChangedListener listener)
    {
        if (listener != null && !mListeners.contains(listener)) mListeners.add(listener);
    }

    public void removePrimaryClipChangedListener(OnPrimaryClipChangedListener listener)
    {
        mListeners.remove(listener);
    }
}
