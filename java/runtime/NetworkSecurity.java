package runtime;

import android.util.Log;
import java.io.ByteArrayInputStream;
import java.io.File;
import java.io.FileInputStream;
import java.nio.charset.StandardCharsets;
import java.security.KeyStore;
import java.security.cert.Certificate;
import java.security.cert.CertificateException;
import java.security.cert.CertificateFactory;
import java.util.regex.Matcher;
import java.util.regex.Pattern;
import javax.net.ssl.HttpsURLConnection;
import javax.net.ssl.SSLContext;
import javax.net.ssl.TrustManagerFactory;

public final class NetworkSecurity
{
    private static final String[] HOST_BUNDLES = {"/etc/ssl/certs/ca-certificates.crt", "/etc/pki/tls/certs/ca-bundle.crt"};
    private static final Pattern CERTIFICATE = Pattern.compile("-----BEGIN CERTIFICATE-----[\\s\\S]*?-----END CERTIFICATE-----");

    private NetworkSecurity()
    {
    }

    public static void installHostTrust()
    {
        if (System.getProperty("javax.net.ssl.trustStore") != null)
        {
            return;
        }

        for (String path : HOST_BUNDLES)
        {
            if (!new File(path).isFile())
            {
                continue;
            }

            try (FileInputStream input = new FileInputStream(path))
            {
                KeyStore store = KeyStore.getInstance(KeyStore.getDefaultType());
                store.load(null, null);

                CertificateFactory factory = CertificateFactory.getInstance("X.509");
                Matcher certificates = CERTIFICATE.matcher(new String(input.readAllBytes(), StandardCharsets.US_ASCII));
                int index = 0;
                while (certificates.find())
                {
                    byte[] pem = certificates.group().getBytes(StandardCharsets.US_ASCII);
                    Certificate certificate = factory.generateCertificate(new ByteArrayInputStream(pem));
                    store.setCertificateEntry("host-" + index, certificate);
                    index++;
                }

                if (index == 0)
                {
                    throw new CertificateException("Host CA bundle is empty");
                }

                TrustManagerFactory managers = TrustManagerFactory.getInstance(TrustManagerFactory.getDefaultAlgorithm());
                managers.init(store);

                SSLContext context = SSLContext.getInstance("TLS");
                context.init(null, managers.getTrustManagers(), null);
                SSLContext.setDefault(context);
                HttpsURLConnection.setDefaultSSLSocketFactory(context.getSocketFactory());
                return;
            }
            catch (Exception error)
            {
                Log.e("NetworkSecurity", "Cannot load host trust anchors from " + path, error);
            }
        }
    }
}
