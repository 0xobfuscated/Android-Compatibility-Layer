package android.graphics;

public class ColorFilter
{
    public ColorFilter()
    {
    }

    int apply(int source)
    {
        return source;
    }

    static int blendSourceIn(int color, int destination)
    {
        int alpha = Color.alpha(destination) * Color.alpha(color) / 255;
        return (alpha << 24) | (color & 0x00FFFFFF);
    }

    static int blendSourceAtop(int color, int destination)
    {
        int weight = Color.alpha(color);
        int remaining = 255 - weight;
        return Color.argb(Color.alpha(destination), (Color.red(color) * weight + Color.red(destination) * remaining) / 255,
                          (Color.green(color) * weight + Color.green(destination) * remaining) / 255,
                          (Color.blue(color) * weight + Color.blue(destination) * remaining) / 255);
    }

    boolean tintsImages()
    {
        return false;
    }

    int imageTint()
    {
        return 0;
    }
}
