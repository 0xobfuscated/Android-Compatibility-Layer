package android.preference;

import android.content.Context;
import android.util.AttributeSet;
import android.widget.CompoundButton;
import android.widget.Switch;

public class SwitchPreference extends TwoStatePreference
{
    public SwitchPreference(Context context)
    {
        this(context, null);
    }

    public SwitchPreference(Context context, AttributeSet attributes)
    {
        super(context, attributes);
    }

    @Override
    CompoundButton createToggle()
    {
        return new Switch(getContext());
    }
}
