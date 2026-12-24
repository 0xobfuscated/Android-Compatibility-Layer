package android.content;

public class SyncAdapterType
{
    public final String authority;
    public final String accountType;
    public final boolean isKey;

    private final boolean mUserVisible;
    private final boolean mSupportsUploading;

    public SyncAdapterType(String authority, String accountType, boolean userVisible, boolean supportsUploading)
    {
        this.authority = authority;
        this.accountType = accountType;
        this.isKey = false;
        mUserVisible = userVisible;
        mSupportsUploading = supportsUploading;
    }

    public boolean isUserVisible()
    {
        return mUserVisible;
    }

    public boolean supportsUploading()
    {
        return mSupportsUploading;
    }
}
