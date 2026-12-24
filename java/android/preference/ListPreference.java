package android.preference;

import android.app.AlertDialog;
import android.content.Context;
import android.content.DialogInterface;
import android.content.SharedPreferences;
import android.util.AttributeSet;

public class ListPreference extends Preference
{
    private static final int STRING_CANCEL = 0x01040000;

    private CharSequence[] mEntries;
    private CharSequence[] mEntryValues;
    private String mValue;

    public ListPreference(Context context)
    {
        this(context, null);
    }

    public ListPreference(Context context, AttributeSet attributes)
    {
        super(context, attributes);
        if (attributes == null)
        {
            return;
        }

        int entries = attributes.getAttributeResourceValue(ANDROID_NAMESPACE, "entries", 0);
        if (entries != 0)
        {
            mEntries = context.getResources().getTextArray(entries);
        }

        int values = attributes.getAttributeResourceValue(ANDROID_NAMESPACE, "entryValues", 0);
        if (values != 0)
        {
            mEntryValues = context.getResources().getTextArray(values);
        }
    }

    public CharSequence[] getEntries()
    {
        return mEntries;
    }

    public void setEntries(CharSequence[] entries)
    {
        mEntries = entries;
    }

    public void setEntries(int entries)
    {
        mEntries = getContext().getResources().getTextArray(entries);
    }

    public CharSequence[] getEntryValues()
    {
        return mEntryValues;
    }

    public void setEntryValues(CharSequence[] values)
    {
        mEntryValues = values;
    }

    public void setEntryValues(int values)
    {
        mEntryValues = getContext().getResources().getTextArray(values);
    }

    public String getValue()
    {
        return mValue;
    }

    public void setValue(String value)
    {
        mValue = value;

        SharedPreferences preferences = storage();
        if (preferences != null)
        {
            preferences.edit().putString(getKey(), value).apply();
        }
        notifyChanged();
    }

    public int findIndexOfValue(String value)
    {
        if (value == null || mEntryValues == null)
        {
            return -1;
        }

        for (int index = 0; index < mEntryValues.length; ++index)
        {
            if (value.contentEquals(mEntryValues[index]))
            {
                return index;
            }
        }

        return -1;
    }

    public CharSequence getEntry()
    {
        int index = findIndexOfValue(mValue);
        if (index < 0 || mEntries == null || index >= mEntries.length)
        {
            return null;
        }

        return mEntries[index];
    }

    @Override
    void onAttached(Object defaultValue)
    {
        String fallback = mValue;
        if (defaultValue != null)
        {
            fallback = defaultValue.toString();
        }

        SharedPreferences preferences = storage();
        if (preferences != null)
        {
            mValue = preferences.getString(getKey(), fallback);
        }
        else
        {
            mValue = fallback;
        }
    }

    @Override
    protected void onClick()
    {
        if (mEntries == null || mEntryValues == null)
        {
            return;
        }

        new AlertDialog.Builder(getContext())
            .setTitle(getTitle())
            .setSingleChoiceItems(mEntries, findIndexOfValue(mValue), new DialogInterface.OnClickListener()
            {
                @Override
                public void onClick(DialogInterface dialog, int which)
                {
                    String chosen = mEntryValues[which].toString();
                    if (callChangeListener(chosen))
                    {
                        setValue(chosen);
                    }
                    dialog.dismiss();
                }
            })
            .setNegativeButton(STRING_CANCEL, null)
            .show();
    }
}
