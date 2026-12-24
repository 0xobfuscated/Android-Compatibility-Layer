package android.text.format;

import java.util.Calendar;
import java.util.GregorianCalendar;
import java.util.TimeZone;

@Deprecated
public class Time
{
    public static final String TIMEZONE_UTC = "UTC";

    public boolean allDay;
    public int second;
    public int minute;
    public int hour;
    public int monthDay;
    public int month;
    public int year;
    public int weekDay;
    public int yearDay;
    public int isDst;
    public long gmtoff;
    public String timezone;

    public Time()
    {
        this(TimeZone.getDefault().getID());
    }

    public Time(String timezoneId)
    {
        if (timezoneId == null)
        {
            throw new NullPointerException("timezoneId is null!");
        }

        timezone = timezoneId;
        year = 1970;
        monthDay = 1;
        isDst = -1;
    }

    public Time(Time other)
    {
        set(other);
    }

    public static String getCurrentTimezone()
    {
        return TimeZone.getDefault().getID();
    }

    public long normalize(boolean ignoreDst)
    {
        long millis = toMillis(ignoreDst);
        set(millis);
        return millis;
    }

    public long toMillis(boolean ignoreDst)
    {
        Calendar calendar = new GregorianCalendar(TimeZone.getTimeZone(timezone));
        calendar.clear();

        if (allDay)
        {
            calendar.set(year, month, monthDay);
        }
        else
        {
            calendar.set(year, month, monthDay, hour, minute, second);
        }

        return calendar.getTimeInMillis();
    }

    public void set(long millis)
    {
        Calendar calendar = new GregorianCalendar(TimeZone.getTimeZone(timezone));
        calendar.setTimeInMillis(millis);

        allDay = false;
        second = calendar.get(Calendar.SECOND);
        minute = calendar.get(Calendar.MINUTE);
        hour = calendar.get(Calendar.HOUR_OF_DAY);
        monthDay = calendar.get(Calendar.DAY_OF_MONTH);
        month = calendar.get(Calendar.MONTH);
        year = calendar.get(Calendar.YEAR);
        weekDay = calendar.get(Calendar.DAY_OF_WEEK) - Calendar.SUNDAY;
        yearDay = calendar.get(Calendar.DAY_OF_YEAR) - 1;
        gmtoff = (calendar.get(Calendar.ZONE_OFFSET) + calendar.get(Calendar.DST_OFFSET)) / 1000;

        if (calendar.get(Calendar.DST_OFFSET) == 0)
        {
            isDst = 0;
        }
        else
        {
            isDst = 1;
        }
    }

    public void set(int newSecond, int newMinute, int newHour, int newMonthDay, int newMonth, int newYear)
    {
        allDay = false;
        second = newSecond;
        minute = newMinute;
        hour = newHour;
        monthDay = newMonthDay;
        month = newMonth;
        year = newYear;
        weekDay = 0;
        yearDay = 0;
        isDst = -1;
        gmtoff = 0;
    }

    public void set(int newMonthDay, int newMonth, int newYear)
    {
        set(0, 0, 0, newMonthDay, newMonth, newYear);
        allDay = true;
    }

    public void set(Time other)
    {
        timezone = other.timezone;
        allDay = other.allDay;
        second = other.second;
        minute = other.minute;
        hour = other.hour;
        monthDay = other.monthDay;
        month = other.month;
        year = other.year;
        weekDay = other.weekDay;
        yearDay = other.yearDay;
        isDst = other.isDst;
        gmtoff = other.gmtoff;
    }

    public void setToNow()
    {
        set(System.currentTimeMillis());
    }

    public void clear(String timezoneId)
    {
        if (timezoneId == null)
        {
            throw new NullPointerException("timezone is null!");
        }

        set(0, 0, 0, 0, 0, 0);
        timezone = timezoneId;
    }

    public void switchTimezone(String timezoneId)
    {
        long millis = toMillis(false);
        timezone = timezoneId;
        set(millis);
    }

    public boolean before(Time other)
    {
        return compare(this, other) < 0;
    }

    public boolean after(Time other)
    {
        return compare(this, other) > 0;
    }

    public static int compare(Time first, Time second)
    {
        return Long.compare(first.toMillis(false), second.toMillis(false));
    }
}
