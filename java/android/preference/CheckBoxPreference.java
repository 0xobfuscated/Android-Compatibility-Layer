package android.preference;

import android.content.Context;
import android.util.AttributeSet;
import android.widget.CompoundButton;
import android.widget.CheckBox;

public class CheckBoxPreference extends TwoStatePreference
{
    public CheckBoxPreference(Context context)
    {
        this(context, null);
    }

    public CheckBoxPreference(Context context, AttributeSet attributes)
    {
        super(context, attributes);
    }

    @Override
    CompoundButton createToggle()
    {
        return new CheckBox(getContext());
    }
}
