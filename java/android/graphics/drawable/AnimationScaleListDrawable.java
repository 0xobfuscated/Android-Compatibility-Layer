package android.graphics.drawable;

import android.content.res.Resources;
import android.util.AttributeSet;

import org.xmlpull.v1.XmlPullParser;

public class AnimationScaleListDrawable extends DrawableContainer implements Animatable
{
    @Override
    public void inflate(Resources resources, XmlPullParser parser, AttributeSet attributes, Resources.Theme theme)
        throws java.io.IOException, org.xmlpull.v1.XmlPullParserException
    {
        int outerDepth = parser.getDepth();
        int event;
        int chosen = 0;

        while ((event = parser.next()) != XmlPullParser.END_DOCUMENT)
        {
            if (event == XmlPullParser.END_TAG && parser.getDepth() <= outerDepth)
            {
                break;
            }

            if (event != XmlPullParser.START_TAG || !"item".equals(parser.getName()))
            {
                continue;
            }

            int reference = DrawableInflater.reference(attributes, "drawable", 0);
            if (reference == 0)
            {
                continue;
            }

            Drawable drawable = resources.getDrawable(reference, theme);
            if (drawable == null)
            {
                continue;
            }

            int index = addChild(drawable);
            if (drawable instanceof Animatable)
            {
                chosen = index;
            }
        }

        selectDrawable(chosen);
    }

    @Override
    public void start()
    {
        if (getCurrent() instanceof Animatable)
        {
            ((Animatable) getCurrent()).start();
        }
    }

    @Override
    public void stop()
    {
        if (getCurrent() instanceof Animatable)
        {
            ((Animatable) getCurrent()).stop();
        }
    }

    @Override
    public boolean isRunning()
    {
        return getCurrent() instanceof Animatable && ((Animatable) getCurrent()).isRunning();
    }
}
