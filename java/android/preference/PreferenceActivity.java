package android.preference;

import android.app.ListActivity;
import android.os.Bundle;
import android.util.AttributeSet;
import android.util.Xml;
import android.view.View;
import android.view.ViewGroup;
import android.widget.BaseAdapter;
import android.widget.ListView;

import org.xmlpull.v1.XmlPullParser;
import org.xmlpull.v1.XmlPullParserException;

import java.io.IOException;
import java.util.ArrayList;
import java.util.List;

public abstract class PreferenceActivity extends ListActivity
{
    private final List<Preference> mRows = new ArrayList<>();
    private final PreferenceAdapter mAdapter = new PreferenceAdapter();
    private PreferenceManager mPreferenceManager;
    private PreferenceScreen mScreen;

    @Override
    protected void onCreate(Bundle savedInstanceState)
    {
        super.onCreate(savedInstanceState);
        setListAdapter(mAdapter);
    }

    public PreferenceManager getPreferenceManager()
    {
        if (mPreferenceManager == null)
        {
            mPreferenceManager = new PreferenceManager(this);
        }
        return mPreferenceManager;
    }

    public PreferenceScreen getPreferenceScreen()
    {
        return mScreen;
    }

    public void setPreferenceScreen(PreferenceScreen screen)
    {
        mScreen = screen;
        screen.attach(getPreferenceManager(), this::rebuildRows);
        rebuildRows();
    }

    public Preference findPreference(CharSequence key)
    {
        if (mScreen == null)
        {
            return null;
        }

        return mScreen.findPreference(key);
    }

    public void addPreferencesFromResource(int resource)
    {
        try (android.content.res.XmlResourceParser parser = getResources().getXml(resource))
        {
            PreferenceGroup loaded = (PreferenceGroup) inflate(parser);
            if (mScreen == null)
            {
                setPreferenceScreen((PreferenceScreen) loaded);
                return;
            }

            for (int index = 0; index < loaded.getPreferenceCount(); ++index)
            {
                mScreen.addPreference(loaded.getPreference(index));
            }
        }
        catch (IOException | XmlPullParserException failure)
        {
            throw new IllegalStateException("could not read preferences " + resource, failure);
        }
    }

    private Preference inflate(XmlPullParser parser) throws IOException, XmlPullParserException
    {
        List<PreferenceGroup> open = new ArrayList<>();
        Preference root = null;

        for (int event = parser.next(); event != XmlPullParser.END_DOCUMENT; event = parser.next())
        {
            if (event == XmlPullParser.END_TAG)
            {
                if (!open.isEmpty() && parser.getDepth() == open.size())
                {
                    open.remove(open.size() - 1);
                }
                continue;
            }

            if (event != XmlPullParser.START_TAG || parser.getName().equals("intent") || parser.getName().equals("extra"))
            {
                continue;
            }

            Preference preference = instantiate(parser.getName(), Xml.asAttributeSet(parser));
            if (root == null)
            {
                root = preference;
            }
            else
            {
                open.get(open.size() - 1).addPreference(preference);
            }

            if (preference instanceof PreferenceGroup)
            {
                open.add((PreferenceGroup) preference);
            }
        }

        return root;
    }

    private Preference instantiate(String name, AttributeSet attributes)
    {
        String className = name;
        if (name.indexOf('.') < 0)
        {
            className = "android.preference." + name;
        }

        try
        {
            Class<?> type = Class.forName(className, true, getClassLoader());
            return (Preference) type.getConstructor(android.content.Context.class, AttributeSet.class).newInstance(this, attributes);
        }
        catch (ReflectiveOperationException failure)
        {
            android.util.Log.w("PreferenceActivity", "showing " + className + " as a plain preference", failure);
            return new Preference(this, attributes);
        }
    }

    private void rebuildRows()
    {
        mRows.clear();
        collect(mScreen);
        mAdapter.notifyDataSetChanged();
    }

    private void collect(PreferenceGroup group)
    {
        for (int index = 0; index < group.getPreferenceCount(); ++index)
        {
            Preference preference = group.getPreference(index);
            mRows.add(preference);

            if (preference instanceof PreferenceCategory)
            {
                collect((PreferenceGroup) preference);
            }
        }
    }

    @Override
    protected void onListItemClick(ListView list, View view, int position, long id)
    {
        mRows.get(position).performClick();
    }

    private final class PreferenceAdapter extends BaseAdapter
    {
        @Override
        public int getCount()
        {
            return mRows.size();
        }

        @Override
        public Object getItem(int position)
        {
            return mRows.get(position);
        }

        @Override
        public long getItemId(int position)
        {
            return position;
        }

        @Override
        public View getView(int position, View recycled, ViewGroup parent)
        {
            Preference preference = mRows.get(position);
            View view = preference.onCreateView(parent);
            preference.onBindView(view);
            return view;
        }
    }
}
