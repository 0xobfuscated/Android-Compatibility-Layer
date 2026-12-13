package android.speech.tts;

import android.content.Context;
import android.os.Bundle;

import java.util.ArrayList;
import java.util.List;
import java.util.Locale;
import java.util.Set;

public class TextToSpeech
{
    public static final int SUCCESS = 0;
    public static final int ERROR = -1;
    public static final int STOPPED = -2;
    public static final int ERROR_SYNTHESIS = -3;
    public static final int ERROR_SERVICE = -4;
    public static final int ERROR_OUTPUT = -5;
    public static final int ERROR_NETWORK = -6;
    public static final int ERROR_NETWORK_TIMEOUT = -7;
    public static final int ERROR_INVALID_REQUEST = -8;
    public static final int ERROR_NOT_INSTALLED_YET = -9;
    public static final int QUEUE_FLUSH = 0;
    public static final int QUEUE_ADD = 1;
    public static final int LANG_COUNTRY_VAR_AVAILABLE = 2;
    public static final int LANG_COUNTRY_AVAILABLE = 1;
    public static final int LANG_AVAILABLE = 0;
    public static final int LANG_MISSING_DATA = -1;
    public static final int LANG_NOT_SUPPORTED = -2;
    public static final String ACTION_TTS_QUEUE_PROCESSING_COMPLETED = "android.speech.tts.TTS_QUEUE_PROCESSING_COMPLETED";

    public interface OnInitListener
    {
        void onInit(int status);
    }

    public static class EngineInfo
    {
        public String name;
        public String label;
        public int icon;
        public int priority;
        public boolean system;

        @Override
        public String toString()
        {
            return "EngineInfo{name=" + name + "}";
        }
    }

    public class Engine
    {
        public static final String KEY_PARAM_STREAM = "streamType";
        public static final String KEY_PARAM_UTTERANCE_ID = "utteranceId";
        public static final String KEY_PARAM_VOLUME = "volume";
        public static final String KEY_PARAM_PAN = "pan";
        public static final String KEY_PARAM_SESSION_ID = "sessionId";
        public static final String KEY_FEATURE_NETWORK_SYNTHESIS = "networkTts";
        public static final String KEY_FEATURE_EMBEDDED_SYNTHESIS = "embeddedTts";
        public static final String ACTION_CHECK_TTS_DATA = "android.speech.tts.engine.CHECK_TTS_DATA";
        public static final String ACTION_INSTALL_TTS_DATA = "android.speech.tts.engine.INSTALL_TTS_DATA";
    }

    public TextToSpeech(Context context, OnInitListener listener)
    {
        this(context, listener, null);
    }

    public TextToSpeech(Context context, OnInitListener listener, String engine)
    {
        if (listener != null)
        {
            listener.onInit(ERROR);
        }
    }

    public static int getMaxSpeechInputLength()
    {
        return 4000;
    }

    public String getDefaultEngine()
    {
        return null;
    }

    public List<EngineInfo> getEngines()
    {
        return new ArrayList<EngineInfo>();
    }

    public Set<Voice> getVoices()
    {
        return null;
    }

    public Set<Locale> getAvailableLanguages()
    {
        return null;
    }

    public Voice getVoice()
    {
        return null;
    }

    public Voice getDefaultVoice()
    {
        return null;
    }

    public int setLanguage(Locale locale)
    {
        return LANG_NOT_SUPPORTED;
    }

    public int isLanguageAvailable(Locale locale)
    {
        return LANG_NOT_SUPPORTED;
    }

    public int setVoice(Voice voice)
    {
        return ERROR;
    }

    public int setPitch(float pitch)
    {
        if (pitch > 0)
        {
            return SUCCESS;
        }
        return ERROR;
    }

    public int setSpeechRate(float speechRate)
    {
        if (speechRate > 0)
        {
            return SUCCESS;
        }
        return ERROR;
    }

    public int setOnUtteranceProgressListener(UtteranceProgressListener listener)
    {
        return SUCCESS;
    }

    public int speak(CharSequence text, int queueMode, Bundle params, String utteranceId)
    {
        return ERROR;
    }

    public boolean isSpeaking()
    {
        return false;
    }

    public int stop()
    {
        return ERROR;
    }

    public void shutdown()
    {
    }
}
