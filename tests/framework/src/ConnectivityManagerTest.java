import android.net.ConnectivityManager;
import android.net.Network;
import android.net.NetworkCapabilities;
import android.net.NetworkInfo;
import android.os.Handler;
import android.os.Looper;

public class ConnectivityManagerTest
{
    public static void main(String[] args)
    {
        ConnectivityManager offline = new ConnectivityManager()
        {
            @Override
            public Network getActiveNetwork()
            {
                return null;
            }
        };
        ConnectivityManager online = new ConnectivityManager()
        {
            @Override
            public Network getActiveNetwork()
            {
                return new Network(1);
            }
        };

        if (offline.getActiveNetworkInfo() != null || offline.getAllNetworks().length != 0 || offline.isDefaultNetworkActive())
        {
            throw new AssertionError("disabled networking must report offline");
        }

        NetworkInfo info = online.getActiveNetworkInfo();
        if (!info.isConnected() || !info.isAvailable() || info.getType() != ConnectivityManager.TYPE_WIFI)
        {
            throw new AssertionError("enabled host network must report connected and available");
        }
        if (online.getAllNetworks().length != 1 || online.getAllNetworkInfo().length != 1 || !online.isDefaultNetworkActive())
        {
            throw new AssertionError("active network queries must agree");
        }
        if (!online.getNetworkCapabilities(new Network(1)).hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
            || online.getNetworkCapabilities(new Network(2)) != null)
        {
            throw new AssertionError("capabilities must describe only the host network");
        }

        Looper.prepare();
        boolean[] available = {false};
        ConnectivityManager.NetworkCallback callback = new ConnectivityManager.NetworkCallback()
        {
            @Override
            public void onAvailable(Network network)
            {
                available[0] = true;
            }

            @Override
            public void onCapabilitiesChanged(Network network, NetworkCapabilities capabilities)
            {
                if (!available[0] || !capabilities.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET))
                {
                    throw new AssertionError("availability must precede capabilities");
                }
                Looper.myLooper().quit();
            }
        };
        online.registerDefaultNetworkCallback(callback, new Handler());
        Looper.loop();
        online.unregisterNetworkCallback(callback);
        System.out.println("connectivity-manager PASSED");
    }
}
