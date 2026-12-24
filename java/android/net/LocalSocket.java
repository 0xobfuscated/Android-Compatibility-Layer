package android.net;

import android.system.ErrnoException;
import android.system.Os;
import android.system.OsConstants;

import java.io.Closeable;
import java.io.FileDescriptor;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;

public class LocalSocket implements Closeable
{
    private FileDescriptor mDescriptor;
    private LocalSocketAddress mAddress;

    public LocalSocket()
    {
    }

    LocalSocket(FileDescriptor accepted)
    {
        mDescriptor = accepted;
    }

    private FileDescriptor open() throws IOException
    {
        if (mDescriptor != null)
        {
            return mDescriptor;
        }

        try
        {
            mDescriptor = Os.socket(OsConstants.AF_UNIX, OsConstants.SOCK_STREAM, 0);
        }
        catch (ErrnoException failure)
        {
            throw failure.rethrowAsIOException();
        }
        return mDescriptor;
    }

    public void connect(LocalSocketAddress endpoint) throws IOException
    {
        try
        {
            Os.connect(open(), endpoint.toSystemAddress());
        }
        catch (ErrnoException failure)
        {
            throw failure.rethrowAsIOException();
        }
        mAddress = endpoint;
    }

    public FileDescriptor getFileDescriptor()
    {
        return mDescriptor;
    }

    public InputStream getInputStream() throws IOException
    {
        return new FileInputStream(open());
    }

    public OutputStream getOutputStream() throws IOException
    {
        return new FileOutputStream(open());
    }

    public LocalSocketAddress getRemoteSocketAddress()
    {
        return mAddress;
    }

    public void shutdownInput() throws IOException
    {
        shutdown(OsConstants.SHUT_RD);
    }

    public void shutdownOutput() throws IOException
    {
        shutdown(OsConstants.SHUT_WR);
    }

    private void shutdown(int how) throws IOException
    {
        try
        {
            Os.shutdown(open(), how);
        }
        catch (ErrnoException failure)
        {
            throw failure.rethrowAsIOException();
        }
    }

    @Override
    public void close() throws IOException
    {
        if (mDescriptor == null)
        {
            return;
        }

        try
        {
            Os.close(mDescriptor);
        }
        catch (ErrnoException failure)
        {
            throw failure.rethrowAsIOException();
        }
        finally
        {
            mDescriptor = null;
        }
    }
}
