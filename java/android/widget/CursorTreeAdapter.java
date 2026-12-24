package android.widget;

import android.content.Context;
import android.database.ContentObserver;
import android.database.Cursor;
import android.database.DataSetObserver;
import android.os.Handler;
import android.os.Looper;
import android.util.SparseArray;
import android.view.View;
import android.view.ViewGroup;

public abstract class CursorTreeAdapter extends BaseExpandableListAdapter
{
    private final boolean mAutoRequery;
    private final Handler mHandler = new Handler(Looper.getMainLooper());
    private final SparseArray<CursorHelper> mChildren = new SparseArray<CursorHelper>();
    private CursorHelper mGroup;

    public CursorTreeAdapter(Cursor cursor, Context context)
    {
        this(cursor, context, true);
    }

    public CursorTreeAdapter(Cursor cursor, Context context, boolean autoRequery)
    {
        mAutoRequery = autoRequery;
        mGroup = createHelper(cursor);
    }

    protected abstract Cursor getChildrenCursor(Cursor groupCursor);

    protected abstract View newGroupView(Context context, Cursor cursor, boolean isExpanded, ViewGroup parent);

    protected abstract void bindGroupView(View view, Context context, Cursor cursor, boolean isExpanded);

    protected abstract View newChildView(Context context, Cursor cursor, boolean isLastChild, ViewGroup parent);

    protected abstract void bindChildView(View view, Context context, Cursor cursor, boolean isLastChild);

    private CursorHelper createHelper(Cursor cursor)
    {
        if (cursor == null)
        {
            return null;
        }

        return new CursorHelper(cursor);
    }

    private CursorHelper childrenHelper(int groupPosition)
    {
        CursorHelper helper = mChildren.get(groupPosition);
        if (helper == null && mGroup != null && mGroup.moveTo(groupPosition) != null)
        {
            helper = createHelper(getChildrenCursor(mGroup.mCursor));
            if (helper != null)
            {
                mChildren.put(groupPosition, helper);
            }
        }

        return helper;
    }

    public void setGroupCursor(Cursor cursor)
    {
        changeCursor(cursor);
    }

    public void setChildrenCursor(int groupPosition, Cursor childrenCursor)
    {
        CursorHelper previous = mChildren.get(groupPosition);
        if (previous != null)
        {
            if (previous.mCursor == childrenCursor)
            {
                return;
            }

            previous.close();
            mChildren.remove(groupPosition);
        }

        CursorHelper helper = createHelper(childrenCursor);
        if (helper != null)
        {
            mChildren.put(groupPosition, helper);
        }

        notifyDataSetChanged(false);
    }

    public void changeCursor(Cursor cursor)
    {
        if (mGroup != null && mGroup.mCursor == cursor)
        {
            return;
        }

        releaseChildren();
        if (mGroup != null)
        {
            mGroup.close();
        }

        mGroup = createHelper(cursor);
        notifyDataSetChanged(false);
    }

    public Cursor getCursor()
    {
        if (mGroup == null)
        {
            return null;
        }

        return mGroup.mCursor;
    }

    @Override
    public Cursor getGroup(int groupPosition)
    {
        if (mGroup == null)
        {
            return null;
        }

        return mGroup.moveTo(groupPosition);
    }

    @Override
    public Cursor getChild(int groupPosition, int childPosition)
    {
        CursorHelper helper = childrenHelper(groupPosition);
        if (helper == null)
        {
            return null;
        }

        return helper.moveTo(childPosition);
    }

    @Override
    public int getGroupCount()
    {
        if (mGroup == null)
        {
            return 0;
        }

        return mGroup.count();
    }

    @Override
    public int getChildrenCount(int groupPosition)
    {
        CursorHelper helper = childrenHelper(groupPosition);
        if (helper == null)
        {
            return 0;
        }

        return helper.count();
    }

    @Override
    public long getGroupId(int groupPosition)
    {
        if (mGroup == null)
        {
            return 0;
        }

        return mGroup.identifier(groupPosition);
    }

    @Override
    public long getChildId(int groupPosition, int childPosition)
    {
        CursorHelper helper = childrenHelper(groupPosition);
        if (helper == null)
        {
            return 0;
        }

        return helper.identifier(childPosition);
    }

    @Override
    public boolean hasStableIds()
    {
        return true;
    }

    @Override
    public View getGroupView(int groupPosition, boolean isExpanded, View convertView, ViewGroup parent)
    {
        Cursor cursor = getGroup(groupPosition);
        if (cursor == null)
        {
            throw new IllegalStateException("couldn't move cursor to group " + groupPosition);
        }

        View view = convertView;
        if (view == null)
        {
            view = newGroupView(parent.getContext(), cursor, isExpanded, parent);
        }

        bindGroupView(view, parent.getContext(), cursor, isExpanded);
        return view;
    }

    @Override
    public View getChildView(int groupPosition, int childPosition, boolean isLastChild, View convertView, ViewGroup parent)
    {
        Cursor cursor = getChild(groupPosition, childPosition);
        if (cursor == null)
        {
            throw new IllegalStateException("couldn't move cursor to child " + childPosition);
        }

        View view = convertView;
        if (view == null)
        {
            view = newChildView(parent.getContext(), cursor, isLastChild, parent);
        }

        bindChildView(view, parent.getContext(), cursor, isLastChild);
        return view;
    }

    @Override
    public boolean isChildSelectable(int groupPosition, int childPosition)
    {
        return true;
    }

    private void releaseChildren()
    {
        for (int index = 0; index < mChildren.size(); index++)
        {
            mChildren.valueAt(index).close();
        }

        mChildren.clear();
    }

    @Override
    public void notifyDataSetChanged()
    {
        notifyDataSetChanged(true);
    }

    public void notifyDataSetChanged(boolean releaseCursors)
    {
        if (releaseCursors)
        {
            releaseChildren();
        }

        super.notifyDataSetChanged();
    }

    @Override
    public void notifyDataSetInvalidated()
    {
        releaseChildren();
        super.notifyDataSetInvalidated();
    }

    @Override
    public void onGroupCollapsed(int groupPosition)
    {
        CursorHelper helper = mChildren.get(groupPosition);
        if (helper != null)
        {
            helper.close();
            mChildren.remove(groupPosition);
        }
    }

    public String convertToString(Cursor cursor)
    {
        if (cursor == null)
        {
            return "";
        }

        return cursor.toString();
    }

    private final class CursorHelper
    {
        private final Cursor mCursor;
        private final int mIdColumn;
        private boolean mValid = true;

        private final ContentObserver mContentObserver = new ContentObserver(mHandler)
        {
            @Override
            public void onChange(boolean selfChange)
            {
                if (mAutoRequery && !mCursor.isClosed())
                {
                    mValid = mCursor.requery();
                }
            }
        };

        private final DataSetObserver mDataSetObserver = new DataSetObserver()
        {
            @Override
            public void onChanged()
            {
                mValid = true;
                notifyDataSetChanged(false);
            }

            @Override
            public void onInvalidated()
            {
                mValid = false;
                notifyDataSetInvalidated();
            }
        };

        CursorHelper(Cursor cursor)
        {
            mCursor = cursor;
            mIdColumn = cursor.getColumnIndex("_id");
            cursor.registerContentObserver(mContentObserver);
            cursor.registerDataSetObserver(mDataSetObserver);
        }

        Cursor moveTo(int position)
        {
            if (mValid && mCursor.moveToPosition(position))
            {
                return mCursor;
            }

            return null;
        }

        int count()
        {
            if (mValid)
            {
                return mCursor.getCount();
            }

            return 0;
        }

        long identifier(int position)
        {
            if (mIdColumn >= 0 && moveTo(position) != null)
            {
                return mCursor.getLong(mIdColumn);
            }

            return 0;
        }

        void close()
        {
            mCursor.unregisterContentObserver(mContentObserver);
            mCursor.unregisterDataSetObserver(mDataSetObserver);
            mCursor.close();
        }
    }
}
