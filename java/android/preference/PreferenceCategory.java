package android.preference;

import android.content.Context;
import android.util.AttributeSet;
import android.view.View;
import android.view.ViewGroup;
import android.widget.TextView;

public class PreferenceCategory extends PreferenceGroup
{
    public PreferenceCategory(Context context)
    {
        this(context, null);
    }

    public PreferenceCategory(Context context, AttributeSet attributes)
    {
        super(context, attributes);
    }

    @Override
    protected View onCreateView(ViewGroup parent)
    {
        int padding = rowPadding();

        TextView header = new TextView(getContext());
        header.setId(ID_TITLE);
        header.setTextSize(14);
        header.setTypeface(null, android.graphics.Typeface.BOLD);
        header.setPadding(padding, padding, padding, padding / 4);
        return header;
    }
}
