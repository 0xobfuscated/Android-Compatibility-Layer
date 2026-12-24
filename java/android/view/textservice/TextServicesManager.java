package android.view.textservice;

public final class TextServicesManager
{
    public boolean isSpellCheckerEnabled()
    {
        return false;
    }

    public java.util.List<SpellCheckerInfo> getEnabledSpellCheckerInfos()
    {
        return java.util.Collections.emptyList();
    }

    public SpellCheckerSession newSpellCheckerSession(android.os.Bundle bundle, java.util.Locale locale,
            SpellCheckerSession.SpellCheckerSessionListener listener, boolean referToSpellCheckerLanguageSettings)
    {
        return null;
    }
}
