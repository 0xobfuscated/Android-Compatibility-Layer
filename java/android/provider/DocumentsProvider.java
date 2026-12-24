package android.provider;

import android.content.ContentProvider;
import android.content.ContentValues;
import android.content.res.AssetFileDescriptor;
import android.database.Cursor;
import android.graphics.Point;
import android.net.Uri;
import android.os.CancellationSignal;
import android.os.ParcelFileDescriptor;

import java.io.FileNotFoundException;

public abstract class DocumentsProvider extends ContentProvider
{
    public abstract Cursor queryRoots(String[] projection) throws FileNotFoundException;

    public abstract Cursor queryDocument(String documentId, String[] projection) throws FileNotFoundException;

    public abstract Cursor queryChildDocuments(String parentDocumentId, String[] projection, String sortOrder)
        throws FileNotFoundException;

    public abstract ParcelFileDescriptor openDocument(String documentId, String mode, CancellationSignal signal)
        throws FileNotFoundException;

    public String createDocument(String parentDocumentId, String mimeType, String displayName) throws FileNotFoundException
    {
        throw new UnsupportedOperationException("Create not supported");
    }

    public void deleteDocument(String documentId) throws FileNotFoundException
    {
        throw new UnsupportedOperationException("Delete not supported");
    }

    public String renameDocument(String documentId, String displayName) throws FileNotFoundException
    {
        throw new UnsupportedOperationException("Rename not supported");
    }

    public boolean isChildDocument(String parentDocumentId, String documentId)
    {
        return false;
    }

    public String getDocumentType(String documentId) throws FileNotFoundException
    {
        return null;
    }

    public AssetFileDescriptor openDocumentThumbnail(String documentId, Point sizeHint, CancellationSignal signal)
        throws FileNotFoundException
    {
        throw new UnsupportedOperationException("Thumbnails not supported");
    }

    public Cursor querySearchDocuments(String rootId, String query, String[] projection) throws FileNotFoundException
    {
        throw new UnsupportedOperationException("Search not supported");
    }

    public Cursor queryRecentDocuments(String rootId, String[] projection) throws FileNotFoundException
    {
        throw new UnsupportedOperationException("Recent not supported");
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection, String[] selectionArgs, String sortOrder)
    {
        return null;
    }

    @Override
    public String getType(Uri uri)
    {
        return null;
    }

    @Override
    public Uri insert(Uri uri, ContentValues values)
    {
        throw new UnsupportedOperationException("Insert not supported");
    }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs)
    {
        throw new UnsupportedOperationException("Delete not supported");
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs)
    {
        throw new UnsupportedOperationException("Update not supported");
    }
}
