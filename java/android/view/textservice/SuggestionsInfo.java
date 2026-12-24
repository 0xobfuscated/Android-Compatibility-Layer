package android.view.textservice;

public final class SuggestionsInfo
{
    public static final int RESULT_ATTR_IN_THE_DICTIONARY = 1;
    public static final int RESULT_ATTR_LOOKS_LIKE_TYPO = 2;

    public int getSuggestionsAttributes()
    {
        return RESULT_ATTR_IN_THE_DICTIONARY;
    }

    public int getSuggestionsCount()
    {
        return 0;
    }

    public String getSuggestionAt(int index)
    {
        throw new IndexOutOfBoundsException();
    }
}
