package android.view.textservice;

public class SpellCheckerSession
{
    public interface SpellCheckerSessionListener
    {
        void onGetSuggestions(SuggestionsInfo[] results);

        void onGetSentenceSuggestions(SentenceSuggestionsInfo[] results);
    }

    public void getSentenceSuggestions(TextInfo[] textInfos, int suggestionsLimit)
    {
    }

    public void cancel()
    {
    }

    public void close()
    {
    }
}
