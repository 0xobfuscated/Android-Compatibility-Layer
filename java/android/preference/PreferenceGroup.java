package android.preference;

import android.content.Context;
import android.util.AttributeSet;

import java.util.ArrayList;
import java.util.List;

public abstract class PreferenceGroup extends Preference
{
    private final List<Preference> mChildren = new ArrayList<>();
    private Runnable mChildInvalidator;

    public PreferenceGroup(Context context, AttributeSet attributes)
    {
        super(context, attributes);
    }

    public boolean addPreference(Preference preference)
    {
        mChildren.add(preference);
        if (getPreferenceManager() != null)
        {
            preference.attach(getPreferenceManager(), mChildInvalidator);
        }
        notifyChanged();
        return true;
    }

    public boolean removePreference(Preference preference)
    {
        boolean removed = mChildren.remove(preference);
        notifyChanged();
        return removed;
    }

    public void removeAll()
    {
        mChildren.clear();
        notifyChanged();
    }

    public int getPreferenceCount()
    {
        return mChildren.size();
    }

    public Preference getPreference(int index)
    {
        return mChildren.get(index);
    }

    public Preference findPreference(CharSequence key)
    {
        if (key == null)
        {
            return null;
        }

        for (Preference child : mChildren)
        {
            if (child.getKey() != null && child.getKey().contentEquals(key))
            {
                return child;
            }

            if (child instanceof PreferenceGroup)
            {
                Preference found = ((PreferenceGroup) child).findPreference(key);
                if (found != null)
                {
                    return found;
                }
            }
        }

        return null;
    }

    @Override
    void attach(PreferenceManager manager, Runnable invalidator)
    {
        super.attach(manager, invalidator);
        mChildInvalidator = invalidator;

        for (Preference child : mChildren)
        {
            child.attach(manager, invalidator);
        }
    }
}
