package android.app;

import android.content.Context;
import android.content.DialogInterface;
import android.widget.DatePicker;

public class DatePickerDialog extends AlertDialog implements DialogInterface.OnClickListener, DatePicker.OnDateChangedListener
{
    public interface OnDateSetListener
    {
        void onDateSet(DatePicker view, int year, int month, int dayOfMonth);
    }

    private final DatePicker mDatePicker;
    private OnDateSetListener mDateSetListener;

    public DatePickerDialog(Context context, OnDateSetListener listener, int year, int month, int dayOfMonth)
    {
        this(context, 0, listener, year, month, dayOfMonth);
    }

    public DatePickerDialog(Context context, int themeResId, OnDateSetListener listener, int year, int month, int dayOfMonth)
    {
        super(context, themeResId);

        mDateSetListener = listener;
        mDatePicker = new DatePicker(getContext());
        mDatePicker.init(year, month, dayOfMonth, this);
        setView(mDatePicker);
        setButton(BUTTON_POSITIVE, "OK", this);
        setButton(BUTTON_NEGATIVE, "Cancel", this);
    }

    public DatePicker getDatePicker()
    {
        return mDatePicker;
    }

    public void setOnDateSetListener(OnDateSetListener listener)
    {
        mDateSetListener = listener;
    }

    public void updateDate(int year, int month, int dayOfMonth)
    {
        mDatePicker.updateDate(year, month, dayOfMonth);
    }

    @Override
    public void onDateChanged(DatePicker view, int year, int month, int dayOfMonth)
    {
    }

    @Override
    public void onClick(DialogInterface dialog, int which)
    {
        if (which == BUTTON_POSITIVE && mDateSetListener != null)
        {
            mDateSetListener.onDateSet(mDatePicker, mDatePicker.getYear(), mDatePicker.getMonth(), mDatePicker.getDayOfMonth());
        }

        if (which == BUTTON_NEGATIVE)
        {
            cancel();
        }
    }
}
