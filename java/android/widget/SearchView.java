package android.widget;

import android.content.Context;
import android.text.Editable;
import android.text.TextWatcher;
import android.util.AttributeSet;
import android.view.KeyEvent;
import android.view.View;

public class SearchView extends LinearLayout
{
    public interface OnQueryTextListener
    {
        boolean onQueryTextSubmit(String query);

        boolean onQueryTextChange(String newText);
    }

    private final EditText mField;
    private OnQueryTextListener mListener;

    public SearchView(Context context)
    {
        this(context, null);
    }

    public SearchView(Context context, AttributeSet attrs)
    {
        this(context, attrs, 0);
    }

    public SearchView(Context context, AttributeSet attrs, int defStyleAttr)
    {
        this(context, attrs, defStyleAttr, 0);
    }

    public SearchView(Context context, AttributeSet attrs, int defStyleAttr, int defStyleRes)
    {
        super(context, attrs, defStyleAttr, defStyleRes);

        mField = new EditText(context);
        mField.setSingleLine(true);
        addView(mField, new LayoutParams(LayoutParams.MATCH_PARENT, LayoutParams.WRAP_CONTENT));

        mField.addTextChangedListener(new TextWatcher()
        {
            @Override
            public void beforeTextChanged(CharSequence text, int start, int count, int after)
            {
            }

            @Override
            public void onTextChanged(CharSequence text, int start, int before, int count)
            {
                if (mListener != null)
                {
                    mListener.onQueryTextChange(text.toString());
                }
            }

            @Override
            public void afterTextChanged(Editable text)
            {
            }
        });

        mField.setOnEditorActionListener(new TextView.OnEditorActionListener()
        {
            @Override
            public boolean onEditorAction(TextView view, int actionId, KeyEvent event)
            {
                submit();
                return true;
            }
        });
    }

    private void submit()
    {
        if (mListener != null)
        {
            mListener.onQueryTextSubmit(mField.getText().toString());
        }
    }

    public void setOnQueryTextListener(OnQueryTextListener listener)
    {
        mListener = listener;
    }

    public CharSequence getQuery()
    {
        return mField.getText();
    }

    public void setQuery(CharSequence query, boolean submit)
    {
        mField.setText(query);

        if (submit)
        {
            submit();
        }
    }

    public void setQueryHint(CharSequence hint)
    {
        mField.setHint(hint);
    }

    public void setImeOptions(int imeOptions)
    {
        mField.setImeOptions(imeOptions);
    }

    public void setSubmitButtonEnabled(boolean enabled)
    {
    }

    public void setIconifiedByDefault(boolean iconified)
    {
    }

    public void setIconified(boolean iconify)
    {
        if (iconify)
        {
            mField.setText("");
        }
        else
        {
            mField.requestFocus();
        }
    }

    public boolean isIconified()
    {
        return getVisibility() != View.VISIBLE;
    }
}
