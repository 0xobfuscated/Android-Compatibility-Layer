package android.companion;

import java.util.ArrayList;
import java.util.List;

public final class CompanionDeviceManager
{
    public List<String> getAssociations()
    {
        return new ArrayList<String>();
    }

    public List<AssociationInfo> getMyAssociations()
    {
        return new ArrayList<AssociationInfo>();
    }

    public void disassociate(String deviceMacAddress)
    {
        throw new IllegalArgumentException("Association does not exist");
    }

    public void startObservingDevicePresence(String deviceAddress)
    {
        throw new IllegalArgumentException("Association does not exist");
    }

    public void stopObservingDevicePresence(String deviceAddress)
    {
        throw new IllegalArgumentException("Association does not exist");
    }
}
