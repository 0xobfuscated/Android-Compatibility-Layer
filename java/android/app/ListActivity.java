package android.app;

import android.view.View;
import android.widget.AdapterView;
import android.widget.ListAdapter;
import android.widget.ListView;

public class ListActivity extends Activity
{
    private static final int ID_EMPTY = 0x01020004;
    private static final int ID_LIST = 0x0102000a;

    private ListView mList;

    private final AdapterView.OnItemClickListener mClick = new AdapterView.OnItemClickListener()
    {
        @Override
        public void onItemClick(AdapterView<?> parent, View view, int position, long id)
        {
            onListItemClick((ListView) parent, view, position, id);
        }
    };

    @Override
    public void onContentChanged()
    {
        super.onContentChanged();

        View empty = findViewById(ID_EMPTY);
        mList = (ListView) findViewById(ID_LIST);
        if (mList == null)
        {
            throw new RuntimeException("Your content must have a ListView whose id attribute is 'ID_LIST'");
        }

        if (empty != null)
        {
            mList.setEmptyView(empty);
        }
        mList.setOnItemClickListener(mClick);
    }

    private void ensureList()
    {
        if (mList != null)
        {
            return;
        }

        ListView list = new ListView(this);
        list.setId(ID_LIST);
        setContentView(list);
        if (mList == null)
        {
            onContentChanged();
        }
    }

    public ListView getListView()
    {
        ensureList();
        return mList;
    }

    public ListAdapter getListAdapter()
    {
        ensureList();
        return mList.getAdapter();
    }

    public void setListAdapter(ListAdapter adapter)
    {
        ensureList();
        mList.setAdapter(adapter);
    }

    protected void onListItemClick(ListView list, View view, int position, long id)
    {
    }
}
