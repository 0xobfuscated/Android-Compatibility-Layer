package android.speech.tts;

import java.util.HashSet;
import java.util.Locale;
import java.util.Set;

public class Voice
{
    public static final int QUALITY_VERY_LOW = 100;
    public static final int QUALITY_LOW = 200;
    public static final int QUALITY_NORMAL = 300;
    public static final int QUALITY_HIGH = 400;
    public static final int QUALITY_VERY_HIGH = 500;
    public static final int LATENCY_VERY_LOW = 100;
    public static final int LATENCY_LOW = 200;
    public static final int LATENCY_NORMAL = 300;
    public static final int LATENCY_HIGH = 400;
    public static final int LATENCY_VERY_HIGH = 500;

    private final String mName;
    private final Locale mLocale;
    private final int mQuality;
    private final int mLatency;
    private final boolean mRequiresNetworkConnection;
    private final Set<String> mFeatures;

    public Voice(String name, Locale locale, int quality, int latency, boolean requiresNetworkConnection, Set<String> features)
    {
        mName = name;
        mLocale = locale;
        mQuality = quality;
        mLatency = latency;
        mRequiresNetworkConnection = requiresNetworkConnection;
        if (features == null)
        {
            mFeatures = new HashSet<String>();
        }
        else
        {
            mFeatures = features;
        }
    }

    public String getName()
    {
        return mName;
    }

    public Locale getLocale()
    {
        return mLocale;
    }

    public int getQuality()
    {
        return mQuality;
    }

    public int getLatency()
    {
        return mLatency;
    }

    public boolean isNetworkConnectionRequired()
    {
        return mRequiresNetworkConnection;
    }

    public Set<String> getFeatures()
    {
        return mFeatures;
    }

    @Override
    public String toString()
    {
        return "Voice[Name: " + mName + ", locale: " + mLocale + ", quality: " + mQuality + ", latency: " + mLatency
            + ", requiresNetwork: " + mRequiresNetworkConnection + ", features: " + mFeatures + "]";
    }
}
