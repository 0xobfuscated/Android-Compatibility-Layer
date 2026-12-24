package android.preference;

import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.util.AttributeSet;
import android.view.View;
import android.view.ViewGroup;
import android.widget.LinearLayout;
import android.widget.TextView;

public class Preference
{
    static final int ID_TITLE = 0x01020016;
    private static final int ID_SUMMARY = 0x01020010;

    static final String ANDROID_NAMESPACE = "http://schemas.android.com/apk/res/android";

    public interface OnPreferenceClickListener
    {
        boolean onPreferenceClick(Preference preference);
    }

    public interface OnPreferenceChangeListener
    {
        boolean onPreferenceChange(Preference preference, Object newValue);
    }

    private final Context mContext;
    private CharSequence mTitle;
    private CharSequence mSummary;
    private String mKey;
    private Object mDefaultValue;
    private Intent mIntent;
    private boolean mEnabled = true;
    private OnPreferenceClickListener mClickListener;
    private OnPreferenceChangeListener mChangeListener;
    private PreferenceManager mManager;
    private Runnable mInvalidator;

    public Preference(Context context)
    {
        this(context, null);
    }

    public Preference(Context context, AttributeSet attributes)
    {
        mContext = context;
        if (attributes == null)
        {
            return;
        }

        mKey = readText(attributes, "key");
        mTitle = readText(attributes, "title");
        mSummary = readText(attributes, "summary");
        mDefaultValue = readText(attributes, "defaultValue");
        mEnabled = attributes.getAttributeBooleanValue(ANDROID_NAMESPACE, "enabled", true);
    }

    String readText(AttributeSet attributes, String name)
    {
        int resource = attributes.getAttributeResourceValue(ANDROID_NAMESPACE, name, 0);
        if (resource != 0)
        {
            return mContext.getString(resource);
        }
        return attributes.getAttributeValue(ANDROID_NAMESPACE, name);
    }

    public Context getContext()
    {
        return mContext;
    }

    public CharSequence getTitle()
    {
        return mTitle;
    }

    public void setTitle(CharSequence title)
    {
        mTitle = title;
        notifyChanged();
    }

    public void setTitle(int title)
    {
        setTitle(mContext.getString(title));
    }

    public CharSequence getSummary()
    {
        return mSummary;
    }

    public void setSummary(CharSequence summary)
    {
        mSummary = summary;
        notifyChanged();
    }

    public void setSummary(int summary)
    {
        setSummary(mContext.getString(summary));
    }

    public String getKey()
    {
        return mKey;
    }

    public void setKey(String key)
    {
        mKey = key;
    }

    public boolean isEnabled()
    {
        return mEnabled;
    }

    public void setEnabled(boolean enabled)
    {
        mEnabled = enabled;
        notifyChanged();
    }

    public Intent getIntent()
    {
        return mIntent;
    }

    public void setIntent(Intent intent)
    {
        mIntent = intent;
    }

    public void setDefaultValue(Object defaultValue)
    {
        mDefaultValue = defaultValue;
    }

    public void setOnPreferenceClickListener(OnPreferenceClickListener listener)
    {
        mClickListener = listener;
    }

    public void setOnPreferenceChangeListener(OnPreferenceChangeListener listener)
    {
        mChangeListener = listener;
    }

    public SharedPreferences getSharedPreferences()
    {
        if (mManager == null)
        {
            return null;
        }

        return mManager.getSharedPreferences();
    }

    SharedPreferences storage()
    {
        if (mKey == null)
        {
            return null;
        }

        return getSharedPreferences();
    }

    public PreferenceManager getPreferenceManager()
    {
        return mManager;
    }

    void attach(PreferenceManager manager, Runnable invalidator)
    {
        mManager = manager;
        mInvalidator = invalidator;
        onAttached(mDefaultValue);
    }

    void onAttached(Object defaultValue)
    {
    }

    protected void notifyChanged()
    {
        if (mInvalidator != null)
        {
            mInvalidator.run();
        }
    }

    protected boolean callChangeListener(Object newValue)
    {
        if (mChangeListener == null)
        {
            return true;
        }

        return mChangeListener.onPreferenceChange(this, newValue);
    }

    void performClick()
    {
        if (!mEnabled)
        {
            return;
        }
        if (mClickListener != null && mClickListener.onPreferenceClick(this))
        {
            return;
        }

        onClick();

        if (mIntent != null)
        {
            mContext.startActivity(mIntent);
        }
    }

    protected void onClick()
    {
    }

    int rowPadding()
    {
        return Math.round(16 * mContext.getResources().getDisplayMetrics().density);
    }

    protected View onCreateView(ViewGroup parent)
    {
        int padding = rowPadding();

        LinearLayout row = new LinearLayout(mContext);
        row.setOrientation(LinearLayout.HORIZONTAL);
        row.setPadding(padding, padding, padding, padding);

        LinearLayout text = new LinearLayout(mContext);
        text.setOrientation(LinearLayout.VERTICAL);

        TextView title = new TextView(mContext);
        title.setId(ID_TITLE);
        title.setTextSize(16);
        text.addView(title);

        TextView summary = new TextView(mContext);
        summary.setId(ID_SUMMARY);
        summary.setTextSize(14);
        summary.setAlpha(0.6f);
        text.addView(summary);

        row.addView(text, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1));
        return row;
    }

    protected void onBindView(View view)
    {
        TextView title = (TextView) view.findViewById(ID_TITLE);
        if (title != null)
        {
            title.setText(mTitle);
        }

        TextView summary = (TextView) view.findViewById(ID_SUMMARY);
        if (summary != null)
        {
            summary.setText(getSummary());
            if (getSummary() == null)
            {
                summary.setVisibility(View.GONE);
            }
        }

        view.setEnabled(mEnabled);
    }
}
