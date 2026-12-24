package runtime;

import android.content.ContentProvider;
import android.content.ContentResolver;
import android.content.ContentValues;
import android.content.Context;
import android.content.pm.ProviderInfo;
import android.database.Cursor;
import android.database.MatrixCursor;
import android.net.Uri;
import android.os.Environment;
import android.os.ParcelFileDescriptor;
import android.provider.DocumentsContract;
import android.provider.OpenableColumns;
import android.webkit.MimeTypeMap;

import java.io.File;
import java.io.FileNotFoundException;
import java.io.IOException;

public final class DocumentProvider extends ContentProvider
{
    public static final String AUTHORITY = "runtime.documents";

    static void register(Context context)
    {
        if (ContentResolver.findProvider(AUTHORITY) != null)
        {
            return;
        }

        ProviderInfo info = new ProviderInfo();
        info.authority = AUTHORITY;

        DocumentProvider provider = new DocumentProvider();
        provider.attachInfo(context, info);
        ContentResolver.addProvider(AUTHORITY, provider);
    }

    static Uri uriFor(File file)
    {
        return new Uri.Builder().scheme(ContentResolver.SCHEME_CONTENT).authority(AUTHORITY).appendPath(file.getAbsolutePath()).build();
    }

    static File root()
    {
        return Environment.getExternalStorageDirectory();
    }

    private static File fileFor(Uri uri) throws FileNotFoundException
    {
        String path = uri.getLastPathSegment();
        if (path == null)
        {
            throw new FileNotFoundException("no document in " + uri);
        }

        try
        {
            File file = new File(path).getCanonicalFile();
            if (!file.getPath().startsWith(root().getCanonicalPath() + File.separator))
            {
                throw new FileNotFoundException("outside the shared storage: " + uri);
            }
            return file;
        }
        catch (IOException failure)
        {
            throw new FileNotFoundException("unreadable document path: " + uri);
        }
    }

    @Override
    public boolean onCreate()
    {
        return true;
    }

    @Override
    public String getType(Uri uri)
    {
        String name = uri.getLastPathSegment();
        if (name == null)
        {
            return null;
        }

        String extension = name.substring(name.lastIndexOf('.') + 1);
        String type = MimeTypeMap.getSingleton().getMimeTypeFromExtension(extension);
        if (type == null)
        {
            return "application/octet-stream";
        }
        return type;
    }

    @Override
    public Cursor query(Uri uri, String[] projection, String selection, String[] selectionArgs, String sortOrder)
    {
        String[] columns = projection;
        if (columns == null)
        {
            columns = new String[] {DocumentsContract.Document.COLUMN_DOCUMENT_ID, OpenableColumns.DISPLAY_NAME,
                                    OpenableColumns.SIZE, DocumentsContract.Document.COLUMN_MIME_TYPE,
                                    DocumentsContract.Document.COLUMN_LAST_MODIFIED, DocumentsContract.Document.COLUMN_FLAGS};
        }

        MatrixCursor cursor = new MatrixCursor(columns);

        File file;
        try
        {
            file = fileFor(uri);
        }
        catch (FileNotFoundException failure)
        {
            return cursor;
        }
        if (!file.exists())
        {
            return cursor;
        }

        Object[] row = new Object[columns.length];
        for (int index = 0; index < columns.length; ++index)
        {
            switch (columns[index])
            {
                case DocumentsContract.Document.COLUMN_DOCUMENT_ID:
                    row[index] = file.getAbsolutePath();
                    break;
                case OpenableColumns.DISPLAY_NAME:
                    row[index] = file.getName();
                    break;
                case OpenableColumns.SIZE:
                    row[index] = file.length();
                    break;
                case DocumentsContract.Document.COLUMN_MIME_TYPE:
                    row[index] = getType(uri);
                    break;
                case DocumentsContract.Document.COLUMN_LAST_MODIFIED:
                    row[index] = file.lastModified();
                    break;
                case DocumentsContract.Document.COLUMN_FLAGS:
                    row[index] = DocumentsContract.Document.FLAG_SUPPORTS_WRITE | DocumentsContract.Document.FLAG_SUPPORTS_DELETE;
                    break;
                default:
                    row[index] = null;
                    break;
            }
        }
        cursor.addRow(row);
        return cursor;
    }

    @Override
    public ParcelFileDescriptor openFile(Uri uri, String mode) throws FileNotFoundException
    {
        return ParcelFileDescriptor.open(fileFor(uri), ParcelFileDescriptor.parseMode(mode));
    }

    @Override
    public int delete(Uri uri, String selection, String[] selectionArgs)
    {
        try
        {
            if (fileFor(uri).delete())
            {
                return 1;
            }
        }
        catch (FileNotFoundException failure)
        {
            return 0;
        }
        return 0;
    }

    @Override
    public Uri insert(Uri uri, ContentValues values)
    {
        return null;
    }

    @Override
    public int update(Uri uri, ContentValues values, String selection, String[] selectionArgs)
    {
        return 0;
    }
}
