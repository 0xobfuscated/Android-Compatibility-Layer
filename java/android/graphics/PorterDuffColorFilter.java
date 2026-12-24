package android.graphics;

public class PorterDuffColorFilter extends ColorFilter
{
    private final int mColor;
    private final PorterDuff.Mode mMode;

    public PorterDuffColorFilter(int color, PorterDuff.Mode mode)
    {
        mColor = color;
        mMode = mode == null ? PorterDuff.Mode.SRC_IN : mode;
    }

    public int getColor()
    {
        return mColor;
    }

    public PorterDuff.Mode getMode()
    {
        return mMode;
    }

    @Override
    public boolean equals(Object other)
    {
        if (this == other) return true;
        if (!(other instanceof PorterDuffColorFilter)) return false;

        PorterDuffColorFilter that = (PorterDuffColorFilter)other;
        return mColor == that.mColor && mMode == that.mMode;
    }

    @Override
    public int hashCode()
    {
        return 31 * mMode.hashCode() + mColor;
    }

    int apply(int source)
    {
        switch (mMode)
        {
            case SRC:
                return mColor;

            case SRC_IN:
                return blendSourceIn(mColor, source);

            case SRC_ATOP:
                return blendSourceAtop(mColor, source);

            case MULTIPLY:
                return Color.argb(Color.alpha(source), Color.red(source) * Color.red(mColor) / 255,
                                  Color.green(source) * Color.green(mColor) / 255,
                                  Color.blue(source) * Color.blue(mColor) / 255);

            case DST:
            case DST_IN:
            case DST_ATOP:
                return source;

            default:
                return mColor;
        }
    }
}
