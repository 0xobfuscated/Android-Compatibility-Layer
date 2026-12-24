package android.net;

import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;

import java.io.Closeable;
import java.io.FileDescriptor;
import java.io.IOException;

public class LocalServerSocket implements Closeable
{
    private static final int BACKLOG = 50;

    private final FileDescriptor mDescriptor;
    private final LocalSocketAddress mAddress;

    public LocalServerSocket(String name) throws IOException
    {
        mAddress = new LocalSocketAddress(name);

        try
        {
            mDescriptor = Os.socket(OsConstants.AF_UNIX, OsConstants.SOCK_STREAM, 0);
            Os.bind(mDescriptor, mAddress.toSystemAddress());
            Os.listen(mDescriptor, BACKLOG);
        }
        catch (ErrnoException failure)
        {
            throw failure.rethrowAsIOException();
        }
    }

    public LocalSocket accept() throws IOException
    {
        try
        {
            return new LocalSocket(Os.accept(mDescriptor, null));
        }
        catch (ErrnoException failure)
        {
            throw failure.rethrowAsIOException();
        }
    }

    public LocalSocketAddress getLocalSocketAddress()
    {
        return mAddress;
    }

    public FileDescriptor getFileDescriptor()
    {
        return mDescriptor;
    }

    @Override
    public void close() throws IOException
    {
        try
        {
            Os.close(mDescriptor);
        }
        catch (ErrnoException failure)
        {
            throw failure.rethrowAsIOException();
        }
    }
}
