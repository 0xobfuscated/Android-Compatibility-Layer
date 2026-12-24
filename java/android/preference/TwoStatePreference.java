package android.preference;

import android.content.Context;
import android.content.SharedPreferences;
import android.util.AttributeSet;
import android.view.View;
import android.view.ViewGroup;
import android.widget.CompoundButton;
import android.widget.LinearLayout;

public abstract class TwoStatePreference extends Preference
{
    private static final int ID_CHECKBOX = 0x01020001;

    private boolean mChecked;

    public TwoStatePreference(Context context, AttributeSet attributes)
    {
        super(context, attributes);
    }

    public boolean isChecked()
    {
        return mChecked;
    }

    public void setChecked(boolean checked)
    {
        mChecked = checked;

        SharedPreferences preferences = storage();
        if (preferences != null)
        {
            preferences.edit().putBoolean(getKey(), checked).apply();
        }
        notifyChanged();
    }

    @Override
    void onAttached(Object defaultValue)
    {
        boolean fallback = mChecked;
        if (defaultValue != null)
        {
            fallback = Boolean.parseBoolean(defaultValue.toString());
        }

        SharedPreferences preferences = storage();
        if (preferences != null)
        {
            mChecked = preferences.getBoolean(getKey(), fallback);
        }
        else
        {
            mChecked = fallback;
        }
    }

    @Override
    protected void onClick()
    {
        boolean next = !mChecked;
        if (callChangeListener(next))
        {
            setChecked(next);
        }
    }

    abstract CompoundButton createToggle();

    @Override
    protected View onCreateView(ViewGroup parent)
    {
        LinearLayout row = (LinearLayout) super.onCreateView(parent);
        CompoundButton toggle = createToggle();
        toggle.setId(ID_CHECKBOX);
        toggle.setClickable(false);
        toggle.setFocusable(false);
        row.addView(toggle);
        return row;
    }

    @Override
    protected void onBindView(View view)
    {
        super.onBindView(view);

        CompoundButton toggle = (CompoundButton) view.findViewById(ID_CHECKBOX);
        if (toggle != null)
        {
            toggle.setChecked(mChecked);
        }
    }
}
