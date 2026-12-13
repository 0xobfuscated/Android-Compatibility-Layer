import java.io.File;
import javax.net.ssl.HttpsURLConnection;
import javax.net.ssl.SSLContext;
import runtime.NetworkSecurity;

public class NetworkSecurityTest
{
    public static void main(String[] args) throws Exception
    {
        String previous = System.getProperty("javax.net.ssl.trustStore");
        SSLContext initial = SSLContext.getDefault();
        try
        {
            System.setProperty("javax.net.ssl.trustStore", "explicit-user-store");
            NetworkSecurity.installHostTrust();
            if (SSLContext.getDefault() != initial)
            {
                throw new AssertionError("explicit trust store was overridden");
            }

            System.clearProperty("javax.net.ssl.trustStore");
            if (new File("/etc/ssl/certs/ca-certificates.crt").isFile() || new File("/etc/pki/tls/certs/ca-bundle.crt").isFile())
            {
                NetworkSecurity.installHostTrust();
                if (SSLContext.getDefault() == initial)
                {
                    throw new AssertionError("host trust was not installed");
                }
                if (HttpsURLConnection.getDefaultSSLSocketFactory() == null)
                {
                    throw new AssertionError("HTTPS factory missing");
                }
            }
        }
        finally
        {
            SSLContext.setDefault(initial);
            if (previous == null)
            {
                System.clearProperty("javax.net.ssl.trustStore");
            }
            else
            {
                System.setProperty("javax.net.ssl.trustStore", previous);
            }
        }
        System.out.println("network-security PASSED");
    }
}
